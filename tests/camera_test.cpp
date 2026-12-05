// tests/camera_test.cpp — task 1.3.3: engine::Camera, its projection/view matrices, and its
// built-in registration. Tier-0 throughout: no GPU, no reflect-gen, no generated code, no files, no
// randomness. Rides aero_tests unconditionally and passes identically with
// -DAERO_REFLECT_TOOLS=OFF — the structural proof that the component has zero codegen dependency.

#include <aero/core/math.hpp>
#include <aero/scene/scene.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <ostream>
#include <string_view>
#include <type_traits>
#include <utility>

using engine::Camera;
using engine::CameraFault;
using engine::Entity;
using engine::Mat4;
using engine::Quat;
using engine::Transform;
using engine::Vec3;
using engine::World;

TEST_CASE("camera: layout") {
    static_assert(std::is_trivially_copyable_v<Camera>);
    static_assert(std::is_standard_layout_v<Camera>);
    static_assert(std::is_aggregate_v<Camera>);
    static_assert(sizeof(Camera) == 3 * sizeof(float));
}

TEST_CASE("camera: default value") {
    const Camera c{};
    CHECK(c.fovYRadians == engine::radians(60.0F));
    CHECK(c.nearPlane == 0.1F);
    CHECK(c.farPlane == 100.0F);

    CHECK(Camera{} == Camera{});
    Camera other{};
    other.farPlane = 50.0F;
    CHECK_FALSE(Camera{} == other);
}

TEST_CASE("camera: projectionMatrix matches perspective() with the given aspect (AC-2)") {
    const Camera c{};

    for (const float aspect : {16.0F / 9.0F, 1.0F, 0.5F}) {
        CAPTURE(aspect);
        const Mat4 projected = engine::projectionMatrix(c, aspect);
        const Mat4 expected = engine::perspective(c.fovYRadians, aspect, c.nearPlane, c.farPlane);
        CHECK(projected == expected);  // exact — same call, same inputs
    }

    // Aspect is genuinely applied, not a tautology: perspective() sets col0.x = f/aspect,
    // col1.y = f, so col0.x * aspect == col1.y for any aspect.
    const float aspect = 1.777F;
    const Mat4 m = engine::projectionMatrix(c, aspect);
    CHECK(engine::approxEquals(m.columns[0].x * aspect, m.columns[1].y));
}

TEST_CASE("camera: viewMatrix (AC-3)") {
    World w;

    SUBCASE("translated-only camera: the world origin maps to the camera's local origin") {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e, Transform{Vec3{3.0F, 4.0F, 5.0F}, Quat::identity(), Vec3::one()}) != nullptr);

        const Vec3 camWorldPos = engine::transformPoint(engine::worldMatrix(w, e), Vec3::zero());
        const Vec3 mapped = engine::transformPoint(engine::viewMatrix(w, e), camWorldPos);
        CHECK(engine::approxEquals(mapped, Vec3::zero()));
    }

    SUBCASE("rotated + translated: view * world is the identity") {
        const Entity e = w.create();
        const Transform t{Vec3{1.0F, 2.0F, 3.0F}, engine::fromAxisAngle(Vec3::unitY(), engine::radians(37.0F)),
                          Vec3::one()};
        REQUIRE(w.add<Transform>(e, t) != nullptr);

        CHECK(engine::approxEquals(engine::viewMatrix(w, e) * engine::worldMatrix(w, e), Mat4::identity()));
    }

    SUBCASE("dead entity -> identity, silently") {
        const Entity dead = w.create();
        REQUIRE(w.destroy(dead));
        CHECK(engine::viewMatrix(w, dead) == Mat4::identity());
    }

    SUBCASE("never-transformed entity -> identity, silently") {
        const Entity e = w.create();
        CHECK(engine::viewMatrix(w, e) == Mat4::identity());
    }

    SUBCASE("moved-from World -> identity, silently") {
        std::optional<World> mw;
        mw.emplace();
        const Entity e = mw->create();
        const World movedTo = std::move(*mw);
        CHECK(movedTo.entityCount() == 1);
        CHECK(engine::viewMatrix(*mw, e) == Mat4::identity());
    }
}

TEST_CASE("camera: registration (AC-4)") {
    World w;
    CHECK(w.findComponentType("engine::Camera").valid());
    CHECK(w.findComponentType("engine::Camera") == engine::componentTypeId<Camera>());

    const Entity e = w.create();
    auto* added = w.add<Camera>(e, Camera{engine::radians(90.0F), 0.5F, 200.0F});
    REQUIRE(added != nullptr);
    CHECK(added->fovYRadians == engine::radians(90.0F));
    CHECK(w.has<Camera>(e));

    auto* got = w.get<Camera>(e);
    REQUIRE(got != nullptr);
    got->nearPlane = 1.0F;
    CHECK(w.get<Camera>(e)->nearPlane == 1.0F);

    CHECK(w.componentCount<Camera>() == 1);
    CHECK(w.remove<Camera>(e));
    CHECK_FALSE(w.has<Camera>(e));
    CHECK(w.componentCount<Camera>() == 0);
}

