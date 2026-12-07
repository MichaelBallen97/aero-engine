// Aero Engine — editor_prefs.json's codec and its two file operations (task E.3.2). PURE std C++ plus
// the editor's own text-file primitive and aero::reflect's JSON: NO SDL, NO <filesystem>, NO ImGui,
// NO logging. The path this reads and writes is resolved by the caller (project_file.cpp owns the SDL
// half) and the one WARN lives in editor_app.cpp.
#include <aero/editor/editor_prefs.hpp>
#include <aero/editor/gizmo.hpp>  // task E.6.2: the snap ranges and defaults
#include <aero/editor/text_file.hpp>
#include <aero/reflect/json_reader.hpp>
#include <aero/reflect/json_value.hpp>
#include <aero/reflect/json_writer.hpp>
#include <aero/render/tonemap.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace engine::editor {

namespace {

// JsonValue / JsonParseResult / JsonWriter / parseJson live in `engine`, NOT in `engine::reflect`
// (json_value.hpp:15, json_reader.hpp:15, json_writer.hpp:7), so the unqualified names below resolve
// through the enclosing namespace exactly as blender_tool.cpp's codec does.
constexpr std::string_view VERSION_KEY = "version";
constexpr std::string_view FOCUS_FOLLOWS_SELECTION_KEY = "focusFollowsSelection";
constexpr std::string_view SNAP_ENABLED_KEY = "snapEnabled";                        // task E.6.2
constexpr std::string_view SNAP_TRANSLATE_STEP_KEY = "snapTranslateStep";           // task E.6.2
constexpr std::string_view SNAP_ROTATE_STEP_DEGREES_KEY = "snapRotateStepDegrees";  // task E.6.2
constexpr std::string_view SNAP_SCALE_STEP_KEY = "snapScaleStep";                   // task E.6.2
constexpr std::string_view WINDOW_FULL_SCREEN_KEY = "windowFullScreen";             // task F.2.1
constexpr std::string_view WINDOW_MAXIMIZED_KEY = "windowMaximized";                // task F.2.1
constexpr std::string_view WINDOW_X_KEY = "windowX";                                // task F.2.1
constexpr std::string_view WINDOW_Y_KEY = "windowY";                                // task F.2.1
constexpr std::string_view WINDOW_WIDTH_KEY = "windowWidth";                        // task F.2.1
constexpr std::string_view WINDOW_HEIGHT_KEY = "windowHeight";                      // task F.2.1
constexpr std::string_view VIEWPORT_PROJECTION_KEY = "viewportProjection";          // task F.2.2
constexpr std::string_view VIEWPORT_FOV_DEGREES_KEY = "viewportFovDegrees";         // task F.2.2
constexpr std::string_view VIEWPORT_TONEMAP_KEY = "viewportTonemap";                // task F.2.2
constexpr std::string_view VIEWPORT_EXPOSURE_KEY = "viewportExposure";              // task F.2.2
constexpr std::string_view VIEWPORT_GRID_KEY = "viewportGrid";                      // task F.2.2
constexpr std::string_view VIEWPORT_GIZMOS_KEY = "viewportGizmos";                  // task F.2.2
constexpr std::string_view VIEWPORT_VIEW_AXIS_KEY = "viewportViewAxis";             // task F.2.2
constexpr std::string_view VIEWPORT_STATS_KEY = "viewportStats";                    // task F.2.2

// task F.2.2: the spellings of the two enumerations. Exact, case included: this file validates, never normalizes.
constexpr std::string_view PROJECTION_PERSPECTIVE = "perspective";
constexpr std::string_view PROJECTION_ORTHOGRAPHIC = "orthographic";
constexpr std::string_view TONEMAP_NONE = "none";
constexpr std::string_view TONEMAP_REINHARD = "reinhard";
constexpr std::string_view TONEMAP_ACES = "aces";

// task F.2.1: the window keys' ranges, inclusive. A position is any coordinate a desktop can hold; a size is at
// least one pixel. docs/09 section 8.5 states the same numbers.
constexpr std::int64_t WINDOW_COORD_MIN = -32768;
constexpr std::int64_t WINDOW_COORD_MAX = 32768;
constexpr std::int64_t WINDOW_EXTENT_MIN = 1;
constexpr std::int64_t WINDOW_EXTENT_MAX = 32768;

// The header restates gizmo.hpp's defaults to stay include-light; these keep the two from drifting.
static_assert(EditorPrefs{}.snapTranslateStep == GIZMO_SNAP_TRANSLATE);
static_assert(EditorPrefs{}.snapRotateStepDegrees == GIZMO_SNAP_ROTATE_DEGREES);
static_assert(EditorPrefs{}.snapScaleStep == GIZMO_SNAP_SCALE);
static_assert(!EditorPrefs{}.snapEnabled);

// The three readers below are FILE-LOCAL COPIES of blender_tool.cpp's shape (:409, :419, :443), which
// lives in THAT TU's anonymous namespace and is not reachable from here. optionalBool has no
// counterpart anywhere in the tree and is new. Scaffolding is copied; the assertion is shared --
// text_file_test.cpp's TempDir banner states the same posture for tests.

[[nodiscard]] const JsonValue* objectRoot(const JsonParseResult& parsed) noexcept {
    if (!parsed.value.has_value()) {
        // NOT `!parsed.ok()`: bugprone-unchecked-optional-access cannot connect an opaque out-of-line
        // ok() to `value` (project.cpp's precedent, asset_cache.cpp's second application).
        return nullptr;
    }
    const JsonValue& root = *parsed.value;
    return root.isObject() ? &root : nullptr;
}

[[nodiscard]] bool versionEquals(const JsonValue& root, int expected) noexcept {
    const JsonValue* version = root.find(VERSION_KEY);
    if (version == nullptr) {
        return false;
    }
    const std::optional<std::uint64_t> value = version->asU64();
    return value.has_value() && *value == static_cast<std::uint64_t>(expected);
}

// An OPTIONAL bool: ABSENT leaves `out` untouched and succeeds -- which is what makes appending a key
// to this file a non-breaking change. PRESENT-BUT-NOT-A-BOOL is a MISS for the WHOLE document, because
// a file whose shape disagrees with this one is not a file this build wrote. A number or a string is
// never coerced: docs/09 section 8.2's non-string blenderPath rule, one type over.
[[nodiscard]] bool optionalBool(const JsonValue& root, std::string_view key, bool& out) {
    const JsonValue* field = root.find(key);
    if (field == nullptr) {
        return true;  // absent -> the default, and that is not a failure
    }
    const std::optional<bool> value = field->asBool();
    if (!value.has_value()) {
        return false;
    }
    out = *value;
    return true;
}

// task E.6.2: an OPTIONAL snap step. ABSENT leaves `out` untouched and succeeds. PRESENT must be a JSON number
// (an integral `15` is one: JsonValue::asF32 parses any number lexeme), finite, and inside the operation's own
// range, boundaries included -- anything else is a MISS for the whole document, never a clamped value.
[[nodiscard]] bool optionalStepInRange(const JsonValue& root, std::string_view key, GizmoOperation op, float& out) {
    const JsonValue* field = root.find(key);
    if (field == nullptr) {
        return true;
    }
    const std::optional<float> value = field->asF32();
    if (!value.has_value() || !std::isfinite(*value)) {
        return false;
    }
    const SnapRange range = snapStepRange(op);
    if (!(*value >= range.min && *value <= range.max)) {
        return false;
    }
    out = *value;
    return true;
}

// task F.2.1: an OPTIONAL integer pair. BOTH keys absent leaves `out` empty and succeeds; ONE present is a MISS for
// the document, because a window at (x, 0) is a window the file never described. Each present value must be an INTEGRAL
// lexeme (JsonValue::asI64: `1920.0` is not one) inside [lo, hi]; a string, a float and null are all refused.
[[nodiscard]] bool optionalIntegerPair(const JsonValue& root, std::string_view firstKey, std::string_view secondKey,
                                       std::int64_t lo, std::int64_t hi,
                                       std::optional<std::pair<std::int32_t, std::int32_t>>& out) {
    const JsonValue* first = root.find(firstKey);
    const JsonValue* second = root.find(secondKey);
    if (first == nullptr && second == nullptr) {
        return true;
    }
    if (first == nullptr || second == nullptr) {
        return false;
    }
    const std::optional<std::int64_t> a = first->asI64();
    const std::optional<std::int64_t> b = second->asI64();
    if (!a.has_value() || !b.has_value() || *a < lo || *a > hi || *b < lo || *b > hi) {
        return false;
    }
    out = std::pair<std::int32_t, std::int32_t>{static_cast<std::int32_t>(*a), static_cast<std::int32_t>(*b)};
    return true;
}

// task F.2.1: the six window keys, in one place so parseEditorPrefs stays one condition.
[[nodiscard]] bool readWindowPrefs(const JsonValue& root, WindowPrefs& out) {
    if (!optionalBool(root, WINDOW_FULL_SCREEN_KEY, out.fullScreen) ||
        !optionalBool(root, WINDOW_MAXIMIZED_KEY, out.maximized)) {
        return false;
    }
    std::optional<std::pair<std::int32_t, std::int32_t>> position;
    std::optional<std::pair<std::int32_t, std::int32_t>> size;
    if (!optionalIntegerPair(root, WINDOW_X_KEY, WINDOW_Y_KEY, WINDOW_COORD_MIN, WINDOW_COORD_MAX, position) ||
        !optionalIntegerPair(root, WINDOW_WIDTH_KEY, WINDOW_HEIGHT_KEY, WINDOW_EXTENT_MIN, WINDOW_EXTENT_MAX, size)) {
        return false;
    }
    if (position.has_value()) {
        out.position = platform::WindowPosition{position->first, position->second};
    }
    if (size.has_value()) {
        out.size = platform::WindowSize{size->first, size->second};
    }
    return true;
}

// task F.2.2: an OPTIONAL string that must be one of two or three exact spellings. ABSENT leaves `out` untouched and
// succeeds; a present non-string, or a string that is none of the spellings, is a MISS for the document.
[[nodiscard]] bool optionalProjection(const JsonValue& root, ProjectionMode& out) {
    const JsonValue* field = root.find(VIEWPORT_PROJECTION_KEY);
    if (field == nullptr) {
        return true;
    }
    const std::optional<std::string_view> text = field->asString();
    if (!text.has_value()) {
        return false;
    }
    if (*text == PROJECTION_PERSPECTIVE) {
        out = ProjectionMode::Perspective;
        return true;
    }
    if (*text == PROJECTION_ORTHOGRAPHIC) {
        out = ProjectionMode::Orthographic;
        return true;
    }
    return false;
}

[[nodiscard]] bool optionalTonemapCurve(const JsonValue& root, render::TonemapOperator& out) {
    const JsonValue* field = root.find(VIEWPORT_TONEMAP_KEY);
    if (field == nullptr) {
        return true;
    }
    const std::optional<std::string_view> text = field->asString();
    if (!text.has_value()) {
        return false;
    }
    if (*text == TONEMAP_NONE) {
        out = render::TonemapOperator::None;
        return true;
    }
    if (*text == TONEMAP_REINHARD) {
        out = render::TonemapOperator::Reinhard;
        return true;
    }
    if (*text == TONEMAP_ACES) {
        out = render::TonemapOperator::AcesApprox;
        return true;
    }
    return false;
}

// task F.2.2: an OPTIONAL integer in [lo, hi] (an integral lexeme only: `60.0` is a MISS).
[[nodiscard]] bool optionalIntegerInRange(const JsonValue& root, std::string_view key, std::int64_t lo, std::int64_t hi,
                                          std::int32_t& out) {
    const JsonValue* field = root.find(key);
    if (field == nullptr) {
        return true;
    }
    const std::optional<std::int64_t> value = field->asI64();
    if (!value.has_value() || *value < lo || *value > hi) {
        return false;
    }
    out = static_cast<std::int32_t>(*value);
    return true;
}

// task F.2.2: an OPTIONAL number in [lo, hi], never clamped; one that rounds to an infinity is a MISS.
[[nodiscard]] bool optionalExposure(const JsonValue& root, float& out) {
    const JsonValue* field = root.find(VIEWPORT_EXPOSURE_KEY);
    if (field == nullptr) {
        return true;
    }
    const std::optional<float> value = field->asF32();
    if (!value.has_value() || !std::isfinite(*value) ||
        !(*value >= render::MIN_EXPOSURE && *value <= render::MAX_EXPOSURE)) {
        return false;
    }
    out = *value;
    return true;
}

// task F.2.2: the eight viewport keys, in one place so parseEditorPrefs stays one condition.
[[nodiscard]] bool readViewportOptions(const JsonValue& root, ViewportOptions& out) {
    return optionalProjection(root, out.projection) &&
           optionalIntegerInRange(root, VIEWPORT_FOV_DEGREES_KEY, VIEWPORT_FOV_MIN_DEGREES, VIEWPORT_FOV_MAX_DEGREES,
                                  out.fovDegrees) &&
           optionalTonemapCurve(root, out.tonemap.curve) && optionalExposure(root, out.tonemap.exposure) &&
           optionalBool(root, VIEWPORT_GRID_KEY, out.grid) && optionalBool(root, VIEWPORT_GIZMOS_KEY, out.gizmos) &&
           optionalBool(root, VIEWPORT_VIEW_AXIS_KEY, out.viewAxis) &&
           optionalBool(root, VIEWPORT_STATS_KEY, out.stats);
}

// task F.2.2: the writer's spellings. No default: a new enumerator is a -Wswitch error. Count writes "aces", the curve
// sanitizeTonemapParams maps it to: the document only ever holds sanitized params.
[[nodiscard]] std::string_view projectionSpelling(ProjectionMode mode) noexcept {
    switch (mode) {
        case ProjectionMode::Perspective:
            return PROJECTION_PERSPECTIVE;
        case ProjectionMode::Orthographic:
            return PROJECTION_ORTHOGRAPHIC;
    }
    return PROJECTION_PERSPECTIVE;
}

[[nodiscard]] std::string_view tonemapSpelling(render::TonemapOperator op) noexcept {
    switch (op) {
        case render::TonemapOperator::None:
            return TONEMAP_NONE;
        case render::TonemapOperator::Reinhard:
            return TONEMAP_REINHARD;
        case render::TonemapOperator::AcesApprox:
        case render::TonemapOperator::Count:
            break;
    }
    return TONEMAP_ACES;
}

}  // namespace

