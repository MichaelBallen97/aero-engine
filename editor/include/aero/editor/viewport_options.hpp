#pragma once
// Aero Engine — the viewport's options as ONE value (task F.2.2). PUBLIC and PURE: no ImGui, no entt, no GPU, no
// logging. The projection, the field of view, the tonemap params and the four overlay toggles, which the chip's popover
// edited one control at a time and View > Viewport edits as a whole. The panel keeps owning the live state;
// ViewportPanel::viewportOptions() reads it into this value and applyViewportOptions() writes it back, so the menu, the
// prefs file and every test setter agree on one definition of "what the viewport's options are".
//
// The defaults are the panel's own, restated: Perspective, 60 degrees, render::TonemapParams{}, four toggles on. A
// first launch therefore holds exactly the options it had before this value existed, and writes no document of its own.

#include <aero/editor/editor_camera.hpp>
#include <aero/render/tonemap.hpp>

#include <cstdint>

namespace engine::editor {

inline constexpr std::int32_t VIEWPORT_FOV_MIN_DEGREES = 10;
inline constexpr std::int32_t VIEWPORT_FOV_MAX_DEGREES = 120;
inline constexpr std::int32_t VIEWPORT_FOV_DEFAULT_DEGREES = 60;  // DEFAULT_FOV_Y, in whole degrees
// Moved from viewport_hud.hpp: both View-menu sliders' width, in font units.
inline constexpr float VIEW_OPTIONS_SLIDER_FONT_MULTIPLE = 10.0F;

struct ViewportOptions {
    ProjectionMode projection = ProjectionMode::Perspective;
    std::int32_t fovDegrees = VIEWPORT_FOV_DEFAULT_DEGREES;
    render::TonemapParams tonemap{};
    bool grid = true;
    bool gizmos = true;
    bool viewAxis = true;
    bool stats = true;
    bool operator==(const ViewportOptions&) const = default;
};

// std::lround(degrees(radians)) clamped to [MIN, MAX]; a non-finite input is DEFAULT.
[[nodiscard]] std::int32_t viewportFovDegrees(float fovYRadians) noexcept;

// radians(clamp(degrees, MIN, MAX)): the clamp comes first, so 121 is exactly radians(120).
[[nodiscard]] float viewportFovRadians(std::int32_t degrees) noexcept;

// `requested`, except: fovDegrees is taken only when requested.projection is Perspective (else current's is kept) and
// is clamped to [MIN, MAX]; the tonemap goes through render::sanitizeTonemapParams.
[[nodiscard]] ViewportOptions resolveViewportOptionsRequest(const ViewportOptions& current,
                                                            const ViewportOptions& requested) noexcept;

// The menu's labels: "None", "Reinhard", "ACES". A no-default switch, so a fourth enumerator is a -Wswitch error;
// Count answers "ACES", the curve sanitizeTonemapParams maps it to.
[[nodiscard]] const char* tonemapOperatorMenuLabel(render::TonemapOperator op) noexcept;

}  // namespace engine::editor