// ---- task F.1.5: checkCamera, the one predicate for "this Camera can be drawn" ----------------------------------

namespace {

constexpr float CF_ASPECT = 16.0F / 9.0F;
constexpr float CF_NAN = std::numeric_limits<float>::quiet_NaN();
constexpr float CF_INF = std::numeric_limits<float>::infinity();

void expectRefused(const Camera& camera, const Mat4& world, float aspect, CameraFault expected) {
    const engine::CameraCheck check = engine::checkCamera(camera, world, aspect);
    CAPTURE(camera.fovYRadians);
    CAPTURE(camera.nearPlane);
    CAPTURE(camera.farPlane);
    CAPTURE(aspect);
    CHECK((check.fault == expected));
    CHECK(check.view == Mat4::identity());
    CHECK(check.proj == Mat4::identity());
}

void expectAccepted(const Camera& camera, const Mat4& world, float aspect) {
    const engine::CameraCheck check = engine::checkCamera(camera, world, aspect);
    CAPTURE(camera.fovYRadians);
    CAPTURE(camera.nearPlane);
    CAPTURE(camera.farPlane);
    CAPTURE(aspect);
    CHECK((check.fault == CameraFault::None));
}

}  // namespace

TEST_CASE("camera: a drawable Camera returns inverse(world) and its projection, bit for bit (task F.1.5, CF1)") {
    const Camera cam{};

    SUBCASE("identity world") {
        const engine::CameraCheck check = engine::checkCamera(cam, Mat4::identity(), CF_ASPECT);
        CHECK((check.fault == CameraFault::None));
        CHECK(check.view == engine::inverse(Mat4::identity()));
        CHECK(check.proj == engine::projectionMatrix(cam, CF_ASPECT));
    }

    SUBCASE("a translated and rotated world") {
        World w;
        const Entity e = w.create();
        const Transform t{Vec3{1.0F, 2.0F, 3.0F}, engine::fromAxisAngle(Vec3::unitY(), engine::radians(37.0F)),
                          Vec3::one()};
        REQUIRE(w.add<Transform>(e, t) != nullptr);
        const Mat4 world = engine::worldMatrix(w, e);

        const engine::CameraCheck check = engine::checkCamera(cam, world, CF_ASPECT);
        CHECK((check.fault == CameraFault::None));
        CHECK(check.view == engine::inverse(world));
        CHECK(check.view == engine::viewMatrix(w, e));
        CHECK(check.proj == engine::projectionMatrix(cam, CF_ASPECT));
        CHECK_FALSE(check.view == check.proj);
    }
}

TEST_CASE("camera: a field of view outside (0, pi) or not finite is refused as FieldOfView (task F.1.5, CF2)") {
    for (const float fov : {0.0F, -0.1F, std::numbers::pi_v<float>, 4.0F, CF_NAN, CF_INF, -CF_INF}) {
        Camera cam{};
        cam.fovYRadians = fov;
        expectRefused(cam, Mat4::identity(), CF_ASPECT, CameraFault::FieldOfView);
    }
    for (const float fov : {1e-3F, std::nextafter(std::numbers::pi_v<float>, 0.0F)}) {
        Camera cam{};
        cam.fovYRadians = fov;
        expectAccepted(cam, Mat4::identity(), CF_ASPECT);
    }
}

TEST_CASE("camera: a near plane that is not positive and finite is refused as NearPlane (task F.1.5, CF3)") {
    for (const float nearPlane : {0.0F, -0.0F, -1.0F, CF_NAN, CF_INF, -CF_INF}) {
        Camera cam{};
        cam.nearPlane = nearPlane;
        expectRefused(cam, Mat4::identity(), CF_ASPECT, CameraFault::NearPlane);
    }
    Camera cam{};
    cam.nearPlane = std::numeric_limits<float>::min();
    cam.farPlane = 1.0F;
    expectAccepted(cam, Mat4::identity(), CF_ASPECT);
}

TEST_CASE("camera: a far plane at or below near, or not finite, is refused as FarPlane (task F.1.5, CF4)") {
    const Camera base{};
    for (const float farPlane : {base.nearPlane, base.nearPlane * 0.5F, CF_NAN, CF_INF}) {
        Camera cam{};
        cam.farPlane = farPlane;
        expectRefused(cam, Mat4::identity(), CF_ASPECT, CameraFault::FarPlane);
    }
    Camera cam{};
    cam.farPlane = std::nextafter(cam.nearPlane, CF_INF);
    expectAccepted(cam, Mat4::identity(), CF_ASPECT);
}

