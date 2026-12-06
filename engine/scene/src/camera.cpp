// engine/scene/src/camera.cpp — task 1.3.3: engine::Camera's view/projection matrices. The THIRD TU
// in engine/scene. Like transform.cpp it knows both World (via worldMatrix's declaration) and a
// component; unlike transform.cpp it needs no internal seam (no registration here — that stays in
// transform.cpp's registerBuiltinComponents, D9) and never touches World's definition (viewMatrix
// only forwards its `world` reference into worldMatrix). Nothing here logs and nothing here fails;
// checkCamera (task F.1.5) is the one place that decides whether a Camera can be drawn.

#include <aero/core/profiler.hpp>
#include <aero/scene/camera.hpp>
#include <aero/scene/transform.hpp>  // worldMatrix (declaration only; World stays incomplete here)

#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <string_view>

namespace engine {

namespace {

[[nodiscard]] bool allFinite(const Mat4& m) noexcept {
    const float* values = m.data();
    for (std::size_t i = 0; i < 16U; ++i) {
        if (!std::isfinite(values[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace

Mat4 projectionMatrix(const Camera& camera, float aspect) {
    return perspective(camera.fovYRadians, aspect, camera.nearPlane, camera.farPlane);
}

Mat4 viewMatrix(const World& world, Entity entity) {
    AERO_PROFILE_ZONE;  // an inverse + the worldMatrix ancestor walk
    return inverse(worldMatrix(world, entity));
}

CameraCheck checkCamera(const Camera& camera, const Mat4& cameraWorld, float aspect) noexcept {
    const auto refuse = [](CameraFault fault) { return CameraCheck{.fault = fault}; };
    // Each test is the NEGATION of an acceptance, so a NaN refuses (render.md's negated-comparison rule).
    if (!(std::isfinite(camera.fovYRadians) && camera.fovYRadians > 0.0F &&
          camera.fovYRadians < std::numbers::pi_v<float>)) {  // pi_v<float> > pi, so pi_v itself refuses
        return refuse(CameraFault::FieldOfView);
    }
    if (!(std::isfinite(camera.nearPlane) && camera.nearPlane > 0.0F)) {
        return refuse(CameraFault::NearPlane);
    }
    if (!(std::isfinite(camera.farPlane) && camera.farPlane > camera.nearPlane)) {
        return refuse(CameraFault::FarPlane);
    }
    // FLT_EPSILON exactly is GLM's own Debug assert (matrix_clip_space.inl), which perspective()'s asserts admit.
    if (!(std::isfinite(aspect) && aspect > 0.0F) || aspect == std::numeric_limits<float>::epsilon()) {
        return refuse(CameraFault::Aspect);
    }
    if (!allFinite(cameraWorld)) {
        return refuse(CameraFault::Pose);
    }
    const Mat4 view = inverse(cameraWorld);  // a zero-scale parent: finite world, non-finite inverse
    if (!allFinite(view)) {
        return refuse(CameraFault::Pose);
    }
    const Mat4 proj = projectionMatrix(camera, aspect);  // every perspective() assert is satisfied here
    if (!allFinite(proj)) {
        return refuse(CameraFault::Projection);  // 1/(aspect*tan) or far*near overflowed
    }
    return CameraCheck{.fault = CameraFault::None, .view = view, .proj = proj};
}

std::string_view cameraFaultLabel(CameraFault fault) noexcept {
    switch (fault) {
        case CameraFault::None:
            return "drawable";
        case CameraFault::FieldOfView:
            return "field of view";
        case CameraFault::NearPlane:
            return "near plane";
        case CameraFault::FarPlane:
            return "far plane";
        case CameraFault::Aspect:
            return "aspect";
        case CameraFault::Pose:
            return "pose";
        case CameraFault::Projection:
            return "projection";
    }
    return "drawable";
}

}  // namespace engine
