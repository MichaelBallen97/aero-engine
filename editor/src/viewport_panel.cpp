// Aero Engine — the Viewport panel implementation (task 2.2.3), the only new ImGui TU this task
// adds. See viewport_panel.hpp for the two-phase contract (D3).
//
// Destruction order (AC-12): ~ViewportPanel runs inside ~PanelRegistry inside ~EditorApp, which
// precedes ~Device both in main.cpp's RAII-order comment and in the GPU test — so `target` and
// `sceneRenderer` (and the GPU objects they own) release before the Device does.
#include "viewport_panel.hpp"

#include <aero/core/log.hpp>
#include <aero/core/math.hpp>
#include <aero/core/profiler.hpp>
#include <aero/core/vfs.hpp>
#include <aero/editor/asset_drag.hpp>          // task 3.1.5: the payload, the decode and the routing matrix
#include <aero/editor/asset_picker_model.hpp>  // task E.6.3: assetPickerAnchor, the popover's clamp
#include <aero/editor/axis_palette.hpp>        // task E.1.2: AXIS_X_LINEAR / AXIS_Z_LINEAR
#include <aero/editor/command_stack.hpp>
#include <aero/editor/edit_actions.hpp>  // task F.1.3: the shared push path and the key gate
#include <aero/editor/editor_glyphs.hpp>
#include <aero/editor/editor_icons.hpp>  // task E.6.3: AERO_ICON_CHEVRON_DOWN
#include <aero/editor/editor_theme.hpp>
#include <aero/editor/gizmo.hpp>
#include <aero/editor/gizmo_style.hpp>  // task E.1.5: the pure style + screen-size model
#include <aero/editor/picking.hpp>
#include <aero/editor/scene_bounds.hpp>
#include <aero/editor/selection.hpp>
#include <aero/editor/transform_command.hpp>
#include <aero/editor/transform_ops.hpp>
#include <aero/rhi/descriptors.hpp>  // task E.2.3: TextureDesc/SamplerDesc for the icon atlas
#include <aero/rhi/device.hpp>       // task E.2.3: the atlas's create/upload/destroy calls
#include <aero/rhi/internal/native_device.hpp>
#include <aero/scene/camera.hpp>         // task 4.7.1: renderScene asks whether the scene has a Camera
#include <aero/scene/mesh_renderer.hpp>  // task 3.1.5: the Material arm asks the LIVE World
#include <aero/scene/world.hpp>          // task 4.7.1: World::each<Camera>

#include "editor_theme_ui.hpp"  // task E.6.1: toImU32, toRhiColor
#include "panel_chrome_ui.hpp"  // task E.6.3: chips, roles, faces, the card fills

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <imgui.h>
#include <imgui_internal.h>  // task 3.1.5: ImRect + BeginDragDropTargetCustom (shell_ui.cpp's precedent)
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

// <ImGuizmo.h> deliberately follows <imgui.h> and lives in its own trailing include block: it does
// NOT include imgui.h (it forward-declares ImGuiWindow, then names ImDrawList / ImVec2 / ImU32 /
// ImGuiContext), and SortIncludes: CaseSensitive would hoist 'I' above 'i'. The ordering is held
// STRUCTURALLY by .clang-format's ImGuizmo category (Priority 5), not by this comment.
#include <ImGuizmo.h>

