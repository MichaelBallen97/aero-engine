// Aero Engine — the viewport's options as one value (task F.2.2). PURE: the arithmetic and the labels only.
#include <aero/core/math.hpp>
#include <aero/editor/viewport_options.hpp>
#include <aero/render/tonemap.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace engine::editor {

std::int32_t viewportFovDegrees(float fovYRadians) noexcept {
    const float whole = degrees(fovYRadians);
    if (!std::isfinite(whole)) {
        return VIEWPORT_FOV_DEFAULT_DEGREES;
    }
    // Clamp the float BEFORE the integer conversion: lround of a huge float is not defined to land in range.
    const float clamped =
        std::clamp(whole, static_cast<float>(VIEWPORT_FOV_MIN_DEGREES), static_cast<float>(VIEWPORT_FOV_MAX_DEGREES));
    return static_cast<std::int32_t>(std::lround(clamped));
}

float viewportFovRadians(std::int32_t degreesValue) noexcept {
    const std::int32_t clamped = std::clamp(degreesValue, VIEWPORT_FOV_MIN_DEGREES, VIEWPORT_FOV_MAX_DEGREES);
    return radians(static_cast<float>(clamped));
}

ViewportOptions resolveViewportOptionsRequest(const ViewportOptions& current,
                                              const ViewportOptions& requested) noexcept {
    ViewportOptions resolved = requested;
    // The field of view is greyed in Orthographic: a request made there cannot move it.
    resolved.fovDegrees = requested.projection == ProjectionMode::Perspective
                              ? std::clamp(requested.fovDegrees, VIEWPORT_FOV_MIN_DEGREES, VIEWPORT_FOV_MAX_DEGREES)
                              : current.fovDegrees;
    resolved.tonemap = render::sanitizeTonemapParams(requested.tonemap);
    return resolved;
}

const char* tonemapOperatorMenuLabel(render::TonemapOperator op) noexcept {
    switch (op) {  // NO default: -- a fourth enumerator must be a -Wswitch error, never silent
        case render::TonemapOperator::None:
            return "None";
        case render::TonemapOperator::Reinhard:
            return "Reinhard";
        case render::TonemapOperator::AcesApprox:
        case render::TonemapOperator::Count:
            break;
    }
    return "ACES";
}

}  // namespace engine::editor