std::optional<EditorPrefs> parseEditorPrefs(std::string_view text) {
    const JsonParseResult parsed = parseJson(text);
    const JsonValue* root = objectRoot(parsed);
    if (root == nullptr || !versionEquals(*root, EDITOR_PREFS_FORMAT_VERSION)) {
        return std::nullopt;
    }
    EditorPrefs prefs;
    if (!optionalBool(*root, FOCUS_FOLLOWS_SELECTION_KEY, prefs.focusFollowsSelection) ||
        !optionalBool(*root, SNAP_ENABLED_KEY, prefs.snapEnabled) ||
        !optionalStepInRange(*root, SNAP_TRANSLATE_STEP_KEY, GizmoOperation::Translate, prefs.snapTranslateStep) ||
        !optionalStepInRange(*root, SNAP_ROTATE_STEP_DEGREES_KEY, GizmoOperation::Rotate,
                             prefs.snapRotateStepDegrees) ||
        !optionalStepInRange(*root, SNAP_SCALE_STEP_KEY, GizmoOperation::Scale, prefs.snapScaleStep) ||
        !readWindowPrefs(*root, prefs.window) || !readViewportOptions(*root, prefs.viewport)) {
        return std::nullopt;
    }
    return prefs;
}

std::string writeEditorPrefsText(const EditorPrefs& prefs) {
    JsonWriter writer;  // the DEFAULT config: pretty, 2-space -- docs/09's canonical form. Do NOT
                        // spell the config out; a second spelling is a second truth.
    writer.beginObject();
    writer.key(VERSION_KEY);
    writer.value(static_cast<long long>(EDITOR_PREFS_FORMAT_VERSION));
    writer.key(FOCUS_FOLLOWS_SELECTION_KEY);
    writer.value(prefs.focusFollowsSelection);
    // task E.6.2: the four snap keys, after it, in this fixed order (docs/09 section 8.5). value(float) is
    // shortest-round-trip, so 0.5F writes 0.5 and 15.0F writes 15.
    writer.key(SNAP_ENABLED_KEY);
    writer.value(prefs.snapEnabled);
    writer.key(SNAP_TRANSLATE_STEP_KEY);
    writer.value(prefs.snapTranslateStep);
    writer.key(SNAP_ROTATE_STEP_DEGREES_KEY);
    writer.value(prefs.snapRotateStepDegrees);
    writer.key(SNAP_SCALE_STEP_KEY);
    writer.value(prefs.snapScaleStep);
    // task F.2.1: the window keys, after them. A position or a size is written only when engaged, as a pair.
    writer.key(WINDOW_FULL_SCREEN_KEY);
    writer.value(prefs.window.fullScreen);
    writer.key(WINDOW_MAXIMIZED_KEY);
    writer.value(prefs.window.maximized);
    if (prefs.window.position.has_value()) {
        writer.key(WINDOW_X_KEY);
        writer.value(static_cast<long long>(prefs.window.position->x));
        writer.key(WINDOW_Y_KEY);
        writer.value(static_cast<long long>(prefs.window.position->y));
    }
    if (prefs.window.size.has_value()) {
        writer.key(WINDOW_WIDTH_KEY);
        writer.value(static_cast<long long>(prefs.window.size->width));
        writer.key(WINDOW_HEIGHT_KEY);
        writer.value(static_cast<long long>(prefs.window.size->height));
    }
    // task F.2.2: the eight viewport keys, after them, always written, in this fixed order.
    writer.key(VIEWPORT_PROJECTION_KEY);
    writer.value(projectionSpelling(prefs.viewport.projection));
    writer.key(VIEWPORT_FOV_DEGREES_KEY);
    writer.value(static_cast<long long>(prefs.viewport.fovDegrees));
    writer.key(VIEWPORT_TONEMAP_KEY);
    writer.value(tonemapSpelling(prefs.viewport.tonemap.curve));
    writer.key(VIEWPORT_EXPOSURE_KEY);
    writer.value(prefs.viewport.tonemap.exposure);
    writer.key(VIEWPORT_GRID_KEY);
    writer.value(prefs.viewport.grid);
    writer.key(VIEWPORT_GIZMOS_KEY);
    writer.value(prefs.viewport.gizmos);
    writer.key(VIEWPORT_VIEW_AXIS_KEY);
    writer.value(prefs.viewport.viewAxis);
    writer.key(VIEWPORT_STATS_KEY);
    writer.value(prefs.viewport.stats);
    writer.endObject();
    std::string text = writer.str();
    text += '\n';  // exactly ONE trailing newline (the writer itself has none; parseJson accepts it)
    return text;
}