namespace engine::editor {

namespace {

constexpr std::uint32_t VIEWPORT_EXTENT_QUANTUM = 64;
// task F.1.5 (INV-7): at an equal drawn extent the inset's chain and the viewport's allocate equal textures.
static_assert(CAMERA_PREVIEW_EXTENT_QUANTUM == VIEWPORT_EXTENT_QUANTUM);
// task E.6.1: the clear is EDITOR_THEME.clear.viewport, value unchanged; the clear's alpha-1 reason (E4) moved with it.

// task E.1.2: the grid's look. The GREYS are file-local (they are chosen against the viewport's
// clear, EDITOR_THEME.clear.viewport since E.6.1); the AXIS colours are NOT -- E.3.1's Inspector
// rows and E.1.5's gizmo read the same two constants, which is what "sharing E.3.1's axis palette"
// means. E.6.1's EditorTheme is where all of them eventually live.
//
// NO DEPTH BIAS ACCOMPANIES THIS, and that is a measured result rather than an omission: a
// rasterizer depth bias does not apply to line primitives at all (D3D12 excludes points and lines
// outright, Metal says it influences triangles only, Vulkan permits it for lines but never
// guarantees it), and a sweep of 13 line depths x 5 magnitudes against a depth-writing quad moved
// nothing on any of them. So the grid cannot be pulled toward the camera by that knob, and a
// coplanar surface at y = 0 will z-fight it -- handed to E.5.2, which creates the first such
// surface. ensureInitialized's debug-draw creation call below is unchanged for the same reason.
[[nodiscard]] render::DebugGridStyle viewportGridStyle() noexcept {
    render::DebugGridStyle style{};
    style.axisXColor = AXIS_X_LINEAR;
    style.axisZColor = AXIS_Z_LINEAR;
    return style;
}

// NUL-terminated, because ImGui needs NUL-terminated text and render::tonemapOperatorLabel
// returns a std::string_view whose data() carries no such guarantee -- passing that straight to
// ImGui is the classic read-past-the-end. A switch over string LITERALS is the whole fix; the
// vocabulary is closed and tiny, so material_panel.cpp's copy-into-a-std::string scratch would be
// more machinery than the problem. TM2 pins the three literals on the engine side and I106 pins
// that the two agree.
[[nodiscard]] const char* tonemapOperatorLabelCStr(render::TonemapOperator op) {
    switch (op) {  // NO default: -- a fourth enumerator must be a -Wswitch error, never silent
        case render::TonemapOperator::None:
            return "None";
        case render::TonemapOperator::Reinhard:
            return "Reinhard";
        case render::TonemapOperator::AcesApprox:
            return "ACES";
        case render::TonemapOperator::Count:
            break;
    }
    return "Unknown";
}

// D6: colour lives HERE, never in the public header -- an ImU32 there would break the ImGui-free
// rule, which is exactly why buildSelectionOverlay tags a ROLE and the panel maps role -> style.
// The two THICKNESSES are tuning values, settled on a manual validation pass (editor/VALIDATION.md).
//
// task E.1.4: the two COLOURS are no longer stated here at all. They live in engine/render as
// SELECTION_OUTLINE_PRIMARY_DEFAULT / _SECONDARY_DEFAULT, because the GPU silhouette and the point
// marker must be the same amber and a second statement of it is a drift surface no test can see
// (D18). The multiply below is by 255.0F and the round is std::lround -- NEVER a reciprocal, because
// k * fl(1/255) is bit-unequal to fl(k/255) for 126 of the 256 byte values (E.1.1, measured) and this
// is a round trip. std::lround is not constexpr, so these cannot be namespace-scope constexpr ImU32
// the way the two literals they replace were; the conversion happens at the ONE call site below.
[[nodiscard]] ImU32 selectionImU32(Vec4 srgb) noexcept {
    const auto ch = [](float v) { return static_cast<int>(std::lround(std::clamp(v, 0.0F, 1.0F) * 255.0F)); };
    return IM_COL32(ch(srgb.x), ch(srgb.y), ch(srgb.z), ch(srgb.w));
}

// task E.1.4: the band's authored thickness, in POINTS. Resolved to an integer pixel radius so the
// band width is an exact integer and the shader's tap offsets are exact texel multiples. A 1x display
// gets a 2-pixel band and a 2x display a 4-pixel one, rather than a band that halves in apparent
// size. This is the FIRST overlay in the tree that can control its own apparent thickness: E.1.1's
// handoff table lists thick lines as unowned precisely because a LineList primitive has no width
// control on any backend. An edge-detect band does.
constexpr float SELECTION_OUTLINE_RADIUS_POINTS = 1.0F;
constexpr float SELECTION_THICKNESS = 1.0F;
constexpr float SELECTION_PRIMARY_THICKNESS = 2.0F;

// task E.1.3: the view-axis widget's look. ALL TUNING VALUES, judged by the manual validation pass,
// each named so a retune is one line -- and no tier-0 case asserts any of them (AC-21). The AXIS
// colours are NOT here: they come from axis_palette.hpp through axisColorSrgbBytes, and this file is
// the ONLY place they become an ImU32, which is the whole point of keeping ViewAxisBall style-free.
// IM_COL32 is a pure shift/or over its four arguments, so constexpr is valid -- verified against the
// pinned 1.92.8 header at :99-100 above, not assumed.
// task E.6.1: the label, hover-outline and centre-fill colours and the negative fill's alpha scale are
// EDITOR_THEME.viewport's, values unchanged.
constexpr float VIEW_AXIS_RING_THICKNESS = 1.5F;

// D7/E9: GetContentRegionAvail() is in LOGICAL units; allocation must be sized in PIXELS. A
// non-finite or non-positive scale falls back to 1.0 (the framePaceSleepMs NaN-safe idiom,
// editor_app.cpp:29) -- spelled with the negated `>` so NaN takes the fallback branch.
[[nodiscard]] std::uint32_t toPixels(float logical, float scale) noexcept {
    const float safeScale = (scale > 0.0F) ? scale : 1.0F;
    const long rounded = std::lround(static_cast<double>(logical) * static_cast<double>(safeScale));
    return rounded < 1 ? 1U : static_cast<std::uint32_t>(rounded);
}

// task E.1.3: the half-open containment rule, lifted VERBATIM from the four comparisons that were
// inline in overlayOwnsPress -- including the degenerate-rect guard that makes an empty rect own
// nothing. Extracting it is what stops the widget's rect acquiring a subtly different rule from the
// overlay row's. `min.x <= p.x < max.x`, and the negated `>` is the file's NaN-safe idiom: a
// non-finite extent takes the "owns nothing" branch.
[[nodiscard]] bool containsHalfOpen(Vec2 point, Vec2 rectMin, Vec2 rectMax) noexcept {
    if (!(rectMax.x > rectMin.x) || !(rectMax.y > rectMin.y)) {
        return false;
    }
    return point.x >= rectMin.x && point.x < rectMax.x && point.y >= rectMin.y && point.y < rectMax.y;
}

// The shared "nothing to show" path (D11/D12): a centred one-line message, no image, no request.
void drawUnavailableMessage(const char* reason) {
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const ImVec2 textSize = ImGui::CalcTextSize(reason);
    const ImVec2 cursor = ImGui::GetCursorPos();
    ImGui::SetCursorPos(ImVec2(cursor.x + (avail.x - textSize.x) * 0.5F, cursor.y + (avail.y - textSize.y) * 0.5F));
    ImGui::TextUnformatted(reason);
}

// Task 2.3.3 -- the ONLY place our enums touch ImGuizmo's. Both are total over the enum with NO
// default: (adding a GizmoOperation enumerator is caught by clang-tidy's
// bugprone-switch-missing-default-case, the DOCK_SLOT_COUNT discipline in its switch form).
// ImGuizmo::OPERATION and ImGuizmo::MODE are UNSCOPED enums (ImGuizmo.h:188,217), so the
// enumerators are spelled bare (ImGuizmo::TRANSLATE, ImGuizmo::LOCAL, ...).
[[nodiscard]] ImGuizmo::OPERATION toImGuizmoOperation(GizmoOperation op) noexcept {
    ImGuizmo::OPERATION result = ImGuizmo::TRANSLATE;
    switch (op) {
        case GizmoOperation::Translate:
            result = ImGuizmo::TRANSLATE;
            break;
        case GizmoOperation::Rotate:
            result = ImGuizmo::ROTATE;
            break;
        case GizmoOperation::Scale:
            result = ImGuizmo::SCALE;
            break;
    }
    return result;
}

[[nodiscard]] ImGuizmo::MODE toImGuizmoMode(GizmoSpace space) noexcept {
    ImGuizmo::MODE result = ImGuizmo::WORLD;
    switch (space) {
        case GizmoSpace::Local:
            result = ImGuizmo::LOCAL;
            break;
        case GizmoSpace::World:
            result = ImGuizmo::WORLD;
            break;
    }
    return result;
}

// task E.1.5 -- THE ONLY PLACE A GizmoStyle BECOMES AN ImGuizmo::Style, and the only table that maps
// GizmoColor to ImGuizmo::COLOR. Total over GizmoColor by construction (one entry per enumerator, in
// order), and the static_assert below is the teeth: a port bump that grows ImGuizmo::COLOR fails to
// compile HERE rather than leaving a slot at the library default. ImGuizmo::COLOR is an UNSCOPED enum
// (ImGuizmo.h:277), so the enumerators are spelled bare, exactly as toImGuizmoOperation does.
constexpr std::array<ImGuizmo::COLOR, GIZMO_COLOR_COUNT> IMGUIZMO_COLOR_SLOT{ImGuizmo::DIRECTION_X,
                                                                             ImGuizmo::DIRECTION_Y,
                                                                             ImGuizmo::DIRECTION_Z,
                                                                             ImGuizmo::PLANE_X,
                                                                             ImGuizmo::PLANE_Y,
                                                                             ImGuizmo::PLANE_Z,
                                                                             ImGuizmo::SELECTION,
                                                                             ImGuizmo::INACTIVE,
                                                                             ImGuizmo::TRANSLATION_LINE,
                                                                             ImGuizmo::SCALE_LINE,
                                                                             ImGuizmo::ROTATION_USING_BORDER,
                                                                             ImGuizmo::ROTATION_USING_FILL,
                                                                             ImGuizmo::HATCHED_AXIS_LINES,
                                                                             ImGuizmo::TEXT,
                                                                             ImGuizmo::TEXT_SHADOW};
static_assert(static_cast<std::size_t>(ImGuizmo::COLOR::COUNT) == GIZMO_COLOR_COUNT);
// AND THE TABLE MUST BE THE IDENTITY, which is a SECOND claim and breaks independently of the count.
// GizmoColor mirrors ImGuizmo::COLOR in order (ImGuizmo.h:277-295), so slot i must be enumerator i.
// WITHOUT THIS, A PERMUTED TABLE IS INVISIBLE TO EVERY TIER: applyGizmoStyle writes Colors[SLOT[i]]
// and imGuizmoStyleReadback reads Colors[SLOT[i]], so the table CANCELS and the round trip is the
// identity for ANY injective permutation. MEASURED, not reasoned -- swapping DIRECTION_X and
// DIRECTION_Z here left I124 passing 80 of 80 assertions while the X arrow rendered BLUE on screen.
// It is the "both sides computed from one source" species E.1.2 recorded, wearing a real round trip
// as a disguise, and a compile error is a stronger witness than a red test: it also catches an
// UPSTREAM REORDER of ImGuizmo::COLOR that leaves COUNT unchanged, which no test could ever see.
static_assert([] {
    for (std::size_t i = 0; i < GIZMO_COLOR_COUNT; ++i) {
        if (IMGUIZMO_COLOR_SLOT[i] != static_cast<ImGuizmo::COLOR>(i)) {
            return false;
        }
    }
    return true;
}());

// DIVIDE by 255, never multiply by a reciprocal: k * fl(1/255) is bit-unequal to fl(k/255) for 126 of
// the 256 byte values (E.1.1, MEASURED -- and it looks identical to six significant digits), and I124
// asserts this is an exact round trip through ImGui's own IM_F32_TO_INT8_SAT.
[[nodiscard]] ImVec4 toImVec4(Rgba8 color) noexcept {
    return ImVec4(static_cast<float>(color[0]) / 255.0F, static_cast<float>(color[1]) / 255.0F,
                  static_cast<float>(color[2]) / 255.0F, static_cast<float>(color[3]) / 255.0F);
}

// EVERY knob, EVERY submitted frame, BEFORE Manipulate: mScreenFactor is computed inside Manipulate's
// ComputeContext (ImGuizmo.cpp:1128), the style is ONE process-wide global (GetStyle() returns
// gContext.mStyle, :815-818) with exactly one consumer today, and a per-frame write is idempotent and
// self-healing against any future writer -- E.6.1's theme is the obvious one. Runs whether or not the
// gizmo is ENABLED this frame: Enable(false) skips the Handle* block only (:2704) and the four Draw*
// calls still run (:2722-2725), so the greyed handles during a camera gesture or over the corner
// widget are drawn with THIS style's thicknesses and INACTIVE colour, not the library's.
// task E.6.1 (D10): the lengths at the live UI scale, through the pure scaledGizmoStyle -- written ONCE
// here, so the library's style is the theme's at that scale and no second writer exists.
void applyGizmoStyle(const GizmoStyle& style, const GizmoScreenSize& size, float uiScale) {
    const GizmoStyle scaled = scaledGizmoStyle(style, uiScale);
    ImGuizmo::Style& target = ImGuizmo::GetStyle();
    target.TranslationLineThickness = scaled.translationLineThicknessPoints;
    target.TranslationLineArrowSize = scaled.translationArrowSizePoints;
    target.RotationLineThickness = scaled.rotationLineThicknessPoints;
    target.RotationOuterLineThickness = scaled.rotationScreenRingThicknessPoints;
    target.ScaleLineThickness = scaled.scaleLineThicknessPoints;
    target.ScaleLineCircleSize = scaled.scaleDiscRadiusPoints;
    target.HatchedAxisLineThickness = scaled.hatchedAxisThicknessPoints;
    target.CenterCircleSize = scaled.centerDiscRadiusPoints;
    for (std::size_t i = 0; i < GIZMO_COLOR_COUNT; ++i) {
        target.Colors[IMGUIZMO_COLOR_SLOT[i]] = toImVec4(scaled.colors[i]);
    }
    ImGuizmo::SetGizmoSizeClipSpace(size.clipSpaceSize);
    // +X is +X from every side. Unity, Unreal, Blender and Godot never flip; a foreshortened axis
    // hides at the threshold below instead. With this false, mAxisFactor is 1.f unconditionally
    // (ImGuizmo.cpp:1217-1219) and the hatched stub (:1623, :1458) can never draw -- which is why the
    // style's hatched thickness is 0, and why GIZMO_HATCHED_AXIS_SRGB is unobservable by any tier.
    ImGuizmo::AllowAxisFlip(false);
    // CROSSED, AND THE NAMES ARE THE LIBRARY'S. Verified at ImGuizmo.cpp:1229-1230 against the setters
    // at :2657-2660 and :2667-2670: SetPlaneLimit feeds mPlaneLimit, which :1230 compares against the
    // AXIS's projected clip LENGTH; SetAxisLimit feeds mAxisLimit, which :1229 compares against the
    // PLANE's projected clip AREA. The header's comments (ImGuizmo.h:268, :272) describe the NAMES,
    // not the code. I125 pins each line to the member it must name; NO runtime tier can read either
    // value -- there is no getter -- so validation row 5 is the whole behavioural cover, and a port
    // bump that un-crosses these leaves I125 green and inverts the picture silently. RE-READ
    // :1229-1230 AT EVERY PORT BUMP.
    ImGuizmo::SetPlaneLimit(size.axisHideClipLength);
    ImGuizmo::SetAxisLimit(size.planeHideClipArea);
}

// THE style, built once at namespace scope from the constexpr derivation. Not a member: it depends on
// nothing the panel owns, and a second panel would use the identical value.
constexpr GizmoStyle GIZMO_STYLE = defaultGizmoStyle();

}  // namespace

ViewportPanel::ViewportPanel(rhi::Device& deviceIn) noexcept : device(&deviceIn), cameraPreview(&deviceIn) {}

// task E.2.3: the panel's first user-declared destructor. See the header for why it suppresses
// nothing and why the Device is guaranteed to outlive it.
ViewportPanel::~ViewportPanel() { destroyIconAtlas(); }

void ViewportPanel::destroyIconAtlas() noexcept {
    if (device == nullptr) {
        return;
    }
    // Reverse creation order, and IDEMPOTENT: both handles are zeroed, so a second call and a call on
    // a panel that never initialised are both no-ops. destroySampler/destroyTexture are themselves
    // no-ops on an invalid handle; the guards are here so the members cannot be left dangling.
    if (iconAtlasSampler.valid()) {
        device->destroySampler(iconAtlasSampler);
        iconAtlasSampler = {};
    }
    if (iconAtlasTexture.valid()) {
        device->destroyTexture(iconAtlasTexture);
        iconAtlasTexture = {};
    }
}

const char* ViewportPanel::id() const noexcept { return "Viewport"; }
DockSlot ViewportPanel::defaultDockSlot() const noexcept { return DockSlot::Center; }
PanelOptions ViewportPanel::options() const noexcept {
    return {.noScrollbar = true, .noPadding = true, .noScrollWithMouse = true};
}

EditorCamera& ViewportPanel::camera() noexcept { return editorCamera; }
const EditorCamera& ViewportPanel::camera() const noexcept { return editorCamera; }

// ---- task 3.1.5 ----------------------------------------------------------------------------------
render::ForwardRenderer* ViewportPanel::sceneForwardRenderer() noexcept {
    return sceneRenderer ? &sceneRenderer->renderer() : nullptr;
}

scene_render::AssetBindingTable* ViewportPanel::sceneAssetBindings() noexcept {
    return sceneRenderer ? &sceneRenderer->bindings() : nullptr;
}

// ---- task 3.6.3 ----------------------------------------------------------------------------------
const render::PostProcess* ViewportPanel::postProcess() const noexcept { return post ? &*post : nullptr; }

// ---- task E.1.1 ----------------------------------------------------------------------------------
render::DebugDraw* ViewportPanel::debugDraw() noexcept { return debugDrawer ? &*debugDrawer : nullptr; }
const render::DebugDraw* ViewportPanel::debugDraw() const noexcept { return debugDrawer ? &*debugDrawer : nullptr; }

// task E.1.5: the read-back seam. ImGui's OWN packer, not a hand-written one -- the whole point is
// that I124 asserts the REAL round trip the draw list will perform (imgui.cpp:2906,
// IM_F32_TO_INT8_SAT at imgui_internal.h:293), so a swapped R and B in the shifts below is a byte off
// HERE rather than only on screen.
//
// WHAT I124 CANNOT SEE, stated because an earlier version of this comment claimed otherwise: a
// PERMUTED IMGUIZMO_COLOR_SLOT. This loop and applyGizmoStyle's both index through that one table, so
// it cancels and the round trip is the identity for any injective permutation -- measured, I124
// passed 80 of 80 with DIRECTION_X and DIRECTION_Z swapped. The identity static_assert beside the
// table is what actually closes that, at COMPILE time. Do not index this loop by a second,
// independent expression to "fix" it: the assert is stronger, and two spellings of one mapping is
// exactly the drift the single table exists to prevent.
GizmoStyle ViewportPanel::imGuizmoStyleReadback() noexcept {
    const ImGuizmo::Style& source = ImGuizmo::GetStyle();
    GizmoStyle out{};
    out.translationLineThicknessPoints = source.TranslationLineThickness;
    out.translationArrowSizePoints = source.TranslationLineArrowSize;
    out.rotationLineThicknessPoints = source.RotationLineThickness;
    out.rotationScreenRingThicknessPoints = source.RotationOuterLineThickness;
    out.scaleLineThicknessPoints = source.ScaleLineThickness;
    out.scaleDiscRadiusPoints = source.ScaleLineCircleSize;
    out.hatchedAxisThicknessPoints = source.HatchedAxisLineThickness;
    out.centerDiscRadiusPoints = source.CenterCircleSize;
    for (std::size_t i = 0; i < GIZMO_COLOR_COUNT; ++i) {
        const ImU32 packed = ImGui::ColorConvertFloat4ToU32(source.Colors[IMGUIZMO_COLOR_SLOT[i]]);
        out.colors[i] = Rgba8{static_cast<std::uint8_t>((packed >> IM_COL32_R_SHIFT) & 0xFFU),
                              static_cast<std::uint8_t>((packed >> IM_COL32_G_SHIFT) & 0xFFU),
                              static_cast<std::uint8_t>((packed >> IM_COL32_B_SHIFT) & 0xFFU),
                              static_cast<std::uint8_t>((packed >> IM_COL32_A_SHIFT) & 0xFFU)};
    }
    return out;
}

// THE ARM-TIME DECISION, and it is a GEOMETRIC test on purpose -- see the header for the regression
// this replaces. Reads the rect the LAST DRAWN FRAME recorded (step 9b), which is what makes it
// answerable at step 8b, before this frame's strip has been submitted.
//
// An EMPTY rect owns nothing: that is the first frame, and any frame that returned before step 9b.
// The negated `>` is the file's own NaN-safe idiom (a non-finite extent takes the "owns nothing"
// branch), and the half-open `< max` matches the FIRE step's own image-rect test one screen below.
bool ViewportPanel::overlayOwnsPress(Vec2 pressPoints, Vec2 imageOrigin, Vec2 imageSize) const noexcept {
    if (containsHalfOpen(pressPoints, overlayRowTopLeft, overlayRowBottomRight)) {
        return true;
    }
    if (hudOwnsPoint(latchedHudLayout, pressPoints)) {  // task E.6.3 (D9): the HUD's SCREEN rects, as last drawn
        return true;
    }
    return viewAxisOwnsPoint(pressPoints, imageOrigin, imageSize);
}

// task E.1.3 (code-review round): the view-axis widget's rect, computed from THIS frame's image rect.
// viewAxisRect is PURE, so unlike the row's latched rect there is no staleness argument to make at
// all -- and it returns a DEGENERATE rect when the widget is not visible, which containsHalfOpen's own
// guard turns into "owns nothing" with no second predicate. The widget hiding and the widget owning
// nothing are therefore the SAME fact (D16), not two that have to be kept in step.
//
// The claim is on the whole RECT, not on the balls: a press on the widget's empty space -- inside the
// square, on no ball and not on the badge -- is still chrome and must not deselect the scene entity
// behind it. task E.6.3 (the code-review round): the rect is the divider CIRCLE's bounding square
// (viewAxisCircleRect -- viewAxisRect grown by viewAxisCircleGap, degenerate exactly when it is), because
// the circle reaches five past the half-extent rect at the middle of each side and is drawn over the
// scene; the HUD's keep test reads the same box. A press one point outside it picks normally.
//
// TWO CONSUMERS, ONE RECT: overlayOwnsPress above (the scene pick) and updateGizmo's ImGuizmo::Enable
// term (the transform handles). Both presses belong to the widget, and a rule written twice is a rule
// that eventually disagrees with itself.
bool ViewportPanel::viewAxisOwnsPoint(Vec2 pointPoints, Vec2 imageOrigin, Vec2 imageSize) const noexcept {
    if (!viewAxisEnabledValue) {
        return false;  // task E.2.4 (D12): hiding the widget and the widget owning nothing are ONE fact
    }
    Vec2 axisMin{};
    Vec2 axisMax{};
    viewAxisCircleRect(imageOrigin, imageSize, lastUiScale, axisMin, axisMax);
    return containsHalfOpen(pointPoints, axisMin, axisMax);
}

// task E.1.3: the widget's rect as THIS frame's last drawn image implies it. Reported through
// lastImageSizePoints -- the same latched value pickAt already uses -- because a test asks between
// frames, when there is no live ImGui image rect to read. `imageOrigin` is not latched anywhere, so
// these report the rect in IMAGE-RELATIVE points with the origin at {0,0}; a caller comparing against
// a screen position adds the origin itself, exactly as the overlay's own draw loop does.
Vec2 ViewportPanel::viewAxisRectMin() const noexcept {
    if (!viewAxisEnabledValue) {
        return Vec2{};  // task E.2.4: the DEGENERATE rect -- the same answer viewAxisRect gives when
                        // the widget hides for being too small (E.1.3's D16), so containsHalfOpen's
                        // own guard turns it into "owns nothing" with no second predicate
    }
    Vec2 rectMin{};
    Vec2 rectMax{};
    viewAxisRect(Vec2::zero(), lastImageSizePoints, lastUiScale, rectMin, rectMax);
    return rectMin;
}

Vec2 ViewportPanel::viewAxisRectMax() const noexcept {
    if (!viewAxisEnabledValue) {
        return Vec2{};  // task E.2.4: the same degenerate rect viewAxisRectMin returns, so the pair is
                        // EMPTY rather than half-answered
    }
    Vec2 rectMin{};
    Vec2 rectMax{};
    viewAxisRect(Vec2::zero(), lastImageSizePoints, lastUiScale, rectMin, rectMax);
    return rectMax;
}

const render::RenderTarget* ViewportPanel::outputTarget() const noexcept { return target ? &*target : nullptr; }

std::uint32_t ViewportPanel::lastUnresolvedMeshes() const noexcept {
    return sceneRenderer ? sceneRenderer->lastUnresolvedMeshes() : 0U;
}

std::uint32_t ViewportPanel::lastUnresolvedMaterials() const noexcept {
    return sceneRenderer ? sceneRenderer->lastUnresolvedMaterials() : 0U;
}

PickResult ViewportPanel::pickAt(const World& world, Vec2 ndc) const {
    // ONE pick, THIS panel's state, no ImGui: the click (updatePick), the accept-time peek and tick()'s
    // drain all come here, so a drop that was offered and a drop that is applied can never disagree about
    // which entity was under the cursor. `lastImageSizePoints` is the last DRAWN image rect; a panel that
    // has never drawn has a zero size, which pickEntity handles as any degenerate viewport (no point hit).
    // task E.2.3: `.iconRadiusPoints` BEFORE `.meshBounds` -- a designated initialiser must follow
    // declaration order in C++20, and clang only WARNS about a wrong one. Zero when the toggle is off:
    // no icon is drawn, so no icon is clickable.
    // task E.6.1: both radii at the live UI scale (D10); designated, in declaration order.
    const float iconRadius = gizmosEnabledValue ? VIEWPORT_ICON_HALF_POINTS * lastUiScale : 0.0F;
    const PickRequest request{.ndc = ndc,
                              .aspect = lastAspect,
                              .viewportSizePoints = lastImageSizePoints,
                              .pointRadiusPoints = POINT_PICK_RADIUS_POINTS * lastUiScale,
                              .iconRadiusPoints = iconRadius,
                              .meshBounds = meshBounds,
                              .meshGeometry = meshGeometry};
    return pickEntity(world, editorCamera, request);
}

void ViewportPanel::acceptViewportAssetDrop(PanelContext& context, Vec2 imageOrigin, Vec2 avail) {
    const ImGuiPayload* const payload = ImGui::GetDragDropPayload();  // PEEK -- no accept yet
    if (payload == nullptr || !payload->IsDataType(ASSET_PAYLOAD_TYPE)) {
        return;
    }
    const std::optional<AssetDragPayload> asset = decodeAssetDragPayload(payload->Data, payload->DataSize);
    if (!asset.has_value()) {
        return;
    }
    const ImGuiIO& io = ImGui::GetIO();
    const Vec2 ndc = viewportNdc(Vec2{io.MousePos.x, io.MousePos.y}, imageOrigin, avail);
    const auto kind = static_cast<AssetKind>(asset->kind);
    // A Material payload needs to know whether the entity UNDER THE CURSOR has a MeshRenderer, so the
    // peek runs a real pick, at the hover position, this frame. One pick per frame during a drag; this
    // panel already pays one per click.
    bool targetHasMesh = false;
    if (kind == AssetKind::Material) {
        const Entity hit = pickAt(context.world, ndc).entity;
        targetHasMesh = hit.valid() && context.world.has<MeshRenderer>(hit);
    }
    if (classifyAssetDrop(kind, DropSurface::Viewport, targetHasMesh, /*fieldKind=*/std::nullopt) == DropAction::None) {
        return;  // REFUSED AT PEEK: AcceptDragDropPayload is never called, so ImGui draws no highlight
    }
    if (ImGui::AcceptDragDropPayload(ASSET_PAYLOAD_TYPE) != nullptr) {
        // RECORD ONLY. Placement is resolved in tick(), from the same camera state the command sees.
        pendingAssetDrop = ViewportAssetDrop{.payload = *asset, .ndc = ndc};
    }
}

void ViewportPanel::ensureInitialized([[maybe_unused]] rhi::Extent2D firstExtent) {
    if (status != Status::Uninitialized) {
        return;
    }
    // `#if defined(...)` -- the exact spelling editor_reflection.cpp:5 already uses for
    // AERO_EDITOR_REFLECTION. Never `#if !AERO_EDITOR_SHADERS`: an undefined macro there is a
    // -Wundef trap, and matching the existing precedent keeps both degradation paths grep-able.
#if defined(AERO_EDITOR_SHADERS)
    shaderVfs.mount(std::make_unique<DirectoryBackend>(AERO_SHADERS_DIR));
    // task 3.6.3: `post` FIRST -- it owns the HDR target the scene renderer is then built against, so
    // the two are engaged together or neither is.
    post = render::PostProcess::create(*device, shaderVfs, firstExtent,
                                       {.outputColorFormat = rhi::TextureFormat::RGBA8Unorm,
                                        .outputDepthFormat = rhi::TextureFormat::Invalid,
                                        // task E.1.4: the mask pass reads this depth with
                                        // LoadOp::Load, and an unstored depth is GARBAGE on a tiler
                                        // rather than stale (D2).
                                        .sceneDepthStore = true,
                                        .quantum = VIEWPORT_EXTENT_QUANTUM});
    if (!post) {
        status = Status::Unavailable;
        unavailableReason = "post-process creation failed (are res://fullscreen.vert / res://tonemap.frag cooked?)";
        return;
    }
    // task 3.6.3: `.depth = false` -- nothing depth-tests into this target any more. The scene's depth
    // lives on the HDR target inside `post`; the only thing drawn here is a depth-off fullscreen
    // triangle.
    target = render::RenderTarget::create(
        *device, firstExtent,
        {.colorFormat = rhi::TextureFormat::RGBA8Unorm, .depth = false, .quantum = VIEWPORT_EXTENT_QUANTUM});
    if (!target) {
        post.reset();
        status = Status::Unavailable;
        unavailableReason = "render target creation failed";
        return;
    }
    // task 3.6.3: built against the HDR target's formats, NOT this panel's output target's -- that is
    // the seam, and PP5 asserts it is real rather than asserted.
    sceneRenderer =
        scene_render::SceneRenderer::create(*device, shaderVfs, post->sceneColorFormat(), post->sceneDepthFormat());
    if (!sceneRenderer) {
        target.reset();
        post.reset();
        status = Status::Unavailable;
        unavailableReason = "scene renderer creation failed (are res://scene.vert/.frag cooked?)";
        return;
    }
    // task E.1.1: the debug batch and its four pipelines, built against the SAME HDR pair the
    // SceneRenderer was, so a line records into the scene pass with matching formats and is
    // depth-tested against the geometry that pass just drew. ALL-OR-NOTHING with the three above:
    // one attempt, latched, and a failure resets everything already made.
    debugDrawer = render::DebugDraw::create(
        *device, shaderVfs, {.colorFormat = post->sceneColorFormat(), .depthFormat = post->sceneDepthFormat()});
    if (!debugDrawer) {
        sceneRenderer.reset();
        target.reset();
        post.reset();
        status = Status::Unavailable;
        unavailableReason = "debug draw creation failed (are res://debug_line.* / res://debug_billboard.* cooked?)";
        return;
    }
    // task E.2.3: the icon atlas. DELIBERATELY NOT ALL-OR-NOTHING with the five objects above it: on
    // any failure both handles stay invalid, DebugDraw independently falls back to its own 1x1 white
    // texel and default sampler (proven by DG9), and every icon renders as a SOLID TINTED SQUARE.
    // Degraded and obvious, never a crash and never an invisible feature -- and a viewport that
    // refuses to exist because a 64 KiB upload failed would be strictly worse.
    // hasBillboardTexture() is what a test reads to tell the two states apart (I130).
    {
        std::vector<std::uint8_t> atlas(VIEWPORT_ICON_ATLAS_BYTES);
        if (!buildViewportIconAtlas(atlas)) {
            AERO_LOG_ERROR("editor: viewport icon atlas could not be rasterised - icons will draw as solid squares");
        } else {
            const rhi::TextureDesc desc{.format = rhi::TextureFormat::RGBA8Unorm,
                                        .usage = rhi::TextureUsage::Sampler,
                                        .width = VIEWPORT_ICON_ATLAS_WIDTH,
                                        .height = VIEWPORT_ICON_ATLAS_HEIGHT};
            iconAtlasTexture = device->createTexture(desc);
            if (iconAtlasTexture.valid()) {
                device->setDebugName(iconAtlasTexture, "viewport-icons");
            }
            const std::span<const std::uint8_t> atlasBytes{atlas};
            if (!iconAtlasTexture.valid() || !device->uploadTexture(iconAtlasTexture, 0, std::as_bytes(atlasBytes))) {
                AERO_LOG_ERROR("editor: viewport icon atlas upload failed - icons will draw as solid squares");
                destroyIconAtlas();
            } else {
                iconAtlasSampler = device->createSampler({.minFilter = rhi::Filter::Linear,
                                                          .magFilter = rhi::Filter::Linear,
                                                          .mipmapMode = rhi::MipmapMode::Nearest,
                                                          .addressU = rhi::AddressMode::ClampToEdge,
                                                          .addressV = rhi::AddressMode::ClampToEdge,
                                                          .addressW = rhi::AddressMode::ClampToEdge});
                if (!iconAtlasSampler.valid()) {
                    AERO_LOG_ERROR("editor: viewport icon sampler creation failed - icons will draw as squares");
                    destroyIconAtlas();
                }
            }
        }
        // UNCONDITIONAL, with whatever pair survived: an invalid handle in either position
        // independently selects that position's built-in default, which is the contract
        // debug_draw.hpp states and DG9 proves.
        debugDrawer->setBillboardTexture(iconAtlasTexture, iconAtlasSampler);
    }
    // task E.1.4: built against the OUTPUT target's formats, NOT the HDR pair -- this is the one GPU
    // object in the panel built against `target`, and the asymmetry is the point of this comment: the
    // outline composites into the already-tonemapped image, so it is editor chrome rather than scene
    // content. ALL-OR-NOTHING with the four above it, and the reset order is the reverse of creation.
    selectionOutline = render::SelectionOutline::create(
        *device, shaderVfs,
        {.outputColorFormat = target->colorFormat(), .outputDepthFormat = rhi::TextureFormat::Invalid});
    if (!selectionOutline) {
        destroyIconAtlas();  // task E.2.3: released BEFORE the DebugDraw that borrows it
        debugDrawer.reset();
        sceneRenderer.reset();
        target.reset();
        post.reset();
        status = Status::Unavailable;
        unavailableReason = "selection outline creation failed (is res://selection_outline.frag cooked?)";
        return;
    }
    status = Status::Ready;
#else  // -DAERO_SHADER_TOOLS=OFF (D12)
    status = Status::Unavailable;
    unavailableReason = "Viewport unavailable " AERO_GLYPH_EM_DASH " built without AERO_SHADER_TOOLS";
    AERO_LOG_WARN("editor: viewport disabled " AERO_GLYPH_EM_DASH
                  " built with -DAERO_SHADER_TOOLS=OFF (no cooked shaders)");
#endif
}

void ViewportPanel::onDraw(PanelContext& context) {
    gameImageRectValue.valid = false;  // task 4.7.1: true again only on a frame that draws the image
    // Step 1 (E1): a NaN-safe negated `>` so a degenerate/zero-area panel returns before ANYTHING —
    // no init, no resize, no Image, no request. Covers minimize, collapse and a zero-size dock node.
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    if (!(avail.x > 0.0F) || !(avail.y > 0.0F)) {
        return;
    }

    // Step 2 (D7/E9): size the allocation in PIXELS.
    const ImGuiIO& io = ImGui::GetIO();
    const rhi::Extent2D pixels{toPixels(avail.x, io.DisplayFramebufferScale.x),
                               toPixels(avail.y, io.DisplayFramebufferScale.y)};
    // task E.1.4: captured HERE and read in renderScene, because renderScene must not call ImGui
    // (2.2.3 INV-3). The same value toPixels already reads, stored rather than recomputed.
    lastFramebufferScale = io.DisplayFramebufferScale.x;
    // task E.6.1: captured HERE, read in renderScene, pickAt and the rect accessors, which must not call
    // ImGui (2.2.3 INV-3) -- the E.1.4 pattern.
    lastUiScale = currentUiScale();

    // Step 3 (D11): lazy, latched, one-attempt initialisation.
    ensureInitialized(pixels);

    // Step 3b (task F.1.3): Delete, Backspace and Cmd/Ctrl+D act on the selection while THIS window holds the keyboard.
    // The default routing, RouteFocused, is the Hierarchy's model (E25/E26) and a reasoned deviation from RouteGlobal:
    // one window holds the keyboard, so one press reaches one panel, and the `##viewoptions` popup (its own root
    // window) never reaches these keys. It sits above step 4 so an Unavailable viewport keeps them. Each Shortcut is
    // called on every live frame, because a route is submitted for the NEXT frame. `gesture` is the latched gesture
    // and ImGuizmo::IsUsing() the pre-Manipulate reading the tool keys make.
    const bool editKeysLive = viewportEditKeysLive({.playActive = context.play.active(),
                                                    .gesture = gesture.gesture,
                                                    .gizmoUsing = ImGuizmo::IsUsing(),
                                                    .textInputWanted = io.WantTextInput});
    if (editKeysLive) {
        const bool deletePressed = ImGui::Shortcut(ImGuiKey_Delete);
        const bool backspacePressed = ImGui::Shortcut(ImGuiKey_Backspace);
        const bool duplicatePressed = ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_D);
        if (deletePressed || backspacePressed) {
            pushDeleteEntities(context, context.selection.entities());
        } else if (duplicatePressed && pushDuplicateEntities(context, context.selection.entities())) {
            pendingReveal = context.selection.primary();  // F.1.2's channel; EditorApp hands it to revealPicked
        }
    }