TEST_CASE(
    "camera: an aspect that is not positive and finite, or is exactly FLT_EPSILON, is refused as Aspect "
    "(task F.1.5, CF5)") {
    const Camera cam{};
    constexpr float EPS = std::numeric_limits<float>::epsilon();
    for (const float aspect : {0.0F, -1.0F, CF_NAN, CF_INF, -CF_INF, EPS}) {
        expectRefused(cam, Mat4::identity(), aspect, CameraFault::Aspect);
    }
    for (const float aspect : {std::nextafter(EPS, 1.0F), 1e-3F}) {
        expectAccepted(cam, Mat4::identity(), aspect);
    }
}

TEST_CASE("camera: a non-finite or singular pose is refused as Pose (task F.1.5, CF6)") {
    const Camera cam{};

    Mat4 withNan = Mat4::identity();
    withNan.columns[3].x = CF_NAN;
    expectRefused(cam, withNan, CF_ASPECT, CameraFault::Pose);

    Mat4 withInf = Mat4::identity();
    withInf.columns[1].z = CF_INF;
    expectRefused(cam, withInf, CF_ASPECT, CameraFault::Pose);

    World w;
    const Entity parent = w.create();
    const Entity child = w.create();
    REQUIRE(w.add<Transform>(parent, Transform{Vec3::zero(), Quat::identity(), Vec3{0.0F, 1.0F, 1.0F}}) != nullptr);
    REQUIRE(w.add<Transform>(child, Transform{}) != nullptr);
    REQUIRE(w.setParent(child, parent));
    const Mat4 singular = engine::worldMatrix(w, child);
    // The world matrix is finite and only its inverse is not: the check has to look at the inverse.
    const engine::CameraCheck singularCheck = engine::checkCamera(cam, singular, CF_ASPECT);
    CHECK((singularCheck.fault == CameraFault::Pose));
    CHECK(singularCheck.view == Mat4::identity());
    CHECK(singularCheck.proj == Mat4::identity());

    World scaled;
    const Entity scaledParent = scaled.create();
    const Entity scaledChild = scaled.create();
    REQUIRE(scaled.add<Transform>(scaledParent,
                                  Transform{Vec3{1.0F, 0.0F, 0.0F}, engine::fromAxisAngle(Vec3::unitX(), 0.5F),
                                            Vec3{2.0F, 3.0F, 4.0F}}) != nullptr);
    REQUIRE(scaled.add<Transform>(scaledChild, Transform{}) != nullptr);
    REQUIRE(scaled.setParent(scaledChild, scaledParent));
    expectAccepted(cam, engine::worldMatrix(scaled, scaledChild), CF_ASPECT);
}

TEST_CASE("camera: a projection that overflows is refused as Projection (task F.1.5, CF7)") {
    {
        Camera cam{};
        cam.fovYRadians = 1e-40F;  // a denormal: positive and finite, so the field check passes
        expectRefused(cam, Mat4::identity(), CF_ASPECT, CameraFault::Projection);
    }
    {
        const Camera cam{};
        expectRefused(cam, Mat4::identity(), 1e-40F, CameraFault::Projection);
    }
    {
        Camera cam{};
        cam.nearPlane = 1e30F;
        cam.farPlane = 2e30F;
        expectRefused(cam, Mat4::identity(), CF_ASPECT, CameraFault::Projection);
    }
}

TEST_CASE("camera: the first refusal in a fixed order wins (task F.1.5, CF8)") {
    Mat4 badPose = Mat4::identity();
    badPose.columns[0].x = CF_NAN;

    Camera cam{};
    cam.fovYRadians = 0.0F;
    cam.nearPlane = -1.0F;
    cam.farPlane = -2.0F;
    expectRefused(cam, badPose, 0.0F, CameraFault::FieldOfView);

    cam.fovYRadians = engine::radians(60.0F);
    expectRefused(cam, badPose, 0.0F, CameraFault::NearPlane);

    cam.nearPlane = 0.1F;
    expectRefused(cam, badPose, 0.0F, CameraFault::FarPlane);

    cam.farPlane = 100.0F;
    expectRefused(cam, badPose, 0.0F, CameraFault::Aspect);

    expectRefused(cam, badPose, CF_ASPECT, CameraFault::Pose);
}

TEST_CASE("camera: every CameraFault has its own non-empty ASCII label (task F.1.5, CF9)") {
    constexpr std::array<CameraFault, 7> FAULTS{
        CameraFault::None,   CameraFault::FieldOfView, CameraFault::NearPlane, CameraFault::FarPlane,
        CameraFault::Aspect, CameraFault::Pose,        CameraFault::Projection};
    CHECK(engine::cameraFaultLabel(CameraFault::None) == std::string_view{"drawable"});
    for (std::size_t i = 0; i < FAULTS.size(); ++i) {
        const std::string_view label = engine::cameraFaultLabel(FAULTS[i]);
        CHECK_FALSE(label.empty());
        for (const char ch : label) {
            CHECK((static_cast<unsigned char>(ch) < 0x80U));
        }
        for (std::size_t j = i + 1; j < FAULTS.size(); ++j) {
            CHECK_FALSE(label == engine::cameraFaultLabel(FAULTS[j]));
        }
    }
}