EditorPrefs readEditorPrefs(std::string_view pathUtf8, bool& corrupt) {
    corrupt = false;
    if (pathUtf8.empty()) {
        return {};  // this instance does not persist preferences at all (D14) -- not a failure
    }
    const FileReadResult read = readTextFile(pathUtf8);
    if (!read.text.has_value()) {
        // readTextFile disengages `text` for a MISSING file, a DIRECTORY and an UNREADABLE file alike,
        // so the read alone cannot tell "the normal state on a fresh machine" from "this file exists
        // and the OS refused it" -- and the header above says those two must never be conflated. A
        // root-owned or ACL-blocked editor_prefs.json would otherwise reset the user's preference to
        // ON with no diagnostic at all. fileExists is the discriminator, and it is the one the caller
        // needs: absent -> silent, present-but-unreadable -> the one WARN.
        corrupt = fileExists(pathUtf8);
        return {};
    }
    const std::optional<EditorPrefs> parsed = parseEditorPrefs(*read.text);
    if (!parsed.has_value()) {
        corrupt = true;  // it EXISTS and does not parse -- the caller emits the one WARN
        return {};
    }
    return *parsed;
}

std::string writeEditorPrefs(std::string_view pathUtf8, const EditorPrefs& prefs) {
    if (pathUtf8.empty()) {
        return {};  // D14: no path means no file, and that is a success
    }
    // A NAMED LOCAL, FIRST, exactly as the amended INV-A1 requires of every path handed to a write
    // path (blender_service.cpp:175-176). ONE writeTextFileAtomic call in this TU, and section V6 is
    // the grep that keeps it one.
    const std::string prefsPath(pathUtf8);
    return writeTextFileAtomic(prefsPath, writeEditorPrefsText(prefs));
}

}  // namespace engine::editor