    // Step 4. The `!target` half is defensive (status == Ready is set only alongside a live target
    // in ensureInitialized) and is what lets every access below be a CHECKED optional access.
    if (status != Status::Ready || !target || !post || !debugDrawer || !selectionOutline) {
        drawUnavailableMessage(unavailableReason != nullptr ? unavailableReason : "Viewport unavailable");
        return;
    }

    // task 4.7.1 (D7): a playing viewport is the GAME's picture, not an editing surface. `inPlay` is read from the
    // const play session once per frame; the FIRST drawn frame of a session drops every half-finished editor gesture,
    // so play never moves the editor camera and Stop finds it exactly where Play left it.
    const bool inPlay = context.play.active();
    if (inPlay && !drewInPlayValue) {
        viewSnap.cancel();
        pickArmed = false;
        gesture = {};
    }
    drewInPlayValue = inPlay;

    // Step 5.
    // task 3.6.3: THE TWO RESIZES ARE ADJACENT and driven by the SAME `pixels`, which is what makes
    // the resolve's 1:1 blit true BY CONSTRUCTION rather than by two call sites that could drift.
    // Reallocating the HDR target inside the draw walk is safe and is NOT the I96 violation it
    // resembles: I96 is about ordering against ImGui's CONSUMPTION, and ImGui never sees this
    // texture -- only `target`'s, whose resize is the line below and must stay there.
    //
    // BOTH RESULTS ARE CHECKED AND EITHER FAILURE LATCHES. An earlier draft discarded the HDR
    // target's, on the theory that resolve() would then log once and the picture would fall back to
    // the clear colour. THAT IS FALSE, and it is false in three ways at once. renderScene returns at
    // its own `if (!sceneFrame)` -- ABOVE target->beginFrame, post->resolve and target->endFrame --
    // so the one latched diagnostic designed for a not-renderable pass is unreachable on this path.
    // RenderTarget::resize zeroes its allocation extent before allocate() can fail, so every
    // subsequent frame re-runs allocate() and re-emits its ERROR: once per frame, forever, with the
    // editor's err counter climbing. And target->resize (4 B/texel) can still SUCCEED where the
    // RGBA16Float pair (8 B/texel) failed, reallocating the very texture ImGui is about to sample --
    // which nothing then renders into, so ImGui::Image below would sample UNDEFINED CONTENT rather
    // than a clear colour. Latching is what the output target has always done here; the HDR one gets
    // the same treatment, and the panel says which of the two failed.
    const bool sceneResized = post->resize(pixels);
    const bool outputResized = target->resize(pixels);
    if (!sceneResized || !outputResized) {
        status = Status::Unavailable;
        unavailableReason = sceneResized ? "render target allocation failed" : "HDR scene target allocation failed";
        drawUnavailableMessage(unavailableReason);
        return;
    }

    // Step 6: the native handle, as void*. Never pass 0 to ImGui (F3) -- a null accessor result takes
    // the message path instead.
    void* const native = rhi::internal::NativeDeviceAccessor::texture(*device, target->colorTexture());
    if (native == nullptr) {
        drawUnavailableMessage("texture unavailable");
        return;
    }

    // Step 7: the UV sub-rect (D5/D6) -- textureExtent() >= drawExtent() always (INV-1), so uvMax is
    // in (0,1].
    const rhi::Extent2D drawExtent = target->drawExtent();
    const rhi::Extent2D textureExtent = target->textureExtent();
    const ImVec2 uvMax{static_cast<float>(drawExtent.width) / static_cast<float>(textureExtent.width),
                       static_cast<float>(drawExtent.height) / static_cast<float>(textureExtent.height)};

    // Step 8: ImTextureID is an ImU64 holding the raw native texture pointer (F1/F3, imgui.h:345 +
    // imgui_impl_sdlgpu3.cpp:33). A pointer-to-integer conversion is the only way to spell that.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto texId = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(native));
    const ImVec2 imageOrigin = ImGui::GetCursorScreenPos();
    ImGui::Image(texId, avail, ImVec2(0, 0), uvMax);

    // --- 8b. navigation (task 2.3.1). `hovered` is captured HERE, immediately after the Image and
    // BEFORE the overlay text, so it refers to the image item and not to a label drawn over it.
    // ImGui::Image submits its item with id 0, so IsItemHovered() works (ItemAdd sets HoveredRect
    // regardless of id) but SetItemKeyOwner does NOT (it returns false for id 0) -- the wheel is
    // claimed by ImGuiWindowFlags_NoScrollWithMouse in options() instead. See plan C1.
    // task 4.7.1: the ONE gate for every hover-read below -- the fly keys, F, the tool keys, the wheel and the pick.
    const bool hovered = !inPlay && ImGui::IsItemHovered();
    // task E.6.3 (D9): the image rect as ImGui LAID IT OUT -- the item, inset by ImageBorderSize (the theme's is 0) --
    // read here, before any later item replaces the last-item data. The HUD lays out against this, never `avail`.
    const float imageBorder = ImGui::GetStyle().ImageBorderSize;
    const ImVec2 imageItemMin = ImGui::GetItemRectMin();
    const ImVec2 imageItemMax = ImGui::GetItemRectMax();
    const Vec2 hudImageMin{imageItemMin.x + imageBorder, imageItemMin.y + imageBorder};
    const Vec2 hudImageMax{imageItemMax.x - imageBorder, imageItemMax.y - imageBorder};
    lastImageSizePoints = Vec2{avail.x, avail.y};  // task 3.1.5: what pickAt needs, latched here
    gameImageRectValue = GameImageRect{.min = hudImageMin, .max = hudImageMax, .valid = true};  // task 4.7.1 (A3)

    // --- 8b-drop (task 3.1.5). BEFORE the gesture block, so a live payload suppresses the very
    // inputs computed just below it. While ANY drag payload is live the viewport is a DROP TARGET,
    // not an input surface -- the Hierarchy's own signal, applied here. Suppressing `hovered` for
    // the gesture, the pick and the F-focus guard is enough AND is the minimum: the drop target
    // itself tests the mouse against a RECT, not IsItemHovered, so it is unaffected.
    const bool dragActive = ImGui::GetDragDropPayload() != nullptr;
    const bool inputHovered = hovered && !dragActive;
    if (dragActive && !inPlay) {  // task 4.7.1 (D4): nothing drops into a playing scene
        // A press that began on the image, dragged out to the browser and released would otherwise
        // leave the arm latched into the next frame.
        pickArmed = false;
        // ImGui::Image submits its item with id 0, so BeginDragDropTarget() cannot attach to it (the
        // SetItemKeyOwner note one floor up says why id 0 is special). BeginDragDropTargetCustom
        // takes the rect and an EXPLICIT id and consults no item state at all -- it needs
        // g.DragDropActive, this window to be the hovered dock-tree root, the mouse inside `bb`, and
        // a NON-ZERO id, which it IM_ASSERTs. The != 0 guard costs one comparison and turns a
        // would-be Debug-lane abort into "the target does not exist this frame".
        const ImRect imageRect(imageOrigin, ImVec2(imageOrigin.x + avail.x, imageOrigin.y + avail.y));
        const ImGuiID dropId = ImGui::GetID("##aero_asset_drop");
        if (dropId != 0 && ImGui::BeginDragDropTargetCustom(imageRect, dropId)) {
            acceptViewportAssetDrop(context, Vec2{imageOrigin.x, imageOrigin.y}, Vec2{avail.x, avail.y});
            ImGui::EndDragDropTarget();  // ONLY because BeginDragDropTargetCustom returned true
        }
    }

    if (!inPlay) {  // task 4.7.1 (D7): the editor camera is not driven while the game plays
        const CameraGestureInput gestureInput{
            .hovered = inputHovered,
            .leftDown = ImGui::IsMouseDown(ImGuiMouseButton_Left),
            .rightDown = ImGui::IsMouseDown(ImGuiMouseButton_Right),
            .middleDown = ImGui::IsMouseDown(ImGuiMouseButton_Middle),
            .leftPressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left),
            .rightPressed = ImGui::IsMouseClicked(ImGuiMouseButton_Right),
            .middlePressed = ImGui::IsMouseClicked(ImGuiMouseButton_Middle),
            // F22b: io.KeyCtrl IS ALREADY "Ctrl on Windows/Linux, Cmd on macOS" (imgui.h). Do NOT write
            // `|| io.KeySuper` -- that would ALSO fire on physical Ctrl on macOS and on the Windows/Super
            // key elsewhere.
            .alt = io.KeyAlt,
            .ctrlOrCmd = io.KeyCtrl};
        gesture = nextGesture(gesture, gestureInput);

