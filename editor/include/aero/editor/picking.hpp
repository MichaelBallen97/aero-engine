#pragma once
// Aero Engine — engine::editor picking (task 2.3.2): the screen -> world ray, the ray-vs-local-box
// test, the world pick walk, and the pure click decision.
//
// PUBLIC, ImGui-free, entt-free AND render-free BY RULE, held by FILE PLACEMENT like every header
// under editor/include (2.1.3 D9) -- see editor_camera.hpp's header comment for the full reasoning
// (R12: aero_editor_shell_test links doctest, which puts vcpkg's shared include root on the compile
// line, so a leaked `#include <imgui.h>` here would still compile; do not claim enforcement that does
// not exist). It is render-free specifically because aero::scene_render is PRIVATE on
// aero_editor_core: naming a render:: type here would break the tier-0 shell test's compile outright.
//
// THE SCREEN MAPPING BELOW HAS EXACTLY ONE IMPLEMENTATION IN THE TREE. selection_overlay.hpp includes
// THIS header to use it -- the dependency runs ONE WAY ONLY, overlay -> picking, so there is no cycle,
// and the pick and the highlight can never disagree about where a world point lands on screen. If
// they ever did, you would click one place and see a box somewhere else.
//
// Why the EDITOR and not engine/core/math (D19): the same reasoning scene_bounds records for Aabb --
// the only consumers are editor code, and Ray should be promoted WITH Aabb, in one change, when the
// first real ENGINE consumer appears (Jolt raycasts in Phase 3 is the obvious one).

#include <aero/core/math.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/pick_geometry.hpp>  // task F.1.1: PickGeometryLookup
#include <aero/editor/scene_bounds.hpp>
#include <aero/editor/selection.hpp>
#include <aero/editor/viewport_icons.hpp>  // task E.2.3: viewportIconFor + VIEWPORT_ICON_HALF_POINTS
#include <aero/scene/entity.hpp>

#include <cstdint>

namespace engine {
class World;  // forward-declared: pickEntity takes it by reference and picking.cpp includes
              // <aero/scene/world.hpp> itself -- the scene_bounds.hpp / panel_context.hpp precedent.
}  // namespace engine