        const bool flying = gesture.gesture == CameraGesture::Fly;
        // C6: the KEY reads are gated on !io.WantTextInput, exactly like F below -- ImGui::IsKeyDown polls
        // with ImGuiKeyOwner_Any and is blind to a focused InputText, so without this a rename in the
        // Hierarchy would both type `wasd` and fly the camera. The MOUSE half is deliberately NOT gated: a
        // drag must keep working while a field has focus.
        const bool keysLive = flying && !io.WantTextInput;
        const CameraInput cameraInput{
            .dragDelta =
                (gesture.gesture != CameraGesture::None) ? Vec2{io.MouseDelta.x, io.MouseDelta.y} : Vec2::zero(),
            // ours when the image is hovered, and STILL ours mid-fly even if the cursor wandered out of
            // the panel (the drag stays alive under mouse capture, so the speed control must follow it)
            .wheelNotches = (hovered || flying) ? io.MouseWheel : 0.0F,
            .viewportHeightPoints = avail.y,  // POINTS (D15) -- NEVER drawExtent().height
            .gesture = gesture.gesture,
            .moveForward = keysLive && ImGui::IsKeyDown(ImGuiKey_W),
            .moveBack = keysLive && ImGui::IsKeyDown(ImGuiKey_S),
            .moveLeft = keysLive && ImGui::IsKeyDown(ImGuiKey_A),
            .moveRight = keysLive && ImGui::IsKeyDown(ImGuiKey_D),
            .moveUp = keysLive && ImGui::IsKeyDown(ImGuiKey_E),    // WORLD +Y
            .moveDown = keysLive && ImGui::IsKeyDown(ImGuiKey_Q),  // WORLD -Y
            .fast = keysLive && io.KeyShift};
        editorCamera.update(cameraInput, context.deltaSeconds);
    }

    // drawExtent is step 7's local, in PIXELS -- the ONE place pixels are correct (D15).
    lastAspect =
        drawExtent.height != 0 ? static_cast<float>(drawExtent.width) / static_cast<float>(drawExtent.height) : 1.0F;

    // --- 8b''. the view snap (task E.1.3). AFTER nextGesture, so a gesture that STARTED this frame
    // takes the camera over immediately; AFTER editorCamera.update, so the animation writes LAST and
    // wins; and BEFORE everything downstream, so the gizmo, the pick, the overlay and renderScene all
    // see ONE camera. The same reasoning updateGizmo's own position comment makes, one step earlier.
    if (!inPlay) {
        if (gesture.gesture != CameraGesture::None) {
            viewSnap.cancel();
        }
        if (viewSnap.active()) {
            applyViewPose(editorCamera, viewSnap.advance(context.deltaSeconds));
        }
    }

    // --- 8b''''. the widget's layout and its click. ONE layout, computed here and drawn at step 9x,
    // so the picture and the hit test can never disagree (AC-16).
    if (inPlay) {
        axisLayout = ViewAxisLayout{};  // task 4.7.1: hidden means not computed (the toggle's own rule)
        axisHover = ViewAxisPick{};
    } else {
        updateViewAxisGizmo(Vec2{imageOrigin.x, imageOrigin.y}, Vec2{avail.x, avail.y}, inputHovered);
    }

    // --- 8b'. transform gizmos (task 2.3.3). BETWEEN the camera and picking, and that position is
    // load-bearing in BOTH directions (D4):
    //   AFTER the camera  -- Manipulate must see THIS frame's view/projection, or the handles land
    //                        one frame behind the pixels they belong to (2.3.2's INV-2 argument).
    //   BEFORE picking    -- ImGuizmo::IsOver()/IsUsing() describe the LAST Manipulate call
    //                        (gContext.mOperation is assigned at ImGuizmo.cpp:2719, near the END of
    //                        Manipulate), so consulting them before it answers about LAST frame.
    updateGizmo(context, Vec2{imageOrigin.x, imageOrigin.y}, Vec2{avail.x, avail.y}, hovered);

    // --- 8c. picking (task 2.3.2). Runs BEFORE F -- so a click-then-F in the same frame frames what
    // was just clicked -- and BEFORE the overlay, so the highlight shows the new selection with no
    // frame of lag (D11). Writing context.selection HERE is the HierarchyPanel::applyPending shape
    // (F32): the Image item is submitted and closed, no ImGui tree is open, and no eachChild walk is
    // in flight, which is what .claude/rules/editor.md's "not during a draw walk" actually protects.
    if (!inPlay) {
        updatePick(context, Vec2{imageOrigin.x, imageOrigin.y}, Vec2{avail.x, avail.y}, inputHovered);
    }

    // D7: F is gated on HOVER, not on focus. This is a REASONED DEVIATION from the chord rule in
    // .claude/rules/editor.md, not an oversight: that rule exists so a focused InputText cannot
    // swallow a menu accelerator like Ctrl+S. F is not a chord, and its correct routing is the
    // opposite -- it must act on the panel the mouse is OVER, not the one last CLICKED, or focusing
    // the camera would require clicking the viewport first, which no 3D application demands. ImGui
    // has NO "route to hovered" flag, so Shortcut() cannot express it. io.WantTextInput preserves the
    // rule's real intent (AC-15); repeat=false frames once per press, not every frame.
    // task F.2.1 (C10): F is a bare key, and a chord that contains it is never F. ImGui reports Cmd as Ctrl on macOS
    // and Control as Super there, so Ctrl+Cmd+F, the full-screen chord, sets both.
    if (inputHovered && !io.WantTextInput && !io.KeyCtrl && !io.KeySuper && ImGui::IsKeyPressed(ImGuiKey_F, false)) {
        viewSnap.cancel();  // task E.1.3: F and a running snap must never fight over yaw/pitch. The
                            // snap writes both every frame; focusOn writes pivot and distance and
                            // leaves yaw/pitch alone -- so without this the camera would frame the
                            // selection while still rotating toward a canonical view.
        focusSelection(context);
    }

    // --- 8e. the selection highlight (task 2.3.2). LAST of the new phases so it projects through the
    // POST-F camera: F moves the eye in this same frame and renderScene will submit that moved
    // camera, so building the overlay any earlier would put the box one frame behind the pixels
    // (INV-2). Drawing here also puts it UNDER the HUD drawn below (the stats card and the hint or fly chips, then
    // the view chip) and OVER the Image above.
    if (!inPlay) {
        drawSelectionOverlay(context, Vec2{imageOrigin.x, imageOrigin.y}, Vec2{avail.x, avail.y});
    }

    // Step 9 (task E.6.3, D9): THE HUD. requestStatsVisible's drain first -- applied only while the chip, the
    // popover's only door, is laid out and no modal is up, the gate the Stats checkbox has (I337), and DROPPED
    // otherwise, as a swallowed click is (I338) -- then the layout from the RECORDED image rect, latched for next
    // frame's press claims; drawHud draws the stats card and the hints (or the fly chip) and leaves the cursor at the
    // chip's laid-out min. The extent text, the fly line and `ortho` are gone: the card shows the extent, the fly chip
    // the speed, and the chip the projection -- with the widget's badge, E.1.3 D15's "two places" still.
    const bool noModal = ImGui::GetTopMostPopupModal() == nullptr;
    const bool statsControlReachable = latchedHudLayout.chip.shown;
    if (pendingStatsVisible.has_value() && statsControlReachable && noModal && !inPlay) {
        statsVisibleValue = *pendingStatsVisible;
    }
    pendingStatsVisible.reset();  // one tick: the reset runs whichever way the gate answered
    if (!inPlay) {                // task 4.7.1 (call 8): the HUD and the view chip are editor chrome, hidden in play
        drawHud(context, hudImageMin, hudImageMax, drawExtent);
    }
    // Step 9b: RECORD THE INTERACTIVE STRIP'S RECT, in the same screen-space POINTS io.MousePos uses,
    // so updatePick's ARM step can refuse a press the strip owns. `rowStart` is captured before the view chip,
    // the row's only control since task E.6.2 (the `View` button until task E.6.3); the row ENDS at the chip's
    // rect max, which drawViewOptions captured before it touched the popup.
    //
    // task E.2.4: the BUTTON's own rect, captured inside drawViewOptions before it touches the popup
    // -- NOT ImGui's last-item rect read here.
    //
    // MEASURED, AND NOT WHAT THIS TASK ASSUMED. Reading the last-item rect here would ALSO name the
    // button today: ImGui::End() restores `g.LastItemData = window_stack_data.ParentLastItemDataBackup`
    // (imgui.cpp:8848 in the pinned 1.92.8-docking tree), so EndPopup hands the parent window's own
    // last item back and the popup's contents never leak out. Sabotage seed S20 -- putting the
    // last-item read back -- is therefore GREEN, and no assertion in this tree can distinguish the two
    // spellings. The capture is kept anyway, and the reason is that it does not DEPEND on that
    // restore: an ImGui bump that stopped restoring, or a stray item submitted between the popup and
    // this line, would silently move the rect overlayOwnsPress() reads -- which decides whether a
    // click on the strip deselects the scene entity behind it. I138 pins that the two rects are equal
    // open and closed, as a REGRESSION GUARD for that day rather than as a witness for today.
    // (Spelled without the accessor's own name so the gate grep for it reads exactly ONE line, the
    // capture inside drawViewOptions.)
    //
    // ONLY THE INTERACTIVE ROW -- the view chip. The stats card and the hint chips are draw-list chrome whose
    // presses hudOwnsPoint claims (task E.6.3, D9); this rect is the chip's, and a dropped chip's is empty.
    const ImVec2 rowStart = ImGui::GetCursorScreenPos();
    // task E.6.2 (D18): the view chip alone (`View` until task E.6.3) -- T / R / S and Local / World are the shell
    // toolbar's now.
    if (!inPlay) {
        drawViewOptions();  // task 3.6.3
    }
    // task 4.7.1: in play the row is EMPTY (start == end), so overlayOwnsPress claims no point
    const Vec2 rowEnd = inPlay ? Vec2{rowStart.x, rowStart.y} : viewOptionsButtonMax;
    overlayRowTopLeft = Vec2{rowStart.x, rowStart.y};
    overlayRowBottomRight = Vec2{rowEnd.x, rowEnd.y};

    // Step 9x (task E.1.3): the widget draws LAST, over everything -- the image, the selection
    // overlay, the interactive row and ImGuizmo's own handles, which were submitted at step 8b'. It
    // reads the SAME axisLayout/axisHover step 8b'''' computed, so what is drawn is exactly what was
    // hit-tested.
    if (!inPlay) {
        drawViewAxisGizmo();
    }

    // Step 10: record the request, LAST, after everything succeeded.
    renderRequested = true;
}

ViewportOptions ViewportPanel::viewportOptions() const noexcept {
    return ViewportOptions{.projection = editorCamera.projectionMode(),
                           .fovDegrees = viewportFovDegrees(editorCamera.fovYRadians()),
                           .tonemap = tonemapParamsValue,
                           .grid = gridEnabledValue,
                           .gizmos = gizmosEnabledValue,
                           .viewAxis = viewAxisEnabledValue,
                           .stats = statsVisibleValue};
}

void ViewportPanel::applyViewportOptions(const ViewportOptions& options) noexcept {
    // Each field is written only when it differs from the live state, so an untouched field keeps its exact value: a
    // camera field of view of 45.3 degrees reads as 45 and is NOT rewritten as 45 when only the grid changes.
    const ViewportOptions live = viewportOptions();
    if (options.projection != live.projection) {
        editorCamera.setProjectionMode(options.projection);
    }
    if (options.fovDegrees != live.fovDegrees) {
        editorCamera.setFovYRadians(viewportFovRadians(options.fovDegrees));
    }
    if (options.tonemap != live.tonemap) {
        tonemapParamsValue = render::sanitizeTonemapParams(options.tonemap);
    }
    gridEnabledValue = options.grid;
    gizmosEnabledValue = options.gizmos;
    viewAxisEnabledValue = options.viewAxis;
    statsVisibleValue = options.stats;
}

void ViewportPanel::focusSelection(PanelContext& context) {
    // task 3.1.5, corrected by E.1.4: `meshBounds` reaches BOTH remaining consumers -- this one and
    // pickAt's PickRequest, which the click and both drop paths read -- or neither of them (INV-D6). The
    // pick box and the frame box are the same box, structurally rather than by review. THE HIGHLIGHT NO
    // LONGER RESOLVES A BOX AT ALL: it draws a GPU silhouette for everything with geometry and a point
    // marker for everything without, and which of the two an entity gets is decided once by
    // scene_render::buildSelectionMaskSet.
    const Aabb bounds = context.selection.empty()
                            ? sceneBounds(context.world, meshBounds)
                            : selectionBounds(context.world, context.selection.entities(), meshBounds);
    if (bounds.valid()) {
        editorCamera.focusOn(bounds, lastAspect);
    } else {
        editorCamera.reset();  // nothing framable anywhere -- the DELIBERATE recovery path for a user
                               // who has flown into the void (E14)
    }
}

void ViewportPanel::frameCreatedEntity(const World& world, Entity entity) {
    viewSnap.cancel();  // F's own first statement (:812): a running snap writes yaw/pitch every frame
    const Aabb bounds = entityBounds(world, entity, /*includeDescendants=*/true, meshBounds);
    editorCamera.frameCreated(bounds, lastAspect);
}

void ViewportPanel::updatePick(PanelContext& context, Vec2 imageOrigin, Vec2 avail, bool hovered) {
    const ImGuiIO& io = ImGui::GetIO();

    // ARM. Only a plain FRESH LMB press on the image that nextGesture did NOT claim and that the
    // GIZMO did not claim. `gizmoActive` is the panel's OWN flag, assigned on every updateGizmo
    // entry -- NOT a direct ImGuizmo::IsOver() call, which reads stale gContext state on any frame
    // where no Manipulate ran (F8/D10). This corrects the spelling 2.3.2's D20 seam comment
    // proposed; the intent is unchanged.
    //
    // ...AND NOT A PRESS THE OVERLAY STRIP OWNS. That last term is a RECT TEST rather than a question
    // to ImGui, and the difference is a shipped regression: the first attempt disarmed on
    // ImGui::IsAnyItemActive(), which CANNOT tell "a widget took this click" from "the user clicked
    // the window background". Verified in the pinned tree rather than reasoned about --
    // imgui.cpp:5522 "Click on empty space to focus window and start moving" reaches
    // StartMouseMovingWindow at :5534, which does SetActiveID(window->MoveId, window) at :5389, and
    // IsAnyItemActive() is `g.ActiveId != 0` at :6617. ImGui::Image submits with id 0, so a click on
    // the viewport image IS window empty space, ActiveId becomes the window's MoveId, and the guard
    // fired on exactly the frames a pick was being attempted -- disabling scene picking outright.
    const Vec2 pressPos{io.MousePos.x, io.MousePos.y};
    if (hovered && !gizmoActive && gesture.gesture == CameraGesture::None &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !overlayOwnsPress(pressPos, imageOrigin, avail)) {
        pickArmed = true;
        pickPressPos = pressPos;
    }
    if (!pickArmed) {
        return;
    }
    // A gizmo grab that began AFTER the arm DISARMS, exactly like a camera gesture does (E10/E11's
    // "nothing latches across frames" rule). So does a button that vanished without a release we
    // saw: the not-down check below runs on EVERY armed frame rather than only on the release edge,
    // because onDraw does not run at all for a hidden panel and the arm could otherwise survive a
    // hide/show.
    if (gizmoActive || gesture.gesture != CameraGesture::None) {
        pickArmed = false;
        return;
    }
    if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            pickArmed = false;
        }
        return;
    }
    pickArmed = false;

    // FIRE. Two gates, both on POINTS (D18). The RECT test rather than IsItemHovered(): the SDL3
    // backend captures the mouse while a button is held (F29), so a release far outside is an
    // ORDINARY sequence, and a containment test on io.MousePos is deterministic where ImGui's hover
    // heuristics are not (F28: the image's item id is 0 and it never becomes Active).
    const Vec2 pos{io.MousePos.x, io.MousePos.y};
    const bool insideRect = pos.x >= imageOrigin.x && pos.x < imageOrigin.x + avail.x && pos.y >= imageOrigin.y &&
                            pos.y < imageOrigin.y + avail.y;
    const Vec2 travel = pos - pickPressPos;
    // The negated `>` NaN-safe idiom (viewport_panel.cpp:104): a non-finite delta takes the reject
    // branch. PICK_CLICK_SLOP_POINTS is OURS, deliberately not io.MouseDragThreshold (F24/D10).
    const float slop = PICK_CLICK_SLOP_POINTS * lastUiScale;  // task E.6.1: dp, times the UI scale
    const bool withinSlop = lengthSquared(travel) <= slop * slop;
    if (!insideRect || !withinSlop) {
        return;
    }

    // task F.1.1: the click asks pickAt, the panel's one pick, so the click, both drop paths and I435 read ONE
    // PickRequest. pickAt's size is lastImageSizePoints, which onDraw latched from this frame's `avail`
    // before it called updatePick.
    // F30: io.KeyCtrl ALONE is ALREADY "Ctrl on Windows/Linux, Cmd on macOS". Writing
    // `io.KeyCtrl || io.KeySuper` would ALSO fire on physical Ctrl on macOS -- identical to :171.
    clickAt(context.world, context.selection, viewportNdc(pos, imageOrigin, avail), io.KeyCtrl, io.KeyShift);
}

PickTarget ViewportPanel::clickAt(const World& world, Selection& selection, Vec2 ndc, bool ctrlOrCmd, bool shift) {
    const PickResult hit = pickAt(world, ndc);  // the ONE pick: the click, both drops and I435 read one request
    const PickTarget target = pickClickTarget(world, selection, hit, ctrlOrCmd, shift);
    applyPickAction(selection, target.action, target.entity);  // the ONE Selection call (E.3.2's revision)
    // task F.1.2 (D5): after the apply, so a Ctrl-click that removed its target finds it absent and records nothing.
    if (target.entity.valid() && selection.contains(target.entity)) {
        pendingReveal = target.entity;
    }
    return target;
}

void ViewportPanel::updateGizmo(PanelContext& context, Vec2 imageOrigin, Vec2 avail, bool hovered) {
    const ImGuiIO& io = ImGui::GetIO();

    // 1. Pessimistic defaults (INV-4) -- before anything below can return.
    gizmoActive = false;

    // task 4.7.1 (D7): no handles in play. The no-target return's shape, so a drag in flight at Play ends as ONE undo.
    if (context.play.active()) {
        if (gizmoWasUsing) {
            context.commands.breakMergeChain();
        }
        gizmoWasUsing = false;
        gizmoWarnLatched = false;
        ImGuizmo::Enable(false);
        return;
    }

    // 2. Mode keys. The third gate removes every overlap with fly's W/A/S/D/Q/E (D7): fly's
    // `keysLive` is `flying && !io.WantTextInput` and fly requires RMB held => gesture == Fly, so
    // the two gates are mutually exclusive by construction -- for task E.6.2's Q exactly as for W and E.
    // X is unbound anywhere else in the tree.
    // task E.6.2 (D5): INERT MID-DRAG -- `!ImGuizmo::IsUsing()` asks "was a drag in flight as of the last
    // Manipulate", the deliberate pre-Manipulate reading item 4 already makes, never the F8 mistake -- and INERT
    // UNDER A COMMAND MODIFIER, a rule nextGizmoMode owns: IsKeyPressed ignores modifiers, so Ctrl+Q would
    // otherwise both request the guarded quit and switch to Select. io.KeyCtrl is Cmd on macOS after ImGui's swap
    // and KeySuper the other physical key, so EITHER held is a chord here (unlike the snap modifier below).
    const bool keysLive =
        hovered && !io.WantTextInput && gesture.gesture == CameraGesture::None && !ImGuizmo::IsUsing();
    if (toolStatePtr != nullptr) {
        toolStatePtr->mode = nextGizmoMode(
            toolStatePtr->mode,
            GizmoModeInput{.selectPressed = keysLive && ImGui::IsKeyPressed(ImGuiKey_Q, /*repeat=*/false),
                           .translatePressed = keysLive && ImGui::IsKeyPressed(ImGuiKey_W, /*repeat=*/false),
                           .rotatePressed = keysLive && ImGui::IsKeyPressed(ImGuiKey_E, /*repeat=*/false),
                           .scalePressed = keysLive && ImGui::IsKeyPressed(ImGuiKey_R, /*repeat=*/false),
                           .spaceTogglePressed = keysLive && ImGui::IsKeyPressed(ImGuiKey_X, /*repeat=*/false),
                           .commandModifierHeld = io.KeyCtrl || io.KeySuper});
    }

    // 3. Target resolution (D11: PRIMARY only).
    const Entity target = context.selection.primary();
    const std::optional<Mat4> model = gizmoModelMatrix(context.world, target);
    const std::optional<Transform> before = readTransform(context.world, target);
    if (!model.has_value() || !before.has_value()) {
        // A4/E6-corrected (approved at plan review): this return is the one path that zeroes
        // gizmoWasUsing while ImGuizmo's OWN mbUsing latch can still be set (the target vanished,
        // e.g. destroyed, mid-drag) -- so the same moment must clear ImGuizmo's latch too, exactly
        // like item 5's guard below.
        //
        // task E.6.2 -- INV-3 as it was meant: every site that clears a TRUE gizmoWasUsing breaks the chain,
        // because this return then delivers that drag's missing End edge. A frame with NO drag in flight
        // leaves alone a chain another panel opened: this return runs on EVERY Viewport frame while the
        // primary has no Transform (the seeded Environment), and the unconditional break it used to make
        // split an Inspector drag into one undo entry per frame (I290). READ before the latch is cleared.
        if (gizmoWasUsing) {
            context.commands.breakMergeChain();
        }
        gizmoWasUsing = false;
        gizmoWarnLatched = false;
        ImGuizmo::Enable(false);
        return;  // AC-14: no ImGuizmo call at all
    }
    // 3b. task E.6.2 (D4): SELECT DRAWS NO GIZMO -- and a null tool state gives the same answer, never a crash
    // and never a private copy. AFTER target resolution, so a missing target takes its own return first; the
    // no-target return's shape exactly: this drag's own End edge only (INV-3, I290/I291), both latches cleared,
    // and Enable(false), so a drag cut short by a switch to Select ends at its current value as ONE undoable
    // entry -- like a drag whose target vanished.
    const TransformToolState* const tools = toolStatePtr;
    const std::optional<GizmoOperation> operation =
        (tools != nullptr) ? gizmoOperationFor(tools->mode.tool) : std::nullopt;
    if (tools == nullptr || !operation.has_value()) {
        if (gizmoWasUsing) {
            context.commands.breakMergeChain();
        }
        gizmoWasUsing = false;
        gizmoWarnLatched = false;
        ImGuizmo::Enable(false);
        return;
    }

    // 4. The behind-camera skip (D9/F5).
    const Mat4 viewProj = editorCamera.projectionMatrix(lastAspect) * editorCamera.viewMatrix();
    if (gizmoOriginBehindCamera(viewProj, editorCamera.projectionMode(), *model, avail) && !ImGuizmo::IsUsing()) {
        // E19 -- every early return clears BOTH latches, not just the one above. Reaching this
        // return means IsUsing() is false, so if the previous frame was mid-drag the End edge
        // happens HERE. Reading IsUsing() here is deliberate and is NOT the F8 mistake: F8 forbids
        // consulting IsOver()/IsUsing() about THIS frame's cursor; here we want exactly "was a drag
        // in flight as of the last Manipulate", which mirrors ImGuizmo's own `&& !gContext.mbUsing`
        // (ImGuizmo.cpp:2697) so an in-flight drag is never cut off mid-gesture (A10).
        if (gizmoWasUsing) {  // task E.6.2: only this drag's own End edge (INV-3, the no-target return's note)
            context.commands.breakMergeChain();
        }
        gizmoWasUsing = false;
        gizmoWarnLatched = false;
        return;
    }

    // 5. Per-frame setup. SetDrawlist is FIRST and EVERY frame, because BeginFrame() reassigns
    // gContext.mDrawList to the "gizmo" window's list (ImGuizmo.cpp:1017). task E.1.5 adds the style
    // and the size here, between SetRect and the Enable arbitration, for the reasons on the call.
    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    // task E.1.3: driven from the camera's own mode, never a literal. MEASURED at the pinned port's
    // source, `grep -c mIsOrthographic ImGuizmo.cpp` == 5: the flag reaches exactly FIVE lines (:772
    // the member, :984 this setter, :1298 the ROTATION RING's view direction, :1336 the ring's start
    // angle, :2696 the behind-camera early return) -- the count said FOUR here and then listed five
    // until the code-review round, which is why the command is written out beside it now.
    // mScreenFactor (:1128) and ComputeCameraRay (:842-861) are projection-agnostic, so
    // handle SIZING and handle HIT-TESTING were already correct in ortho. What this flag buys is the
    // rotate ring's orientation and the behind-camera skip.
    ImGuizmo::SetOrthographic(editorCamera.projectionMode() == ProjectionMode::Orthographic);
    ImGuizmo::SetRect(imageOrigin.x, imageOrigin.y, avail.x, avail.y);  // POINTS (D18), never drawExtent
    // task E.1.5: the style and the size, EVERY frame, AFTER SetRect (which supplies mDisplayRatio,
    // ImGuizmo.cpp:979 -- the resolver's aspect handling mirrors GetSegmentLengthClipSpace's,
    // :880-884) and BEFORE Manipulate (whose ComputeContext reads the size, :1128). Applying it after
    // Manipulate is ONE FRAME LATE on every resize and INVISIBLE otherwise, which is why I125 pins the
    // ordering as source text. See applyGizmoStyle above for the four decisions it carries. `avail` is
    // the same rect SetRect was just given, in points.
    applyGizmoStyle(GIZMO_STYLE, resolveGizmoScreenSize(avail, lastUiScale), lastUiScale);

    // A4/E6-corrected (approved at plan review): a drag ImGuizmo never saw RELEASED (panel hidden,
    // window minimized or the target destroyed while LMB was down) leaves mbUsing latched -- and the
    // next Manipulate's move branch (ImGuizmo.cpp:2184) then writes the OLD entity's mModelSource
    // plus a fresh ray delta into OUR matrix for one frame. Enable(false) force-clears it
    // (ImGuizmo.cpp:1070-1077).
    // The `!IsMouseReleased` term is LOAD-BEARING: on the genuine release frame mbUsing is STILL true
    // here (Manipulate clears it at :2247), and the naive `!IsMouseDown()` form alone would drop that
    // frame's final delta -- a visible snap-back on EVERY release.
    if (gizmoWasUsing && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        ImGuizmo::Enable(false);
    }
    // task E.1.3 (code-review round): THE VIEW-AXIS WIDGET OWNS ITS OWN PRESSES, AND ImGuizmo HAS TO
    // BE TOLD. ImGuizmo's CanActivate() is `IsMouseClicked(0) && !IsAnyItemHovered() &&
    // !IsAnyItemActive()` (ImGuizmo.cpp:1670-1677) and GetMoveType gates only on mbMouseOver, i.e.
    // "the cursor is over this window" (:2108-2113). The interactive overlay row's one control is a real ImGui
    // item -- the view chip, chipButton's InvisibleButton, since task E.6.3 (E.2.4's SmallButton `View` before it)
    // -- so IsAnyItemHovered() is true over it; and since task E.6.3 hudOwnsPoint claims the chip below as well,
    // with the stats card and the hint chips, which submit no item. A chip the HUD layout drops submits nothing and
    // owns nothing. The widget deliberately submits NO item at all, which makes it invisible to IsAnyItemHovered().
    // So a click on a ball whose box the translate arrows happened to cross BOTH started the snap and latched a
    // drag against a plane captured in the PRE-snap view; the camera then rotated every frame and the release
    // translated the entity, through TransformCommand, as a real undoable scene edit.
    //
    // WHY Enable() RATHER THAN AN EARLY RETURN OR AN IsOver() TEST IN THE WIDGET'S OWN GUARD. This is
    // the arbitration this file already uses: the D20 term in the same call says exactly the same
    // thing about a camera gesture -- "someone else owns this press, do not activate". Enable(false)
    // skips only HandleTranslation/Scale/Rotation (ImGuizmo.cpp:2704) and leaves the Draw*Gizmo calls
    // running, so the handles stay on screen (greyed, as they already do mid-gesture) rather than
    // vanishing for every frame the cursor is parked in the corner, which is what an early return
    // here would do. An `!ImGuizmo::IsOver()` term in the widget's click guard was rejected twice
    // over: it would let the SCENE win over chrome that draws on top of it (step 9x draws the widget
    // over ImGuizmo's handles), and it would read gContext state BEFORE this frame's Manipulate,
    // which is the F8 mistake by name.
    //
    // `!IsUsing()` MIRRORS ImGuizmo.cpp:2697's OWN reasoning, the same way item 4 above does: a drag
    // that STARTED elsewhere and wandered over the widget must not be cut off, and Enable(false)
    // force-clears mbUsing (:1070-1077), which would drop it at its current value. `hovered` keeps
    // the claim to frames where the cursor is really on this image, and viewAxisOwnsPoint answers
    // with a DEGENERATE rect -- owning nothing -- whenever the widget is not visible.
    // task E.6.3 (D9): the HUD claims its presses here too -- the SAME latched rects overlayOwnsPress reads.
    const Vec2 cursorPoints{io.MousePos.x, io.MousePos.y};
    const bool widgetOwnsCursor =
        hovered && !ImGuizmo::IsUsing() &&
        (viewAxisOwnsPoint(cursorPoints, imageOrigin, avail) || hudOwnsPoint(latchedHudLayout, cursorPoints));
    // D20: an RMB-fly begun mid-drag ends the drag cleanly at its current value.
    // task E.2.4 (D11): while the popover is open, ImGuizmo must be told what ImGui already knows.
    // A focused non-modal popup inhibits item hovering on every OTHER window (IsWindowContentHoverable,
    // and ItemHoverable's own refusal), which is what keeps the scene pick and the camera gestures off
    // the dismissing click -- `hovered` at step 4 is false for the whole time the popup is open. But
    // ImGuizmo's CanActivate reads IsAnyItemHovered, which is `HoveredId != 0 ||
    // HoveredIdPreviousFrame != 0` and is ZERO under that inhibition, and its mbMouseOver reads
    // g.HoveredWindow, which ImGui clears only behind a MODAL. So on the frame a click OUTSIDE
    // dismisses the popup, a handle under the cursor would start a drag.
    // THE OPENING CLICK NEEDS NO TERM: the view chip (an InvisibleButton) is a real ImGui item, so
    // HoveredIdPreviousFrame is its id when the press lands and CanActivate is already false. It is the
    // DISMISSING click, over the image, that ImGui does not cover -- E.1.3's class of defect by name.
    // The latch is LAST frame's answer, which is the RIGHT one: the popup closes at EndFrame, after
    // this draw walk.
    ImGuizmo::Enable(gesture.gesture == CameraGesture::None && !widgetOwnsCursor && !viewOptionsOpenValue);

    // 6. Arguments.
    const GizmoSpace space = effectiveSpace(*operation, tools->mode.space);
    // F30/D8: io.KeyCtrl IS ALREADY "Ctrl on Windows/Linux, Cmd on macOS". Writing
    // `io.KeyCtrl || io.KeySuper` would ALSO fire on physical Ctrl on macOS -- identical to :181-182.
    // task E.6.2 (D7): the toggle, INVERTED while the modifier is held, at the operation's own stored step.
    const bool snapOn = snapActive(tools->snap.enabled, io.KeyCtrl);
    const std::optional<Vec3> snap = gizmoSnapStep(*operation, snapOn, tools->snap);
    Mat4 matrix = *model;  // Manipulate mutates in place; never pass model->
    const Mat4 view = editorCamera.viewMatrix();
    const Mat4 proj = editorCamera.projectionMatrix(lastAspect);
    const float* const snapPtr = snap ? &snap->x : nullptr;

    // 7. The call.
    // AC-16: Mat4 is COLUMN-MAJOR with the translation in columns[3], is_standard_layout
    // (mat4.hpp:42) and sizeof == 16*sizeof(float) (mat4.hpp:44) -- exactly ImGuizmo's matrix_t
    // union (ImGuizmo.cpp:319-332, m16[12..14] == position). data() passes straight through: no
    // transpose, no repack, no scratch buffer.
    // A7: snapPtr reads three contiguous floats from &Vec3::x, which rests on the SAME pair of
    // asserts for Vec3 -- vec3.hpp:34 (is_standard_layout_v) and :36 (sizeof == 3*sizeof(float)).
    // ImGuizmo's Translate path reads snap[0..2] (ImGuizmo.cpp:1259-1264); Rotate and Scale read
    // only snap[0] (:2482 DEGREES, :2372 replicated) -- gizmoSnapStep fills all three regardless.
    // task E.6.2 (D21): what THIS call receives, recorded from the same locals it is handed -- `snap` is the
    // optional snapPtr points into, so a null pointer records nullopt.
    ++manipulateCallCount;
    lastManipulateOperationValue = operation;
    lastManipulateSpaceValue = space;
    lastManipulateSnapValue = snap;
    const bool changed = ImGuizmo::Manipulate(view.data(), proj.data(), toImGuizmoOperation(*operation),
                                              toImGuizmoMode(space), matrix.data(), /*deltaMatrix=*/nullptr, snapPtr,
                                              /*localBounds=*/nullptr, /*boundsSnap=*/nullptr);  // D14

    // 8. Arbitration flag (D10), computed only on a frame that actually submitted.
    const bool isUsing = ImGuizmo::IsUsing();
    // A9: IsOver() already ORs IsUsing() in (ImGuizmo.cpp:1042-1047); the second term is
    // belt-and-braces against an upstream change. isUsing is separately needed below.
    gizmoActive = ImGuizmo::IsOver() || isUsing;

    // 9. Drag edges (D22) + the D12 WARN latch.
    const GizmoDragEdge edge = gizmoDragEdge(gizmoWasUsing, isUsing);
    gizmoWasUsing = isUsing;
    if (edge == GizmoDragEdge::Begin) {
        gizmoWarnLatched = false;
    }
    // Code-review round (Gap 1): a new drag never merges into an old one, and this has to run BEFORE
    // this frame's own write-back below. ImGuizmo's Scale/Rotate handlers (unlike Translate) run their
    // "just grabbed" and "apply this frame's delta" blocks back to back on the SAME frame -- the onset
    // block sets mbUsing true and the very next `if (mbUsing)` block runs immediately after, so a
    // stale mScaleLast/mRotationAngleOrigin comparison left over from an EARLIER, unrelated drag can
    // report `changed` on this very Begin frame (ImGuizmo.cpp HandleScale ~:2305-2384, HandleRotation
    // ~:2429-2495). Breaking here, first, is what makes that push start a fresh entry instead of
    // folding into whatever the previous drag left open.
    if (edge == GizmoDragEdge::Begin) {
        context.commands.breakMergeChain();
    }

    // 10. Write back. Code-review round (Gap 1): the RELEASE frame carries the drag's FINAL delta --
    // ImGuizmo clears its own mbUsing latch only after writing that delta into `matrix` and reporting
    // `modified` (translate: ImGuizmo.cpp ~:2244-2249; scale/rotate are the same shape), so `edge ==
    // End` and a genuine write-back land on the SAME frame. The chain must therefore stay open through
    // THIS push and close only after it, on every exit path below -- closing first (the previous
    // shape) records the release frame as a SECOND, un-merged entry, failing AC-16. The old
    // `if (!changed) { return; }` early return is now this `if (changed)` block for exactly that
    // reason: whatever happens inside it, the chain-close after it still runs.
    if (changed) {
        const GizmoWrite write =
            gizmoWriteFromWorld(gizmoParentMatrix(context.world, target), matrix, *before, *operation);
        switch (write.status) {
            case GizmoWriteStatus::Applied: {
                // Task 2.4.1 D5: push() APPLIES the command. The direct transform write this replaces
                // is GONE -- there is exactly one write path now and it lives inside
                // TransformCommand::redo (AC-18). 2.3.3 D13's "mutating the World here is permitted"
                // reasoning is unchanged: the Image item is submitted and closed, no ImGui tree is
                // open, and no eachChild walk is in flight. The offscreen scene pass gains nothing from
                // this change (INV-5).
                CommandContext cmd = toCommandContext(context);
                context.commands.push(cmd, std::make_unique<TransformCommand>(target, *before, write.transform));
                break;
            }
            case GizmoWriteStatus::NoChange:
                break;  // write nothing (AC-11)
            case GizmoWriteStatus::NotFinite:
            case GizmoWriteStatus::NotDecomposable:
                // D12: an unlatched WARN emits ~60 lines/second straight into the Console panel and
                // drowns it -- the same discipline SceneRenderer's camera WARNs use.
                if (!gizmoWarnLatched) {
                    gizmoWarnLatched = true;
                    AERO_LOG_WARN(
                        "editor: gizmo drag rejected -- the result is degenerate or non-finite "
                        "(shear from a non-uniformly scaled ancestor, or a singular parent)");
                }
                break;
        }
    }
    // Code-review round (Gap 1): nothing merges into a finished drag -- closed AFTER this frame's
    // write-back above, not before it, so the release frame's own push (if any) still merges into the
    // drag it completes. Keeping this as its own site (rather than folding it back into item 9's
    // pre-write check) is what fixes AC-16 without giving up INV-3's belt-and-braces defence: a future,
    // non-gizmo push arriving while this frame's chain is still nominally open must not fold into a
    // drag that has already finished.
    if (edge == GizmoDragEdge::End) {
        context.commands.breakMergeChain();
    }
}