namespace engine::editor {

// A world-space ray. `direction` is UNIT LENGTH by contract; a ZERO direction means "unbuildable"
// (a non-finite input reached viewportRay) and every consumer treats it as a guaranteed miss.
struct Ray {
    Vec3 origin{};
    Vec3 direction{};
};

// ---- tuning constants (D5/D10/D18) -- LOGICAL POINTS, judged by the human pass -------------------
// Each is dp at uiScale 1; the caller's `uiScale` multiplies it (task E.6.1).
// "The mouse did not move." OURS, deliberately independent of io.MouseDragThreshold (6.0f, F24):
// that is a DRAG threshold for widgets that drag, nothing in the Viewport reads it, and keeping this
// independent is what lets the gate take a plain float instead of an ImGui global.
inline constexpr float PICK_CLICK_SLOP_POINTS = 4.0F;
// A non-mesh entity's clickable disc: a light has no geometry and would otherwise be unclickable
// forever (D5). Small and precise, in the same units as the mouse (D18).
inline constexpr float POINT_PICK_RADIUS_POINTS = 8.0F;

// task E.2.3. An icon is a BIGGER target than the invisible marker it replaces, and that inequality
// is what makes the icon arm strictly dominate the point arm for an icon-carrying entity: any click
// inside the point radius is also inside the icon radius, so an icon entity can never lose the icon
// arm and then displace a DIFFERENT entity's point candidacy through the shared bestScreenDistance.
// If this assertion is ever inverted, that reasoning silently stops holding.
static_assert(VIEWPORT_ICON_HALF_POINTS > POINT_PICK_RADIUS_POINTS);

// "In front of the eye" (D14). This engine is RH / -Z forward with clip Z in [0,1] (ADR-005), so the
// near plane is z_clip = 0 and the in-front test is w > 0 -- NOT z > -w. Do not flip Y for Vulkan.
inline constexpr float CLIP_W_EPSILON = 1.0e-4F;

// "In front of the eye" in ORTHOGRAPHIC (task E.1.3). An ortho proj's bottom row is (0,0,0,1) and the
// view matrix is affine, so clip.w does not depend on the world point at all and the w test above is
// VACUOUS. Under ADR-005's [0,1] clip volume the near plane IS z_clip == 0, so this is the correct
// gate: glm::orthoRH_ZO gives clip.z = -(z_view + zNear) / (zFar - zNear).
//
// THE TWO GATES ARE NOT EQUIVALENT, AND THE DIFFERENCE IS ACCEPTED. Perspective's `w > 0` means
// "in front of the EYE" and admits a point closer than nearPlane; ortho's `z > 0` means "beyond the
// NEAR PLANE" and rejects it. So an entity 0.05 units in front of the eye draws its selection box in
// perspective and does not in ortho. Making the perspective gate z-based too is strictly more correct
// and is 2.3.2's contract to change, not this task's -- it is recorded as an unowned handoff, and
// PK14 asserts BOTH arms so the asymmetry is recorded rather than discovered.
//
// THE MAGNITUDE IS A NORMALISED-DEPTH EPSILON, NOT A WORLD ONE, and is not derived from anything.
// Its world scale follows the depth range: 1e-6 * (farPlane - nearPlane), so about 1 mm at the
// shipped defaults and about 10 cm at farPlane = 100000. That is acceptable because this is a
// STRICTNESS KNOB on a "behind the eye" refusal rather than a correctness threshold -- PK14 asserts
// the two ARMS and never the value, so a later retune reddens nothing.
inline constexpr float CLIP_Z_EPSILON = 1.0e-6F;

// ---- the viewport's screen <-> world mapping ----------------------------------------------------

// Mouse position -> NDC, y UP. All three arguments in POINTS (D18). Returns {0,0} -- the CENTRE, and
// therefore the centre ray, which is total and harmless -- for a non-positive or NON-FINITE size, or
// for a non-finite mouse/origin.
[[nodiscard]] Vec2 viewportNdc(Vec2 mousePoints, Vec2 imageOriginPoints, Vec2 imageSizePoints) noexcept;

// NDC (y up) -> viewport-local POINTS (y down), {0,0} at the image's top-left. The exact inverse of
// viewportNdc's mapping with imageOrigin = {0,0}; picking_test.cpp case 3 asserts the round trip.
// Deliberately unguarded: every caller either supplies a checked rect or gates the RESULT on
// finiteness, and a guard here would hide a bad input instead of rejecting it.
[[nodiscard]] Vec2 ndcToViewportPoints(Vec2 ndc, Vec2 viewportSizePoints) noexcept;

// World point -> viewport-local POINTS. False when the point is at or behind the eye
// (perspective: w <= CLIP_W_EPSILON; orthographic: z <= CLIP_Z_EPSILON) or when any result is
// non-finite (E4) -- ImDrawList would happily consume a NaN and corrupt the whole frame's vertex
// buffer.
//
// `mode` is NON-DEFAULTED on purpose (task E.1.3 D12): a default would let a future call site silently
// take the perspective arm under an orthographic camera, which is a wrong picture with no error, and
// there is no answer that is right in both modes. Every existing call site was converted explicitly.
[[nodiscard]] bool projectToViewport(const Mat4& viewProj, ProjectionMode mode, Vec3 worldPoint,
                                     Vec2 viewportSizePoints, Vec2& outPoints) noexcept;

// Clips a CLIP-SPACE segment to the mode's own in-front test, interpolating IN CLIP SPACE, BEFORE the
// perspective divide (D14) -- lerping the DIVIDED endpoints is the classic bug that bends straight
// lines. Returns false when the whole segment is behind. Mutates its arguments in place; the endpoint
// that was already in front is left untouched. `mode` is non-defaulted for the reason above, and
// trails the two mutated arguments because those read best adjacent.
[[nodiscard]] bool clipSegmentToNearPlane(Vec4& a, Vec4& b, ProjectionMode mode) noexcept;

// The D4 basis construction:
//     dir = forward() + right()*(ndc.x*aspect*tanHalf) + up()*(ndc.y*tanHalf)
// No matrix inverse, no near/far dependence, independent of the clip-depth convention, and with known
// closed forms at the centre and the four corners. `aspect` is width/height (UNITLESS -- the ONE
// number that comes from PIXELS, D18). Returns a ZERO direction, never an assert, for non-finite
// inputs: engine::normalize ASSERTS on a zero-length vector, so normalizeOrZero is used instead.
//
// Task E.1.3: it reads `camera.projectionMode()` itself rather than taking the mode as a parameter,
// because it already takes the whole camera -- so a PARALLEL arm is the ortho answer, with the ORIGIN
// varying across the image plane and the DIRECTION constant:
//     origin = position() + right()*(ndc.x*halfW) + up()*(ndc.y*halfH)   dir = forward()
// The origin therefore sits on the eye PLANE rather than at the eye POINT. That is why the pick needs no
// ortho special case: rayLocalBoxOverlap refuses a box wholly behind that plane (no t > 0 lies in it), and
// the triangle test's `t > 0` refuses every triangle behind it (PK32).
[[nodiscard]] Ray viewportRay(const EditorCamera& camera, Vec2 ndc, float aspect) noexcept;

// Where a dropped asset lands, given the drop ray (task 3.1.5). A TOTAL function: every input yields a
// FINITE point. It lives here rather than beside the drag payload because it is the fourth member of
// the screen<->world family this header already owns, and putting it anywhere else would give the tree
// a second place where a ray meets a plane.
inline constexpr float DROP_FALLBACK_DISTANCE = 5.0F;  // world units along the ray
inline constexpr float DROP_PLANE_EPSILON = 1.0e-6F;   // |dir.y| below this is "parallel to y = 0"
[[nodiscard]] Vec3 dropPlacementPoint(const Ray& ray) noexcept;

// Ray vs the axis-aligned box [-halfExtent, halfExtent]^3, IN THE SPACE OF THE ARGUMENTS.
// `direction` is deliberately NOT required to be unit length: pass the LOCAL-space direction
// UNNORMALISED and `outT` comes back in WORLD units (D2). That single omission is what makes hits
// from entities with wildly different scales comparable, so "nearest wins" means something.
// Returns false unless tMin > 0 -- ENTRY hits only, never "the camera is inside the box" (D3).
// `outT` is left UNTOUCHED on a miss.
[[nodiscard]] bool rayLocalBoxHit(Vec3 origin, Vec3 direction, float halfExtent, float& outT) noexcept;

// Ray vs the axis-aligned box `box`, IN THE SPACE OF THE ARGUMENTS -- the min/max generalisation of the
// half-extent overload above. A ZERO-THICKNESS axis is LEGAL and is the flat Plane primitive's own shape:
// the precondition is min <= max on all three axes, never min < max -- i.e. exactly Aabb::valid(), which
// already exists and already means this. Entry hits only (tMin > 0), outT untouched on a miss -- both
// semantics identical to the overload above.
//
// Since task F.1.1 the pick does not call this overload: pickEntity's broadphase is rayLocalBoxOverlap below,
// and the triangles decide. It stays for its entry-only contract, which the tier-0 cases pin, and the
// anti-vacuity arms of PK24, PK25 and I435 read it to show that the box rule alone would answer differently.
// The half-extent overload delegates to it, and it and rayLocalBoxOverlap both read the one file-local slab
// interval in picking.cpp, so there is still one slab ladder in the tree.
[[nodiscard]] bool rayLocalBoxHit(Vec3 origin, Vec3 direction, const Aabb& box, float& outT) noexcept;

// The broadphase of the per-triangle pick (task F.1.1): true iff some point of the ray at t > 0 lies in `box`,
// IN THE SPACE OF THE ARGUMENTS. The eye inside the box is an overlap -- the triangles then decide -- which is
// the one difference from the entry-only overload above. Same precondition as the Aabb overload (finite
// origin and direction, Aabb::valid()); false otherwise. It reads the SAME slab interval the overload does,
// so there is still one slab ladder in the tree.
[[nodiscard]] bool rayLocalBoxOverlap(Vec3 origin, Vec3 direction, const Aabb& box) noexcept;

// One click, in the units the pure functions want. Built by ViewportPanel::pickAt, the viewport's one pick,
// which the click and both drop paths call; built by hand in a tier-0 test.
struct PickRequest {
    Vec2 ndc{};                 // the click, NDC, y UP
    float aspect = 1.0F;        // width/height, derived from drawExtent in PIXELS -- UNITLESS (D18)
    Vec2 viewportSizePoints{};  // the image rect's size, POINTS -- for the screen-space radius (D5)
    float pointRadiusPoints = POINT_PICK_RADIUS_POINTS;
    // task E.2.3. The screen radius, IN POINTS, of an entity that draws a viewport icon -- the
    // INSCRIBED DISC of the icon's drawn square, not the square: the glyphs are inset by a
    // transparent gutter, so the corners are not part of what is drawn.
    //
    // <= 0 (and NaN, through the negated form in the walk) DISABLES THE ARM ENTIRELY, which is how
    // the panel expresses "the Gizmos toggle is off": no icon is drawn, so no icon is clickable, and
    // D9's whole justification -- that you can SEE what you are clicking -- goes away with the
    // picture.
    //
    // DECLARED BEFORE meshBounds ON PURPOSE. A designated initialiser must follow declaration order
    // in C++20; clang accepts a wrong order with -Wreorder-init-list, a WARNING, while GCC and MSVC
    // REJECT. Here, every pre-existing site names .meshBounds last and still compiles, and every new
    // site must name .iconRadiusPoints BEFORE it.
    float iconRadiusPoints = VIEWPORT_ICON_HALF_POINTS;
    // task 3.1.5: the resolved local boxes of referenced meshes. A DEFAULTED MEMBER on an aggregate, so
    // every existing PickRequest{...} designated initializer still compiles. Null means "primitives
    // only", which is exactly what this walk saw before references existed.
    const MeshBoundsLookup* meshBounds = nullptr;
    // task F.1.1: the triangles of referenced meshes and the sidedness of override materials, published by the
    // ledger beside the boxes. APPENDED after `meshBounds`, so every site that names `.meshBounds` last still
    // compiles. Null means "primitives only": a reference then resolves nowhere and is a disc.
    const PickGeometryLookup* meshGeometry = nullptr;
};

struct PickResult {
    Entity entity{};        // [stop:value] an INVALID handle is the miss -- never a null pointer, never a throw
    float distance = 0.0F;  // WORLD units from the eye: the nearest TRIANGLE's on a mesh hit (task F.1.1), the
                            // disc centre's on a point hit.
    bool isPoint = false;   // true when a NON-MESH entity won its screen-space disc (D5)
    [[nodiscard]] bool hit() const noexcept { return entity.valid(); }
};

// The world walk. O(N) with one Mat4 inverse per mesh entity and one triangle loop per mesh entity whose box
// the ray overlaps, run ONCE PER CLICK, not per frame -- a BVH is the right answer at a scale this repository
// does not have (A8). The nearest TRIANGLE hit wins (task F.1.1): the box is only the broadphase. A reference
// resolves for the pick iff its box AND its triangles are published; otherwise it is the disc.
//
// const World& is LOAD-BEARING, not stylistic: it is what structurally forbids World::each<T>, which
// logs one AERO_LOG_ERROR PER CALL for an unregistered type -- straight into 2.2.5's Console. This
// walk uses eachEntity + has/get exclusively, all of them const and all of them silent (F15/F17).
// It emits NO log record on ANY path (AC-11/INV-5). Do not "improve" it into each<MeshRenderer>.
[[nodiscard]] PickResult pickEntity(const World& world, const EditorCamera& camera, const PickRequest& request);

// What a click should DO. Mirrors the Hierarchy's modifier vocabulary (F5) and drops Range, which has
// no meaning in a viewport (there is no linear order over candidates to extend along).
enum class PickAction : std::uint8_t { None = 0, Select, Toggle, Add, Clear };

// The D9 table:
//   hit, no modifier   -> Select   replace the selection with exactly this entity
//   hit, Ctrl/Cmd      -> Toggle   add if absent, remove if present
//   hit, Shift         -> Add      add if absent; a NO-OP if present -- never removes
//   miss, no modifier  -> Clear    the universal "click empty space to deselect"
//   miss, any modifier -> None     a user extending a selection who misses by two pixels must not
//                                  lose what they have been building
// Ctrl/Cmd is tested BEFORE Shift, so the matrix is total and order-independent.
//
// PURE, and takes no Selection, so a tier-0 test drives all sixteen rows with no World and no panel.
// `alreadySelected` is DELIBERATELY not consulted: Toggle defers the add/remove choice to
// Selection::toggle and Add defers the no-op to Selection::add. It stays in the signature because
// that INDEPENDENCE is the contract, and picking_test.cpp case 12 asserts it by running every row
// with the flag both false and true. The definition leaves the name out (misc-unused-parameters is
// --warnings-as-errors on the Linux lane).
[[nodiscard]] PickAction pickSelectionAction(bool hit, bool alreadySelected, bool ctrlOrCmd, bool shift) noexcept;

// task F.1.2 (D1): the whole object a hit belongs to -- the entity reached by walking `entity`'s parent links to the
// one with no parent, or `entity` itself when it has none. Entity{} for a dead or null handle. ITERATIVE, O(depth),
// no allocation (misc-no-recursion). It reads only what every scene stores, so an imported model, a prefab instance
// and a hand-built group promote alike, and a model nested under an organising entity promotes to the organiser.
[[nodiscard]] Entity outermostAncestor(const World& world, Entity entity);

// task F.1.2: what one viewport click does, and to which entity.
struct PickTarget {
    PickAction action = PickAction::None;
    Entity entity{};  // [stop:value] the entity `action` applies to; Entity{} for Clear and None
};

// task F.1.2 (D2, D4): what a viewport click does and to WHICH entity, from the one pick's result. PURE: it reads
// `selection.contains` and `selection.entities()` and makes no Selection call -- applyPickAction stays the one place a
// decision becomes a mutation, so one click is one revision bump.
//
// Let h be the hit entity, R = outermostAncestor(h), and name the selection's state against R:
//   "R selected"                 R is in the selection;
//   "inside R, R not selected"   some selected s != R lies in R's subtree (isDescendantOf) and R is not selected;
//   "nothing of R selected"      neither. A selection of {R, part} is the FIRST column.
// A miss, or a hit that is not alive, is today's table with no entity: plain -> Clear, any modifier -> None.
// An icon or disc hit (PickResult::isPoint) never promotes: it is today's table on the hit itself (D4).
// Otherwise the action is pickSelectionAction's (Ctrl/Cmd before Shift), and its target is:
//   plain click   -> the part h when R is selected or something inside R is; else R (the first click takes the model)
//   Ctrl/Cmd, Shift -> the part h only in the "inside R, R not selected" column; else R
// A click on a top-level entity has R == h, so every cell yields h and the click is the pre-F.1.2 click.
[[nodiscard]] PickTarget pickClickTarget(const World& world, const Selection& selection, const PickResult& hit,
                                         bool ctrlOrCmd, bool shift);

// The ONE place a PickAction becomes a Selection mutation. Separated from the decision so the decision
// stays pure and this stays a five-arm switch with nothing to get wrong. Both writers of the shared
// Selection -- the Hierarchy and now the Viewport -- funnel through the same Selection mutators, so
// whatever 2.4.2 decides to wrap for undo, it wraps both call sites at once (D22).
void applyPickAction(Selection& selection, PickAction action, Entity entity);

}  // namespace engine::editor