// ---- task E.1.3: the view-axis gizmo ------------------------------------------------------------

void ViewportPanel::beginViewSnap(ViewAxis axis) noexcept {
    // THE ONE PATH. requestViewSnap and the real click both come here, so the seam and a click are
    // indistinguishable downstream (the pickAt / drop-drain precedent).
    const ViewPose target = viewAxisPose(axis, editorCamera.yaw());
    viewSnap.start(editorCamera.yaw(), editorCamera.pitch(), target);
    if (!viewSnap.active()) {
        // D7's instant path: already within the epsilon of the target, so apply it directly rather
        // than locking the camera out for 0.25 s to travel nowhere. Clicking the view you are already
        // in is the common case, and an animation there reads as a stutter (AC-5).
        applyViewPose(editorCamera, target);
    }
}

void ViewportPanel::updateViewAxisGizmo(Vec2 imageOrigin, Vec2 avail, bool inputHovered) {
    // task E.2.4 (D12): hidden means NOT COMPUTED. Assigning a DEFAULT-CONSTRUCTED layout rather than
    // only clearing `visible` is what stops a stale ball position surviving a toggle -- the pure
    // function's own totality contract says every field is defaulted when it is invisible, and this
    // matches it exactly. A snap already in flight is viewSnap's, not the layout's, and continues.
    if (!viewAxisEnabledValue) {
        axisLayout = ViewAxisLayout{};
        axisHover = ViewAxisPick{};
        return;
    }
    axisLayout = viewAxisLayout(editorCamera, imageOrigin, avail, lastUiScale);
    const ImGuiIO& io = ImGui::GetIO();
    axisHover = inputHovered ? viewAxisPickAt(axisLayout, Vec2{io.MousePos.x, io.MousePos.y}) : ViewAxisPick{};

    // The widget acts ONLY on a plain fresh LMB that nextGesture did not claim (D9). Every camera
    // modifier combination -- Alt+LMB, Ctrl/Cmd+Alt+LMB, MMB, RMB, Alt+RMB -- has ALREADY been
    // classified into `gesture` by this point, so there is no modifier list here to drift out of sync
    // with editor_camera.hpp's rule 3. `hovered` is deliberately NOT suppressed over the widget: it
    // also gates the wheel and F, so parking the cursor in the corner would silently disable zoom and
    // framing.
    if (!inputHovered || gesture.gesture != CameraGesture::None || !ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        return;
    }
    switch (axisHover.kind) {  // NO default: -- a fourth ViewAxisHit must be a -Wswitch error
        case ViewAxisHit::Axis:
            beginViewSnap(axisHover.axis);
            break;
        case ViewAxisHit::Center:
            editorCamera.setProjectionMode(editorCamera.projectionMode() == ProjectionMode::Orthographic
                                               ? ProjectionMode::Perspective
                                               : ProjectionMode::Orthographic);
            break;
        case ViewAxisHit::None:
            break;  // a press on the widget's empty space is chrome, and is swallowed by
                    // overlayOwnsPress at step 8d -- not here
    }
}

void ViewportPanel::drawViewAxisGizmo() {
    if (!axisLayout.visible) {
        return;  // D16: nothing draws, and no PushClipRect is left unbalanced
    }
    ImDrawList* const drawList = ImGui::GetWindowDrawList();
    // 1:1 with PopClipRect, like every ImGui pair -- an unbalanced pair is an IM_ASSERT ABORT in
    // Debug, not a visual glitch. `true` INTERSECTS with the window's own clip rect rather than
    // replacing it. Padded by one ball radius so a hovered ball's grown outline is not shaved.
    //
    // Derived from the LAYOUT'S OWN CENTRE, not from viewAxisRect: this step has no image rect to
    // hand it (drawViewAxisGizmo takes nothing: everything it needs is a member), and the centre here
    // IS the value viewAxisRect would derive its corners from -- viewAxisLayout and viewAxisRect both
    // go through viewAxisCenter. A code-review round removed a call that passed a SYNTHETIC image
    // rect of 2 * VIEW_AXIS_HALF_EXTENT_POINTS instead: that is below VIEW_AXIS_MIN_IMAGE_POINTS, so
    // the widget read as invisible and the call wrote {0,0}/{0,0} into two locals nothing then read.
    //
    // task E.6.1 (D10): every length below is dp times the scale the LAYOUT was laid out at -- the same scale
    // its hit test reads (D-6), so the picture and the click can never disagree.
    const float s = axisLayout.uiScale;
    const float pad = VIEW_AXIS_BALL_RADIUS_POINTS * s;
    const float half = VIEW_AXIS_HALF_EXTENT_POINTS * s;
    const float ringThickness = VIEW_AXIS_RING_THICKNESS * s;
    const ImU32 hoverOutline = toImU32(EDITOR_THEME.viewport.viewAxisHoverOutline);
    const float reach = half + pad;
    const Vec2 c = axisLayout.centerPoints;
    drawList->PushClipRect(ImVec2(c.x - reach, c.y - reach), ImVec2(c.x + reach, c.y + reach), true);
    // task E.6.3 (D9): the divider circle the balls sit in, viewAxisCircleRadius (43) -- clear of every in-plane ball
    // and of a hovered one (VIEW_AXIS_HOVER_GROWTH draws it at 10), its edge 18 in from the image's corner. FIRST, so
    // every ball paints over it; inside the clip (reach = half + one ball radius = 46 >= 43 + the rule). Its bounding
    // square, viewAxisCircleRect, is what the press claim and the HUD's keep test read.
    const float circleRadius = viewAxisCircleRadius(s);
    drawList->AddCircle(ImVec2(c.x, c.y), circleRadius, roleU32(ChromeRole::Divider), 0, ruleHeight());
    hudRecordValue.viewAxisCircleCenter = c;
    hudRecordValue.viewAxisCircleRadius = circleRadius;
    hudRecordValue.viewAxisCornerMin = Vec2{c.x - half, c.y - half};
    hudRecordValue.viewAxisCornerMax = Vec2{c.x + half, c.y + half};

    // FAR -> NEAR, so a near ball paints over a far one. THE THREE CHANNELS ARE INDEPENDENT (D3):
    // SIGN is fill-vs-ring, DEPTH is alpha, HOVER is growth plus a white outline plus a forced letter.
    // A reader must be able to tell "this axis points away from me" from "this is the negative axis".
    // task F.1.4: each positive axis's line is painted immediately before its own ball, far to near, so a far axis's
    // line passes behind every nearer ball (T8). The record is written at the draw calls, never copied from the
    // model: a loop that painted in another order would record that order.
    const ViewAxisPaintOrder paint = viewAxisPaintOrder(axisLayout, axisHover);
    for (std::size_t stepIndex = 0; stepIndex < paint.count; ++stepIndex) {
        const ViewAxisPaintStep step = paint.steps[stepIndex];
        const ViewAxisBall& ball = axisLayout.balls[step.ball];
        const std::array<std::uint8_t, 3> rgb = axisColorSrgbBytes(viewAxisPaletteKey(ball.axis));
        const auto colorAt = [&rgb](float a) { return IM_COL32(rgb[0], rgb[1], rgb[2], static_cast<int>(a * 255.0F)); };
        if (step.line) {
            const ViewAxisLine line = viewAxisLine(axisLayout, step.ball, axisHover);
            drawList->AddLine(ImVec2(line.startPoints.x, line.startPoints.y),
                              ImVec2(line.endPoints.x, line.endPoints.y), colorAt(line.alpha), line.thicknessPoints);
            hudRecordValue.viewAxisLines[hudRecordValue.viewAxisLineCount++] = line;
            hudRecordValue.viewAxisPainted.steps[hudRecordValue.viewAxisPainted.count++] = step;
            continue;
        }
        const bool hot = viewAxisBallHot(axisHover, ball.axis);
        // depth > 0 is the BACK hemisphere (larger == farther), and it dims rather than hides.
        const float alpha = viewAxisBallAlpha(ball);
        const float radius = viewAxisBallDrawRadius(axisLayout, hot);
        // F18: ImVec2 + ImVec2 does not compile here (IMGUI_DEFINE_MATH_OPERATORS is defined
        // nowhere) -- component-wise, always.
        const ImVec2 center(axisLayout.centerPoints.x + ball.offsetPoints.x,
                            axisLayout.centerPoints.y + ball.offsetPoints.y);
        if (ball.positive) {
            drawList->AddCircleFilled(center, radius, colorAt(alpha));
        } else {
            drawList->AddCircleFilled(center, radius,
                                      colorAt(alpha * EDITOR_THEME.viewport.viewAxisNegativeFillAlphaScale));
            drawList->AddCircle(center, radius, colorAt(alpha), 0, ringThickness);
        }
        if (hot) {
            drawList->AddCircle(center, radius + s, hoverOutline, 0, ringThickness);
        }
        // A POSITIVE ball is always lettered; a negative one only while hovered, so the ring reads as
        // "the other end of that axis" rather than as a sixth, differently-labelled direction.
        if (ball.positive || hot) {
            const std::array<char, 2> label{viewAxisLabel(ball.axis), '\0'};
            const ImVec2 textSize = ImGui::CalcTextSize(label.data());
            drawList->AddText(ImVec2(center.x - (textSize.x * 0.5F), center.y - (textSize.y * 0.5F)),
                              toImU32(EDITOR_THEME.viewport.viewAxisLabel), label.data());
        }
        hudRecordValue.viewAxisPainted.steps[hudRecordValue.viewAxisPainted.count++] = step;
    }

    // The centre badge: the projection toggle, and the SECOND place the mode is readable (D15).
    const ImVec2 badgeCenter(axisLayout.centerPoints.x, axisLayout.centerPoints.y);
    const bool centerHot = axisHover.kind == ViewAxisHit::Center;
    const float badgeRadius = VIEW_AXIS_CENTER_RADIUS_POINTS * s;
    drawList->AddCircleFilled(badgeCenter, badgeRadius, toImU32(EDITOR_THEME.viewport.viewAxisCenterFill));
    if (centerHot) {
        drawList->AddCircle(badgeCenter, badgeRadius + s, hoverOutline, 0, ringThickness);
    }
    const std::array<char, 2> badge{editorCamera.projectionMode() == ProjectionMode::Orthographic ? 'O' : 'P', '\0'};
    const ImVec2 badgeTextSize = ImGui::CalcTextSize(badge.data());
    drawList->AddText(ImVec2(badgeCenter.x - (badgeTextSize.x * 0.5F), badgeCenter.y - (badgeTextSize.y * 0.5F)),
                      toImU32(EDITOR_THEME.viewport.viewAxisLabel), badge.data());

    drawList->PopClipRect();  // 1:1 with the PushClipRect above -- INV-6

    // NO PushID/PopID: this widget submits no ImGui ITEM, only draw-list commands and one tooltip, so
    // there is no id to scope. SetTooltip needs no item either -- it opens a tooltip window directly.
    if (centerHot) {
        ImGui::SetTooltip("%s -- click to switch", editorCamera.projectionMode() == ProjectionMode::Orthographic
                                                       ? "Orthographic"
                                                       : "Perspective");
    }
}

// task E.6.3 (D9): the HUD. Every text is measured in the face it draws in; the layout places and drops; the draws
// read the layout and nothing else, and record what they drew.
void ViewportPanel::drawHud(const PanelContext& context, Vec2 imageMin, Vec2 imageMax, rhi::Extent2D extent) {
    const float s = lastUiScale;
    beginViewportHudRecordFrame(hudRecordValue);
    hudRecordValue.imageMin = imageMin;
    hudRecordValue.imageMax = imageMax;
    hudRecordValue.imageAvail = lastImageSizePoints;
    hudRecordValue.drawCounts = latchedDrawCounts;
    viewChipLabel(editorCamera.projectionMode(), editorCamera.fovYRadians(), chipLabelScratch);
    flySpeedText(editorCamera.flySpeed(), flyTextScratch);
    const FrameTimeReadout unpublished{};
    const std::size_t drawCalls = viewportDrawCalls(latchedDrawCounts);
    viewportStatsRows(frameReadoutPtr != nullptr ? *frameReadoutPtr : unpublished, drawCalls, latchedTriangles,
                      context.world.entityCount(), extent.width, extent.height, statsRowsScratch);
    float labelWidth = 0.0F;
    float valueWidth = 0.0F;
    for (const ViewportStatsRow& row : statsRowsScratch) {
        labelWidth = std::max(labelWidth, faceTextWidth(PanelFace::BodySmall, row.label));
        valueWidth = std::max(valueWidth, faceTextWidth(PanelFace::MonoSmall, row.value));
    }
    const float paddingX = EDITOR_THEME.panels.statsPaddingX * s;
    const auto toVec2 = [](ImVec2 v) { return Vec2{v.x, v.y}; };
    ViewportHudInputs in;
    in.chipSize = toVec2(chipSize(chipLabelScratch, AERO_ICON_CHEVRON_DOWN));
    in.statsContentSize =
        Vec2{(2.0F * paddingX) + labelWidth + (EDITOR_THEME.panels.statsValueGap * s) + valueWidth, 0.0F};
    in.hintSizes = {toVec2(chipSize(HINT_FLY, {})), toVec2(chipSize(HINT_FRAME, {}))};
    in.flyChipSize = toVec2(chipSize(flyTextScratch, {}));
    in.statsVisible = statsVisibleValue;
    in.flying = gesture.gesture == CameraGesture::Fly;
    in.viewAxisVisible = viewAxisEnabledValue;
    in.statsRows = statsRowsScratch.size();
    // task F.1.5: the inset is wanted for a live Camera primary of the snapshot step 8e wrote, with Gizmos on and the
    // chain not failed. drawHud runs in Edit only, so Play and Pause never reach it. The aspect is the main drawn
    // extent's, in the Play arm's spelling, so the rect, the frustum and the preview share one.
    const Entity primary = selectionPrimary;
    in.cameraPreview = gizmosEnabledValue && context.world.alive(primary) &&
                       context.world.get<Camera>(primary) != nullptr && !cameraPreview.failed();
    in.cameraPreviewAspect =
        extent.height != 0 ? static_cast<float>(extent.width) / static_cast<float>(extent.height) : 1.0F;
    latchedHudLayout = viewportHudLayout(imageMin, imageMax, in, s);
    const ViewportHudLayout& hud = latchedHudLayout;
    hudRecordValue.layout = hud;
    ImDrawList* const list = ImGui::GetWindowDrawList();

    // task F.1.5: the camera inset. prepare() is THE RESIZE-BEFORE-READ POINT: the chain is created and resized
    // here, then the handle is read, then ImGui records it -- so the id ImGui records is the id it binds at endFrame
    // (I122(d)). A failed prepare draws nothing and requests nothing. The rect is the layout's, in points; the pixels
    // are its size times the framebuffer scale, or the test override.
    if (hud.cameraPreview.shown) {
        const rhi::Extent2D previewPixels = cameraPreviewOverrides.extent.value_or(
            rhi::Extent2D{toPixels(hud.cameraPreview.max.x - hud.cameraPreview.min.x, lastFramebufferScale),
                          toPixels(hud.cameraPreview.max.y - hud.cameraPreview.min.y, lastFramebufferScale)});
        if (post && cameraPreview.prepare(shaderVfs, previewPixels, *post)) {
            void* const previewNative = cameraPreview.nativeColorTexture();
            if (previewNative != nullptr) {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                const auto previewTexId = static_cast<ImTextureID>(reinterpret_cast<std::uintptr_t>(previewNative));
                const rhi::Extent2D previewDrawn = cameraPreview.drawExtent();
                const rhi::Extent2D previewAllocated = cameraPreview.textureExtent();
                const ImVec2 previewUv(
                    static_cast<float>(previewDrawn.width) / static_cast<float>(previewAllocated.width),
                    static_cast<float>(previewDrawn.height) / static_cast<float>(previewAllocated.height));
                const ImVec2 previewMin(hud.cameraPreview.min.x, hud.cameraPreview.min.y);
                const ImVec2 previewMax(hud.cameraPreview.max.x, hud.cameraPreview.max.y);
                list->AddImage(previewTexId, previewMin, previewMax, ImVec2(0.0F, 0.0F), previewUv);
                roleOutline(list, previewMin, previewMax, ChromeRole::Divider, 0.0F, ruleHeight());
                hudRecordValue.cameraPreviewMin = hud.cameraPreview.min;
                hudRecordValue.cameraPreviewMax = hud.cameraPreview.max;
                hudRecordValue.cameraPreviewUvMax = Vec2{previewUv.x, previewUv.y};
                hudRecordValue.cameraPreviewDrawn = true;
                cameraPreviewRequestedValue = true;
            }
        }
    }

    // The stats card: opaque `canvas` (legibility over geometry, D9), a `divider` outline, labels textLabel in
    // BodySmall, values `text` in MonoSmall right-aligned at width - statsPaddingX.
    if (hud.stats.shown) {
        constexpr std::size_t GPU_ROW = 4;  // viewportStatsRows' order: Frame, Draw calls, Triangles, Entities, GPU
        const ImVec2 cardMin(hud.stats.min.x, hud.stats.min.y);
        const ImVec2 cardMax(hud.stats.max.x, hud.stats.max.y);
        const float rounding = EDITOR_THEME.metrics.childRounding * s;
        roleFill(list, cardMin, cardMax, ChromeRole::Canvas, rounding);
        roleOutline(list, cardMin, cardMax, ChromeRole::Divider, rounding, ruleHeight());
        const float pitch = EDITOR_THEME.panels.statsRowPitch * s;
        const float top = cardMin.y + (EDITOR_THEME.panels.statsPaddingY * s);
        for (std::size_t i = 0; i < statsRowsScratch.size(); ++i) {
            const ViewportStatsRow& row = statsRowsScratch[i];
            const float y = top + (static_cast<float>(i) * pitch);
            const float labelX = cardMin.x + paddingX;
            drawRoleText(list, PanelFace::BodySmall, ImVec2(labelX, y), ChromeRole::TextLabel, row.label);
            const float valueX = cardMax.x - paddingX - faceTextWidth(PanelFace::MonoSmall, row.value);
            drawRoleText(list, PanelFace::MonoSmall, ImVec2(valueX, y), ChromeRole::Text, row.value);
        }
        hudRecordValue.statsRows = statsRowsScratch;
        // The GPU row says why it is a dash; the rest of the card, that every number is one frame old.
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(cardMin, cardMax)) {
            const float mouseY = ImGui::GetIO().MousePos.y;
            const float gpuY = top + (static_cast<float>(GPU_ROW) * pitch);
            const bool onGpu = mouseY >= gpuY && mouseY < gpuY + pitch;
            ImGui::SetTooltip("%s", onGpu ? GPU_TIME_UNAVAILABLE_TOOLTIP.data() : STATS_STALENESS_TOOLTIP.data());
        }
    }
    // The hints (or the fly chip): non-interactive chips -- the view chip's resting look (chipButton: a `canvas` frame
    // with a divider outline), BodySmall textSecondary.
    const auto drawHint = [&](const HudRect& rect, std::string_view text) {
        const ImVec2 min(rect.min.x, rect.min.y);
        chipFrame(list, min, ImVec2(rect.max.x, rect.max.y), ChromeRole::Canvas);
        const float padX = EDITOR_THEME.panels.chipPaddingX * s;
        const float padY = EDITOR_THEME.panels.chipPaddingY * s;
        const ImVec2 at(min.x + padX, min.y + padY);
        drawRoleText(list, PanelFace::BodySmall, at, ChromeRole::TextSecondary, text);
        hudRecordValue.hintTexts.emplace_back(text);
    };
    if (hud.flyChip.shown) {
        drawHint(hud.flyChip, flyTextScratch);
    }
    if (hud.hints[0].shown) {
        drawHint(hud.hints[0], HINT_FLY);
    }
    if (hud.hints[1].shown) {
        drawHint(hud.hints[1], HINT_FRAME);
    }
    // The view chip is drawViewOptions', at the cursor this leaves: its laid-out min (I106(b)'s capture follows). ONLY
    // when it is shown: a dropped chip submits no item, and a bare SetCursorScreenPos past the window's content with no
    // item after it asserts at End() (imgui.cpp:8839-8840, :11533-11543) -- so a dropped chip's empty rect sits at the
    // cursor the Image left.
    if (hud.chip.shown) {
        ImGui::SetCursorScreenPos(ImVec2(hud.chip.min.x, hud.chip.min.y));
    }
}

void ViewportPanel::drawViewOptions() {
    // The strip's only control (task E.6.2), and it opens NO disabled scope: view options that grey out
    // because nothing is selected would be a defect (3.6.3). I106(b) pins both.
    ImGui::PushID("viewoptions");  // 1:1 with PopID below -- INV-6

    // task E.2.4 (D10): ONE button. Everything the row carried -- Grid, Gizmos, the tonemap combo and
    // the exposure slider -- now lives in the popup below, grouped the way the mock groups the
    // viewport's header dropdowns. The HEADER-ROW placement itself stays out of scope (task E.6.3): the pinned ImGui
    // has DockNodeBeginAmendTabBar (imgui_internal.h:3734-3735), the route that handoff would take.
    // task E.6.3 (D9): ONE chip naming the live projection, a chevron after it, in PanelFace::BodySmall -- never Mono,
    // which carries no icons and would draw U+FFFD. drawHud left the cursor at a shown chip's laid-out min; a chip the
    // layout DROPPED draws nothing and owns nothing: its rect collapses to the cursor, so the row rect is empty.
    const ImVec2 chipOrigin = ImGui::GetCursorScreenPos();
    ChipDraw chip{};
    chip.min = chipOrigin;
    chip.max = chipOrigin;
    if (latchedHudLayout.chip.shown) {
        chip = chipButton("##viewoptions_chip", chipLabelScratch, AERO_ICON_CHEVRON_DOWN);
        if (chip.pressed) {
            ImGui::OpenPopup("##viewoptions");
        }
        // A6: IsItemHovered + SetTooltip, NEVER SetItemTooltip (shell_ui.cpp's ioTooltip idiom); chip.hovered IS the
        // InvisibleButton's IsItemHovered, read inside chipButton before anything else was submitted.
        if (chip.hovered) {
            ImGui::SetTooltip("View options");
        }
        hudRecordValue.chipLabel = chipLabelScratch;
        hudRecordValue.chipFontName = chip.font != nullptr ? chip.font->GetDebugName() : "";
        hudRecordValue.chipFontSize = chip.fontSize;
    }
    const ImVec2 buttonMin = chip.min;
    const ImVec2 buttonMax = chip.max;
    // THE ROW ENDS HERE, and this capture is what step 9b reads. Taken BEFORE the popup so the
    // recorded rect is identical whether the popup is open or closed (I138) WITHOUT depending on
    // ImGui restoring the parent's last item at EndPopup -- which, measured, it does today
    // (imgui.cpp:8848). Step 9b's own comment carries the full reading.
    viewOptionsButtonMax = Vec2{buttonMax.x, buttonMax.y};

    if (pendingViewOptionsOpen == true) {  // the seam's OPEN arm; no tier here can click a button
        ImGui::OpenPopup("##viewoptions");
    }
    // task E.6.3 (D9): anchored under the chip by E.3.3's TESTED clamp (assetPickerAnchor, MP1-MP13), inside the
    // image: the popover can now be opened at the image's edge, and it flips above or shifts left as the picker's
    // does. Its size is the last SHOWN frame's. An opening's first frame is Appearing, hidden and auto-fit from zero
    // content, and is never latched, so a re-open places its first shown frame with the previous opening's size. Only
    // the very first open has none: its first shown frame places from a zero size, when the clamp only keeps the
    // anchor inside, and the frame after is clamped. Set unconditionally: BeginPopupEx consumes NextWindowData when the
    // popup is not open.
    const AssetPickerAnchor anchor =
        assetPickerAnchor(Vec2{buttonMin.x, buttonMin.y}, Vec2{buttonMax.x, buttonMax.y}, viewOptionsPopoverSize,
                          hudRecordValue.imageMin, hudRecordValue.imageMax);
    ImGui::SetNextWindowPos(ImVec2(anchor.pos.x, anchor.pos.y), ImGuiCond_Always,
                            ImVec2(anchor.pivot.x, anchor.pivot.y));

    bool open = false;
    // ASYMMETRIC pair (the BeginMenu family): EndPopup runs ONLY when BeginPopup returned true.
    // Getting that backwards is an IM_ASSERT abort in the Debug build, not a visual glitch.
    if (ImGui::BeginPopup("##viewoptions")) {
        open = true;
        // task E.6.3: the next frame's clamp, and the record -- NEVER on the appearing frame. ImGui hides a popup on
        // the frame it opens and resets its size and content to zero (imgui.cpp:7864, :8098-8107), so the size read
        // there is an auto-fit of no content; latched, it overwrote the previous opening's real size and the first
        // shown frame was placed under the chip unclamped (I342).
        if (!ImGui::IsWindowAppearing()) {
            const ImVec2 popoverPos = ImGui::GetWindowPos();
            const ImVec2 popoverSize = ImGui::GetWindowSize();
            viewOptionsPopoverSize = Vec2{popoverSize.x, popoverSize.y};
            hudRecordValue.viewOptionsMin = Vec2{popoverPos.x, popoverPos.y};
            hudRecordValue.viewOptionsMax = Vec2{popoverPos.x + popoverSize.x, popoverPos.y + popoverSize.y};
        }

        // ---- Display: the mock's `Shaded` and `Perspective 60` -------------------------------------
        {
            const ScopedFace heading(PanelFace::StrongSmall);  // task E.6.3 (D9): textMuted, Strong, small (D11)
            roleText(ChromeRole::TextMuted, "Display");
        }
        // The projection row exists because the view-axis widget's centre badge is today's ONLY
        // projection toggle, and this task lets that widget be hidden (D12). It routes through the
        // SAME member requestProjectionMode and the badge both use, so the seam, the badge and this
        // row are indistinguishable downstream (E.1.3's rule).
        const ProjectionMode mode = editorCamera.projectionMode();
        if (ImGui::RadioButton("Perspective", mode == ProjectionMode::Perspective)) {
            editorCamera.setProjectionMode(ProjectionMode::Perspective);
        }
        ImGui::SameLine();
        if (ImGui::RadioButton("Orthographic", mode == ProjectionMode::Orthographic)) {
            editorCamera.setProjectionMode(ProjectionMode::Orthographic);
        }

        render::TonemapParams edited = tonemapParamsValue;
        bool changed = false;

        ImGui::SetNextItemWidth(ImGui::GetFontSize() * VIEW_OPTIONS_COMBO_FONT_MULTIPLE);
        // ASYMMETRIC pair (like BeginMenu): EndCombo runs ONLY when BeginCombo returned true.
        if (ImGui::BeginCombo("Tonemap", tonemapOperatorLabelCStr(edited.curve))) {
            for (std::size_t i = 0; i < render::TONEMAP_OPERATOR_COUNT; ++i) {
                const auto candidate = static_cast<render::TonemapOperator>(i);
                const bool selected = candidate == edited.curve;
                if (ImGui::Selectable(tonemapOperatorLabelCStr(candidate), selected)) {
                    edited.curve = candidate;
                    changed = true;
                }
                if (selected) {
                    ImGui::SetItemDefaultFocus();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * VIEW_OPTIONS_SLIDER_FONT_MULTIPLE);
        // THE ORDER OF THE `||` IS DELIBERATE: SliderFloat(...) || changed, never the reverse. The
        // second form short-circuits and would SKIP SUBMITTING THE SLIDER ENTIRELY on any frame the
        // combo changed -- and an ImGui item that is not submitted is an item that vanishes for a frame.
        changed = ImGui::SliderFloat("Exposure", &edited.exposure, render::MIN_EXPOSURE, render::MAX_EXPOSURE, "%.3f",
                                     ImGuiSliderFlags_Logarithmic) ||
                  changed;
        if (changed) {
            // 3.4.2's rule: clamping is done in C++, never by trusting the widget's own range. A slider
            // with a v_min still lets a Ctrl+Click type anything at all, and no tier in this tree can
            // perform that click -- so this call is the only thing standing between a typed value and a
            // uniform.
            tonemapParamsValue = render::sanitizeTonemapParams(edited);
        }

        ImGui::Separator();

        // ---- Overlays: the mock's `Gizmos on` ------------------------------------------------------
        {
            const ScopedFace heading(PanelFace::StrongSmall);  // task E.6.3 (D9): textMuted, Strong, small (D11)
            roleText(ChromeRole::TextMuted, "Overlays");
        }
        bool gridChecked = gridEnabledValue;
        if (ImGui::Checkbox("Grid", &gridChecked)) {
            gridEnabledValue = gridChecked;  // ONE toggle covers the grid AND the world axes (E.1.2)
        }
        bool gizmosChecked = gizmosEnabledValue;
        if (ImGui::Checkbox("Gizmos", &gizmosChecked)) {
            gizmosEnabledValue = gizmosChecked;  // ONE toggle covers the ICONS and the GIZMOS (E.2.3)
        }
        bool axisChecked = viewAxisEnabledValue;
        if (ImGui::Checkbox("View axis", &axisChecked)) {
            viewAxisEnabledValue = axisChecked;  // E.1.3's handoff (D12)
        }
        bool statsChecked = statsVisibleValue;
        if (ImGui::Checkbox("Stats", &statsChecked)) {
            statsVisibleValue = statsChecked;  // task E.6.3 (D9): the stats card, session state, default ON
        }

        // The seam's CLOSE arm, and Escape BY HAND. NavUpdateCancelRequest returns before doing
        // anything unless ImGuiConfigFlags_NavEnableKeyboard is set and this editor never sets it
        // (imgui_layer.cpp) -- so Escape closes NO popup on its own here. 2.5.1's AC-27 precedent, and
        // NOT redundant with ImGui's own handling for that reason: a future ImGui upgrade is the only
        // thing that could make it so, and removing this on that assumption without re-reading the
        // vendored source would break Escape with no test able to catch it (no tier here can press a
        // key).
        if (pendingViewOptionsOpen == false || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    // Consumed whichever arm ran -- including neither -- so a stale request cannot fire on a later
    // frame.
    pendingViewOptionsOpen.reset();
    viewOptionsOpenValue = open;
    ImGui::PopID();
}

void ViewportPanel::drawSelectionOverlay(PanelContext& context, Vec2 imageOrigin, Vec2 avail) {
    // The SAME view-projection renderScene will submit this tick (INV-2/F7: lastAspect comes from
    // drawExtent, and renderScene derives the identical number from frame->extent() with no resize in
    // between) -- so the markers land on the pixels they belong to, never one frame behind them.
    const Mat4 view = editorCamera.viewMatrix();
    const Mat4 proj = editorCamera.projectionMatrix(lastAspect);
    const Mat4 viewProj = proj * view;
    // task E.1.4: built ONCE per tick and consumed TWICE -- here for the markers, and in renderScene
    // for the mask (D12). Building it twice would be cheap and would be TWO SOURCES OF TRUTH, which
    // is the defect D11 exists to remove, one layer up. `sceneRenderer` is a CHECKED optional at this
    // point: onDraw's step-4 guard dominates this call.
    selectionMaskSet = scene_render::buildSelectionMaskSet(
        context.world, context.selection.entities(), context.selection.primary(),
        {.view = view, .proj = proj, .eyePosition = editorCamera.position()}, selectionMaskScratch,
        sceneRenderer ? &sceneRenderer->bindings() : nullptr, MAX_HIGHLIGHTED_ENTITIES);

    // task E.1.4: the marker list comes from the SAME resolution the mask uses, so an entity can
    // never be both un-outlined and un-markered (D11/INV-6). The MeshBoundsLookup argument is
    // deliberately OMITTED -- this call no longer resolves a box. The projection mode is E.1.3's
    // NON-DEFAULTED one, and it is the SAME one updatePick and the gizmo take: a marker under an
    // orthographic camera must take the ortho clip gate, or it silently vanishes behind the eye plane.
    // task E.2.3: the panel narrows the span, and buildSelectionOverlay is NOT touched -- its
    // `entities` parameter is documented as "entities IS the marker list", and a caller handing it a
    // SHORTER list keeps that sentence true. An entity that now draws an icon no longer draws the
    // diamond: two amber marks at the same projected point, one of them a shape with no meaning, is
    // noise. An entity with NO geometry and NO icon -- a bare Transform-only empty, the default
    // scene's Environment -- keeps it exactly as today.
    //
    // THE `gizmosEnabledValue &&` TERM IS NOT A NICETY: with the toggle off no icon is drawn, and
    // without it a selected light would have NO viewport indication at all. I133 is its witness.
    markerScratch.clear();
    for (const Entity e : selectionMaskSet.withoutGeometry) {
        if (gizmosEnabledValue && viewportIconFor(context.world, e).has_value()) {
            continue;
        }
        markerScratch.push_back(e);
    }
    // task E.2.3: renderScene takes a World& and cannot see the Selection, so it is snapshotted here,
    // in the one place that holds a PanelContext.
    selectionSnapshot.assign(context.selection.entities().begin(), context.selection.entities().end());
    selectionPrimary = context.selection.primary();

    buildSelectionOverlay(context.world, markerScratch, context.selection.primary(), viewProj,
                          editorCamera.projectionMode(), avail, lastUiScale, overlayScratch);
    if (overlayScratch.empty()) {
        return;  // E1: no PushClipRect at all, so there is no pair left unbalanced
    }

    ImDrawList* const drawList = ImGui::GetWindowDrawList();
    // 1:1 with PopClipRect, like every ImGui pair (.claude/rules/editor.md) -- an unbalanced pair is
    // an IM_ASSERT abort in Debug, not a visual glitch. `true` INTERSECTS with the window's own clip
    // rect rather than replacing it, which is what stops a box on an off-screen entity from drawing
    // OVER the Hierarchy panel (E8). The draw-list form, not ImGui::PushClipRect: this task draws
    // only and hit-tests nothing, so render-level scissoring is the correct and cheaper one (F22).
    drawList->PushClipRect(ImVec2(imageOrigin.x, imageOrigin.y),
                           ImVec2(imageOrigin.x + avail.x, imageOrigin.y + avail.y), true);
    for (const OverlaySegment& segment : overlayScratch) {
        const bool isPrimary = segment.role == OverlayRole::Primary;
        // F27: ImVec2 + ImVec2 does not compile in this codebase (IMGUI_DEFINE_MATH_OPERATORS is
        // defined nowhere) -- component-wise, always.
        drawList->AddLine(ImVec2(imageOrigin.x + segment.a.x, imageOrigin.y + segment.a.y),
                          ImVec2(imageOrigin.x + segment.b.x, imageOrigin.y + segment.b.y),
                          selectionImU32(isPrimary ? render::SELECTION_OUTLINE_PRIMARY_DEFAULT
                                                   : render::SELECTION_OUTLINE_SECONDARY_DEFAULT),
                          (isPrimary ? SELECTION_PRIMARY_THICKNESS : SELECTION_THICKNESS) * lastUiScale);
    }
    drawList->PopClipRect();
}

void ViewportPanel::renderScene(World& world) {
    // E2/S6: consumed UNCONDITIONALLY, before the status check -- dropping this makes a panel hidden
    // between two ticks render one stale frame.
    const bool requested = std::exchange(renderRequested, false);
    // task F.1.5: drained here too, above the guard chain, so a return from it drops a stale inset request.
    const bool previewRequested = std::exchange(cameraPreviewRequestedValue, false);
    if (!previewRequested) {
        cameraPreviewWarnedFault = CameraFault::None;  // an inset that was not drawn ends the refusal episode
    }
    // The `!target`/`!sceneRenderer` half is defensive, same reasoning as onDraw's step 4 — it is
    // what lets both accesses below be CHECKED optional accesses.
    if (!requested || status != Status::Ready || !target || !sceneRenderer || !post || !debugDrawer ||
        !selectionOutline) {
        return;
    }
    // task F.1.5: the inset renders FIRST. Every per-frame publication belongs to the frame's last SceneRenderer render
    // -- lastFrame*, the mask's published frustum -- and the three lifetime counters below are read before the main
    // view's passes, so rendering the inset before both leaves every one of them the main view's alone (I463).
    if (previewRequested && !cameraPreviewOverrides.skipRender) {
        renderCameraPreview(world);
    }
    // task E.6.3 (D9): the three LIFETIME counters before this frame's passes, so the frame's draws are deltas.
    const std::size_t skyBefore = sceneRenderer->skyPass().drawCount();
    const std::size_t resolveBefore = post->resolveCount();
    const std::size_t compositeBefore = selectionOutline->compositeCount();
    // INV-3: no ImGui call, no World mutation -- and, from task 2.3.1, no CAMERA mutation either. The
    // camera is WRITTEN in onDraw and, before the draw walk, by frameCreatedEntity -- never here; it is
    // READ here. Moving the update here would work today and break the moment 2.3.3 needs the
    // view-projection during the draw walk.
    AERO_PROFILE_ZONE;
    // task 3.6.3: the scene now draws into the HDR target `post` owns, and a fullscreen resolve turns
    // that into the 8-bit texture ImGui samples. Command buffer A (the scene) is SUBMITTED before B
    // (the resolve) is acquired, so the queue-ordering guarantee applies with no interleaving at all.
    std::optional<render::Frame> sceneFrame = post->beginScene(toRhiColor(EDITOR_THEME.clear.viewport));
    if (!sceneFrame) {
        selectionMaskSet = {};      // D12: cleared on EVERY exit past the guard chain, never left stale
        selectionSnapshot.clear();  // task E.2.3: the same discipline, one exit at a time
        selectionPrimary = {};
        return;
    }
    // Still the DRAWN sub-rect, and still the correct aspect source with quantum = 64 -- unchanged
    // semantics, one level down (2.2.3's own S3 rule, now reading the HDR target's frame).
    const rhi::Extent2D extent = sceneFrame->extent();
    const float aspect =
        extent.height != 0 ? static_cast<float>(extent.width) / static_cast<float>(extent.height) : 1.0F;
    const render::CameraView cameraView{.view = editorCamera.viewMatrix(),
                                        .proj = editorCamera.projectionMatrix(aspect),
                                        .eyePosition = editorCamera.position()};
    // buildRenderView + latched WARNs (suppressed for the camera pair, D3) + ForwardRenderer::draw.
    // This is the ONE place in the tree that names render::CameraView, and it is src-private (D2).
    //
    // task 4.7.1 (D7): in play the scene's own lowest-index Camera draws (the renderer's own walk decides which, given
    // no override), and only when the scene has none does the editor camera stand in. Edit passes the override always.
    bool sceneCamera = false;
    if (drewInPlayValue) {
        world.each<Camera>([&](Entity, Camera&) { sceneCamera = true; });
    }
    lastRenderCameraValue = sceneCamera ? ViewportRenderCamera::Scene : ViewportRenderCamera::Editor;
    sceneRenderer->render(world, *sceneFrame, sceneCamera ? nullptr : &cameraView);
    // task E.1.1: THE SLOT. AFTER the forward pass, so a Tested line is depth-tested against this
    // frame's geometry; BEFORE endScene, so it records into the still-open HDR pass and goes through
    // the resolve -- and therefore the tonemap -- with everything else. The flush submits its OWN
    // upload command buffer here, which is strictly before endScene submits A, which is what orders
    // the copy ahead of the draws that read it. Empty most frames until E.1.2 and E.2.3 fill it, and
    // an empty flush acquires nothing, uploads nothing and draws nothing.

    // task E.1.2: THE GRID -- the first content in the batch E.1.1 left empty. HERE rather than in
    // onDraw for three reasons: this is BELOW renderScene's own guard chain, so a push can never
    // survive a frame that does not flush and draw two grids next frame; the camera here is the one
    // being RENDERED, not last frame's lastAspect; and it is one place. Pushed FIRST in the frame,
    // into the Tested bucket, which is the right end of both orders -- E.1.1 records Tested before
    // Overlay, so E.2.3's gizmos win over the grid with no coordination between the two tasks.
    //
    // farPlane() is read, not trusted: EditorCamera::clampState() guarantees far > near > 0 but
    // NOT finiteness (its own comment says so -- a directly-poisoned NaN survives until the next
    // update() sweeps it). emitDebugGrid's totality gate is what makes that safe: a non-finite
    // camera emits nothing, rejects nothing, and leaves the batch untouched.
    if (gridEnabledValue && !drewInPlayValue) {  // task 4.7.1: the grid is an editor visual
        (void)render::emitDebugGrid(debugDrawer->batch(), {.eye = editorCamera.position(),
                                                           .focus = editorCamera.pivot(),
                                                           .farPlane = editorCamera.farPlane(),
                                                           .style = viewportGridStyle()});
    }
    // task E.2.3: the icons and the selected lights' gizmos, into the OVERLAY buckets -- so an icon is
    // over its own gizmo with no coordination (flush records Overlay billboards LAST of four), and a
    // gizmo is over the grid for the same reason E.1.2's comment above already anticipated.
    // activeDirectionalLight is resolved HERE, once, and its answer arrives in the params as a plain
    // Entity: viewport_gizmos.hpp may not name a scene_render type, and this TU already does.
    // task E.6.1: dp, times the UI scale, times the framebuffer scale -- recorded once handed on (I288).
    const float iconSizePixels = VIEWPORT_ICON_SIZE_POINTS * lastUiScale * lastFramebufferScale;
    if (gizmosEnabledValue && !drewInPlayValue) {  // task 4.7.1: so are the light icons and gizmos
        (void)emitViewportGizmos(world,
                                 {.selected = selectionSnapshot,
                                  .primary = selectionPrimary,
                                  .activeDirectional = scene_render::activeDirectionalLight(world),
                                  .iconSizePixels = iconSizePixels},
                                 aspect, gizmoScratch, debugDrawer->batch());
        lastIconSizePixelsValue = iconSizePixels;
    }
    // task E.5.2: the grid's coplanar nudge, from the camera being RENDERED (the association flush itself
    // uses, proj * view), for the drawn extent in framebuffer pixels, EVERY frame -- the grid's toggle does
    // not gate it, because with the grid off the Tested bucket is empty and the value is inert. The editor's
    // ONLY Tested producer is the grid (debug_grid.cpp:63), so the ground plane's nudge is the right one for
    // everything in that bucket; debug_draw.hpp says what a future Tested producer off the ground inherits.
    const Mat4 renderedViewProj = cameraView.proj * cameraView.view;
    const float ground = render::DEBUG_GRID_PLANE_HEIGHT;
    const float groundNudge = render::debugGridDepthNudge(renderedViewProj, ground, extent.width, extent.height);
    debugDrawer->setTestedLineDepthNudge(groundNudge);
    debugDrawer->flush(*sceneFrame, cameraView);
    post->endScene(std::move(*sceneFrame));  // submits command buffer A -- AFTER the upload's submit

    // task E.1.4: the mask, on its OWN command buffer, STRICTLY BETWEEN A and B. It reads the depth A
    // just wrote, which is why PostProcessConfig::sceneDepthStore is true in ensureInitialized -- a
    // DontCare'd depth attachment is GARBAGE on a tiler, not stale. Earlier than this and it attaches
    // a depth texture whose pass is still open; later and it writes a mask nothing reads.
    const render::SelectionMaskView maskView = sceneRenderer->renderer().renderSelectionMask(
        post->sceneDepthTexture(), post->sceneTextureExtent(), post->sceneDrawExtent(), selectionMaskSet.secondary,
        selectionMaskSet.primary);

    std::optional<render::Frame> outFrame = target->beginFrame(toRhiColor(EDITOR_THEME.clear.viewport));
    if (!outFrame) {
        selectionMaskSet = {};  // D12: this early-return path too -- three exits, three clears
        selectionSnapshot.clear();
        selectionPrimary = {};
        return;
    }
    post->resolve(*outFrame, tonemapParamsValue);
    // AFTER the resolve, into the SAME open pass: the outline is editor chrome and must not go
    // through the tone curve (D7). An invalid maskView -- which is what an empty selection returns --
    // records nothing at all and does not move compositeCount().
    const render::SelectionOutlineParams outlineParams = selectionOutlineParams();
    lastOutlineRadiusPixelsValue = outlineParams.radiusPixels;  // task E.6.1: recorded as handed on (I288)
    selectionOutline->composite(*outFrame, maskView, outlineParams);
    target->endFrame(std::move(*outFrame));  // submits B, strictly after A and the mask
    // task E.6.3 (D9): the frame's per-pass draws and the main pass's triangles, LATCHED for the stats card the NEXT
    // draw walk shows -- one frame old, as its tooltip says. An early return above leaves last frame's latch.
    const render::ForwardRenderer& forward = sceneRenderer->renderer();
    latchedDrawCounts = ViewportDrawCounts{.forward = forward.lastFrameDrawn(),
                                           .shadow = forward.lastFrameShadowDrawn(),
                                           .selectionMask = forward.lastFrameSelectionMaskDrawn(),
                                           .debug = debugDrawer->lastFrameDrawCalls(),
                                           .sky = sceneRenderer->skyPass().drawCount() - skyBefore,
                                           .resolve = post->resolveCount() - resolveBefore,
                                           .composite = selectionOutline->compositeCount() - compositeBefore};
    latchedTriangles = forward.lastFrameTriangles();
    selectionMaskSet = {};      // D12: never drawn twice, never drawn stale
    selectionSnapshot.clear();  // task E.2.3: markerScratch needs no clear here -- it is
    selectionPrimary = {};      // filled and consumed inside drawSelectionOverlay alone
}

void ViewportPanel::renderCameraPreview(World& world) {
    const Entity primary = selectionPrimary;
    const Camera* const camera = world.alive(primary) ? world.get<Camera>(primary) : nullptr;
    std::optional<scene_render::ResolvedCameraView> resolved;
    if (camera != nullptr && post) {
        resolved = scene_render::resolveCameraView(world, primary, *camera, post->sceneDrawExtent());
    }
    // One WARN per refusal episode: drawing the camera again, or the inset going away, ends it (A missing Camera
    // logs nothing: the inset is not laid out on the next frame).
    if (resolved) {
        if (resolved->fault == CameraFault::None) {
            cameraPreviewWarnedFault = CameraFault::None;
        } else if (resolved->fault != cameraPreviewWarnedFault) {
            AERO_LOG_WARN("editor: the camera preview cannot draw \"{}\" ({}); it shows the empty frame",
                          world.name(primary), cameraFaultLabel(resolved->fault));
            cameraPreviewWarnedFault = resolved->fault;
        }
    }
    // A missing Camera and a refused one both render the empty frame, so the texture ImGui recorded is always defined.
    const render::CameraView* const view =
        resolved && resolved->fault == CameraFault::None ? &resolved->camera : nullptr;
    if (sceneRenderer) {
        cameraPreview.render(world, *sceneRenderer, view, tonemapParamsValue);
    }
}

// task E.1.4: the two colours are the ENGINE defaults, so the outline and the point marker cannot
// drift apart (D18). The radius is derived from the UI scale (task E.6.1) and the framebuffer scale, both
// captured in onDraw -- renderScene must not call ImGui (2.2.3 INV-3). The 1L/8L literals mirror
// SELECTION_OUTLINE_MIN_RADIUS / _MAX_RADIUS; the sanitize call is what makes the pair authoritative
// even if they ever drift, which is why it is not redundant.
render::SelectionOutlineParams ViewportPanel::selectionOutlineParams() const noexcept {
    const float points = SELECTION_OUTLINE_RADIUS_POINTS * lastUiScale;  // task E.6.1: dp, times the UI scale
    const long pixels = std::lround(points * lastFramebufferScale);
    const auto radius = static_cast<std::uint32_t>(std::clamp(pixels, 1L, 8L));
    return render::sanitizeSelectionOutlineParams({.radiusPixels = radius});
}

float ViewportPanel::lastIconSizePixels() const noexcept { return lastIconSizePixelsValue; }

std::uint32_t ViewportPanel::lastOutlineRadiusPixels() const noexcept { return lastOutlineRadiusPixelsValue; }

const render::SelectionOutline* ViewportPanel::selectionOutlinePass() const noexcept {
    return selectionOutline ? &*selectionOutline : nullptr;
}

}  // namespace engine::editor
