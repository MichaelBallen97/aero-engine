// tests/scene_render_test.cpp — task 1.4.1: buildRenderView (tier-0, always compiled, no GPU) plus a
// gated GPU draw-smoke section (tier-2, mirrors render_cube_test.cpp). aero_tests gains
// aero::scene_render on its link line — the only link-line change (AC-9).

#include <aero/core/log.hpp>
#include <aero/core/math.hpp>
#include <aero/render/render.hpp>
#include <aero/scene/scene.hpp>
#include <aero/scene_render/scene_renderer.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using engine::Camera;
using engine::DirectionalLight;
using engine::Entity;
using engine::Environment;
using engine::Mat3;
using engine::Mat4;
using engine::MeshRenderer;
using engine::PointLight;
using engine::Quat;
using engine::SpotLight;
using engine::Transform;
using engine::Vec3;
using engine::Vec4;
using engine::World;
using engine::render::AmbientMode;
using engine::render::BackgroundMode;
using engine::render::EnvironmentData;
using engine::render::MeshInstance;
using engine::render::PrimitiveId;
using engine::render::RenderView;
using engine::scene_render::buildRenderView;
using engine::scene_render::RenderViewScratch;
using engine::scene_render::resolveCameraView;
using engine::scene_render::ResolvedCameraView;

namespace {
constexpr engine::rhi::Extent2D VIEWPORT{1920U, 1080U};

// task E.2.4: field-for-field, with the field NAMED in the failure -- the :393 / :602 shape.
// DirectionalLightData has no operator== (lighting.hpp) and adding one for a test would be an engine
// API change made from the test tier.
void checkDirectionalEqual(const engine::render::DirectionalLightData& got,
                           const engine::render::DirectionalLightData& want) {
    CHECK(got.direction == want.direction);
    CHECK(got.color == want.color);
    CHECK(got.intensity == want.intensity);
    CHECK(got.castsShadows == want.castsShadows);
    CHECK(got.shadowBias == want.shadowBias);
    CHECK(got.shadowNormalBias == want.shadowNormalBias);
    CHECK(got.shadowDistance == want.shadowDistance);
}
}  // namespace

TEST_CASE("scene_render: buildRenderView picks the lowest-index camera (D5)") {
    World w;
    RenderViewScratch scratch;

    SUBCASE("one camera") {
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam, Transform{Vec3{1.0F, 2.0F, 3.0F}, Quat::identity(), Vec3::one()}) != nullptr);
        REQUIRE(w.add<Camera>(cam, Camera{}) != nullptr);

        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK(view.hasCamera);
        CHECK(view.cameraCount == 1);
        CHECK(engine::approxEquals(view.camera.eyePosition, Vec3{1.0F, 2.0F, 3.0F}));
        CHECK(engine::approxEquals(view.camera.view, engine::viewMatrix(w, cam)));
    }

    SUBCASE("two cameras: the lowest entity index wins") {
        const Entity camA = w.create();  // created first -> the lower index
        REQUIRE(w.add<Transform>(camA, Transform{Vec3{1.0F, 0.0F, 0.0F}, Quat::identity(), Vec3::one()}) != nullptr);
        REQUIRE(w.add<Camera>(camA, Camera{}) != nullptr);

        const Entity camB = w.create();
        REQUIRE(w.add<Transform>(camB, Transform{Vec3{9.0F, 9.0F, 9.0F}, Quat::identity(), Vec3::one()}) != nullptr);
        REQUIRE(w.add<Camera>(camB, Camera{}) != nullptr);

        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK(view.hasCamera);
        CHECK(view.cameraCount == 2);
        CHECK(engine::approxEquals(view.camera.eyePosition, Vec3{1.0F, 0.0F, 0.0F}));
    }

    SUBCASE("zero cameras: nothing to draw, but instances/diagnostics are still filled") {
        const Entity mesh = w.create();
        REQUIRE(w.add<Transform>(mesh) != nullptr);
        REQUIRE(w.add<MeshRenderer>(mesh) != nullptr);

        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK_FALSE(view.hasCamera);
        CHECK(view.cameraCount == 0);
        CHECK(view.instances.size() == 1);  // instances are resolved before the camera check
    }
}

TEST_CASE("scene_render: directional light direction resolves from the entity's -Z world axis (D6)") {
    World w;
    RenderViewScratch scratch;
    // Lights are resolved only once a camera exists (buildRenderView's own early-return path when
    // !hasCamera skips straight to returning — nothing would be drawn anyway); every light case below
    // needs one.
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    const Entity e = w.create();
    const Quat rotateXBy90 = engine::fromAxisAngle(Vec3::unitX(), engine::radians(90.0F));
    REQUIRE(w.add<Transform>(e, Transform{Vec3::zero(), rotateXBy90, Vec3::one()}) != nullptr);
    // task 3.6.2: NON-DEFAULT on all four, because the bridge's assignment is a brace-init and a
    // version that appended without naming the new fields would leave them at their DEFAULTS and
    // still compile. With defaults on both sides this case could not tell the difference.
    REQUIRE(w.add<DirectionalLight>(e, DirectionalLight{.color = Vec3{0.5F, 0.6F, 0.7F},
                                                        .intensity = 2.5F,
                                                        .castsShadows = false,
                                                        .shadowBias = 0.004F,
                                                        .shadowNormalBias = 0.07F,
                                                        .shadowDistance = 33.0F}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.directionalCount == 1);
    // Ground truth via the same primitive buildRenderView itself uses (transformDirection), proving the
    // WIRING (camera pick, normalization, color/intensity passthrough) rather than re-deriving trig.
    const Vec3 expectedDirection =
        engine::normalize(engine::transformDirection(engine::worldMatrix(w, e), Vec3{0.0F, 0.0F, -1.0F}));
    CHECK(engine::approxEquals(view.directional.direction, expectedDirection));
    CHECK(view.directional.color == Vec3{0.5F, 0.6F, 0.7F});
    CHECK(view.directional.intensity == 2.5F);
    // THE ONLY WITNESS ANYWHERE that buildRenderView mirrors the four shadow fields: the SF/SM
    // batteries live in a different TU and never call buildRenderView.
    CHECK_FALSE(view.directional.castsShadows);
    CHECK(view.directional.shadowBias == 0.004F);
    CHECK(view.directional.shadowNormalBias == 0.07F);
    CHECK(view.directional.shadowDistance == 33.0F);
}

TEST_CASE("scene_render: multiple DirectionalLights -> lowest entity index wins (D6)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    const Entity first = w.create();
    REQUIRE(w.add<Transform>(first) != nullptr);
    REQUIRE(w.add<DirectionalLight>(first, DirectionalLight{Vec3{1.0F, 0.0F, 0.0F}, 1.0F}) != nullptr);

    const Entity second = w.create();
    REQUIRE(w.add<Transform>(second) != nullptr);
    REQUIRE(w.add<DirectionalLight>(second, DirectionalLight{Vec3{0.0F, 1.0F, 0.0F}, 9.0F}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.directionalCount == 2);
    CHECK(view.directional.color == Vec3{1.0F, 0.0F, 0.0F});  // `first` (lowest index) wins
    CHECK(view.directional.intensity == 1.0F);
}

TEST_CASE("scene_render: point light position resolves from world translation (D6)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    const Entity e = w.create();
    REQUIRE(w.add<Transform>(e, Transform{Vec3{2.0F, 3.0F, 4.0F}, Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(w.add<PointLight>(e, PointLight{Vec3{0.9F, 0.8F, 0.7F}, 3.0F, 12.0F}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.points.size() == 1);
    CHECK(view.points[0].position == Vec3{2.0F, 3.0F, 4.0F});
    CHECK(view.points[0].color == Vec3{0.9F, 0.8F, 0.7F});
    CHECK(view.points[0].intensity == 3.0F);
    CHECK(view.points[0].range == 12.0F);
    CHECK_FALSE(view.pointsTruncated);
}

TEST_CASE("scene_render: more than MAX_POINT_LIGHTS truncates, WARN-latched by SceneRenderer (D6)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    for (int i = 0; i < 10; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(
                    e, Transform{Vec3{static_cast<float>(i), 0.0F, 0.0F}, Quat::identity(), Vec3::one()}) != nullptr);
        REQUIRE(w.add<PointLight>(e) != nullptr);
    }
    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.points.size() == engine::render::MAX_POINT_LIGHTS);
    CHECK(view.pointsTruncated);
}

TEST_CASE("scene_render: buildRenderView matrices (model/normalMatrix/mvp)") {
    World w;
    RenderViewScratch scratch;

    const Entity camEntity = w.create();
    REQUIRE(w.add<Transform>(camEntity, Transform{Vec3{0.0F, 0.0F, 5.0F}, Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(w.add<Camera>(camEntity, Camera{}) != nullptr);

    const Entity meshEntity = w.create();
    // Non-uniform scale: a plain toMat3(model) would get the normal matrix wrong here (D6/spec 3.7).
    const Transform meshTransform{Vec3{1.0F, 2.0F, 3.0F}, engine::fromAxisAngle(Vec3::unitY(), engine::radians(30.0F)),
                                  Vec3{2.0F, 1.0F, 0.5F}};
    REQUIRE(w.add<Transform>(meshEntity, meshTransform) != nullptr);
    REQUIRE(w.add<MeshRenderer>(meshEntity, MeshRenderer{0, Vec3{0.2F, 0.4F, 0.6F}}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.instances.size() == 1);
    const MeshInstance& instance = view.instances[0];

    const Mat4 expectedModel = engine::worldMatrix(w, meshEntity);
    CHECK(engine::approxEquals(instance.model, expectedModel));
    CHECK(instance.color == Vec3{0.2F, 0.4F, 0.6F});

    const Mat3 expectedNormal = engine::transpose(engine::inverse(engine::toMat3(expectedModel)));
    CHECK(engine::approxEquals(instance.normalMatrix.columns[0], engine::toVec4(expectedNormal.columns[0], 0.0F)));
    CHECK(engine::approxEquals(instance.normalMatrix.columns[1], engine::toVec4(expectedNormal.columns[1], 0.0F)));
    CHECK(engine::approxEquals(instance.normalMatrix.columns[2], engine::toVec4(expectedNormal.columns[2], 0.0F)));
    CHECK(instance.normalMatrix.columns[3] == Vec4{0.0F, 0.0F, 0.0F, 1.0F});

    REQUIRE(view.hasCamera);
    const Mat4 expectedView = engine::viewMatrix(w, camEntity);
    const float aspect = static_cast<float>(VIEWPORT.width) / static_cast<float>(VIEWPORT.height);
    const Mat4 expectedProj = engine::projectionMatrix(Camera{}, aspect);
    const Mat4 expectedMvp = expectedProj * expectedView * expectedModel;
    CHECK(engine::approxEquals(instance.mvp, expectedMvp));
}

TEST_CASE("scene_render: out-of-range MeshRenderer::primitive clamps to Cube (D3/AC-12)") {
    World w;
    RenderViewScratch scratch;
    const Entity e = w.create();
    REQUIRE(w.add<Transform>(e) != nullptr);
    REQUIRE(w.add<MeshRenderer>(e, MeshRenderer{99, Vec3::one()}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.instances.size() == 1);
    CHECK((view.instances[0].primitive == PrimitiveId::Cube));  // extra parens: PrimitiveId has no operator<<
}

TEST_CASE("scene_render: empty world, and a MeshRenderer without a Transform (AC-8)") {
    World w;
    RenderViewScratch scratch;

    SUBCASE("empty world: zero instances, no crash") {
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK(view.instances.empty());
        CHECK_FALSE(view.hasCamera);
    }

    SUBCASE("a MeshRenderer without a Transform is excluded — the query requires both") {
        const Entity e = w.create();
        REQUIRE(w.add<MeshRenderer>(e) != nullptr);
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK(view.instances.empty());
    }
}

// task 2.3.1: a distinctive override, deliberately NOT anything projectionMatrix would produce, so a
// "took the scene camera instead" bug cannot alias it.
namespace {
const engine::render::CameraView distinctiveOverride{engine::compose({.translation = {7.0F, 8.0F, 9.0F}}),
                                                     engine::perspective(engine::radians(35.0F), 2.5F, 0.25F, 750.0F),
                                                     Vec3{7.0F, 8.0F, 9.0F}};
}  // namespace

TEST_CASE("scene_render: cameraOverride replaces the camera entirely (task 2.3.1, AC-3)") {
    World w;
    RenderViewScratch scratch;
    // Zero Cameras -- the override is the ONLY camera this World ever sees.
    const Entity mesh = w.create();
    REQUIRE(w.add<Transform>(mesh) != nullptr);
    REQUIRE(w.add<MeshRenderer>(mesh) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT, &distinctiveOverride);
    CHECK(view.hasCamera);
    CHECK(view.cameraCount == 0);  // still informational: the scene walk found no Camera component
    CHECK(engine::approxEquals(view.camera.view, distinctiveOverride.view));
    CHECK(engine::approxEquals(view.camera.proj, distinctiveOverride.proj));
    CHECK(view.camera.eyePosition == distinctiveOverride.eyePosition);

    REQUIRE(view.instances.size() == 1);
    const Mat4 expectedMvp = distinctiveOverride.proj * distinctiveOverride.view * view.instances[0].model;
    CHECK(engine::approxEquals(view.instances[0].mvp, expectedMvp));
}

TEST_CASE("scene_render: cameraOverride wins over a present scene camera (task 2.3.1, AC-3)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam, Transform{Vec3{42.0F, 42.0F, 42.0F}, Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(w.add<Camera>(cam, Camera{}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT, &distinctiveOverride);
    CHECK(view.hasCamera);
    CHECK(view.cameraCount == 1);                                             // the scene camera is still counted...
    CHECK(engine::approxEquals(view.camera.view, distinctiveOverride.view));  // ...but the override's matrices win
    CHECK(engine::approxEquals(view.camera.proj, distinctiveOverride.proj));
    CHECK(view.camera.eyePosition == distinctiveOverride.eyePosition);
}

TEST_CASE("scene_render: a null override is byte-for-byte the pre-2.3.1 path (task 2.3.1, AC-2, INV-4)") {
    World w;
    RenderViewScratch scratch;
    for (int i = 0; i < 3; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<DirectionalLight>(e) != nullptr);
    }
    for (int i = 0; i < 9; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<PointLight>(e) != nullptr);
    }
    // Zero Cameras: the null-override arm must take the pre-2.3.1 early return, which skips the light
    // walk entirely (INV-4) -- this is what S7 (hoisting the light walk above the camera resolution)
    // reddens: without this exact case, that refactor passes every other test in the file.
    const RenderView view = buildRenderView(w, scratch, VIEWPORT, nullptr);
    CHECK_FALSE(view.hasCamera);
    CHECK(view.directionalCount == 0);
    CHECK_FALSE(view.pointsTruncated);
    CHECK(view.points.empty());
}

TEST_CASE("scene_render: lights are unaffected by an override (task 2.3.1, AC-4)") {
    World w;
    RenderViewScratch scratch;
    // A Camera IS present here so the null arm reaches the light walk too -- otherwise the two arms
    // would not be comparable (the null arm's own early return would skip it, per the case above).
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);
    for (int i = 0; i < 3; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<DirectionalLight>(e, DirectionalLight{Vec3{0.1F * static_cast<float>(i), 0.2F, 0.3F},
                                                            1.0F + static_cast<float>(i)}) != nullptr);
    }
    for (int i = 0; i < 9; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(
                    e, Transform{Vec3{static_cast<float>(i), 0.0F, 0.0F}, Quat::identity(), Vec3::one()}) != nullptr);
        REQUIRE(w.add<PointLight>(e) != nullptr);
    }

    const RenderView nullView = buildRenderView(w, scratch, VIEWPORT, nullptr);
    const RenderView overrideView = buildRenderView(w, scratch, VIEWPORT, &distinctiveOverride);

    CHECK(nullView.directionalCount == overrideView.directionalCount);
    CHECK(nullView.directional.color == overrideView.directional.color);
    CHECK(nullView.directional.intensity == overrideView.directional.intensity);
    CHECK(nullView.points.size() == overrideView.points.size());
    CHECK(nullView.pointsTruncated == overrideView.pointsTruncated);
}

TEST_CASE("scene_render: buildRenderView picks the lowest-index Environment and counts them all (task E.2.1)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    // Three entities, created in index order; the COMPONENTS are added in an order that is NOT index
    // order, so a walk that took "the first one seen" instead of "the lowest index" would pick envC.
    const Entity envA = w.create();
    const Entity envB = w.create();
    const Entity envC = w.create();
    REQUIRE(envA.index < envB.index);
    REQUIRE(envB.index < envC.index);
    REQUIRE(w.add<Environment>(envC, Environment{.skyColor = Vec3{0.30F, 0.31F, 0.32F}}) != nullptr);
    REQUIRE(w.add<Environment>(envA, Environment{.skyColor = Vec3{0.10F, 0.11F, 0.12F}}) != nullptr);
    REQUIRE(w.add<Environment>(envB, Environment{.skyColor = Vec3{0.20F, 0.21F, 0.22F}}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.environmentCount == 3);  // every instance is COUNTED, not just the winner
    CHECK(view.environment.skyColor == Vec3{0.10F, 0.11F, 0.12F});
    // Anti-vacuity: the two losers are demonstrably NOT what landed.
    CHECK_FALSE(view.environment.skyColor == Vec3{0.20F, 0.21F, 0.22F});
    CHECK_FALSE(view.environment.skyColor == Vec3{0.30F, 0.31F, 0.32F});
}

TEST_CASE("scene_render: no Environment leaves the render view's defaults untouched (task E.2.1)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.environmentCount == 0);
    CHECK(view.environment == EnvironmentData{});  // whole-struct: nothing was written at all
}

// THE CROSS-BOUNDARY WITNESS. engine::Environment and engine::render::EnvironmentData duplicate one
// set of eight defaults across a layer boundary NEITHER header can cross -- `render` never learns
// about `scene`, and `scene` never learns about `render` -- so this bridge case is the ONLY thing
// anywhere that catches the two sets drifting apart. FIELD BY FIELD, not by operator== alone, so a
// failure names the field that moved.
TEST_CASE("scene_render: a default Environment resolves field-for-field to a default EnvironmentData (task E.2.1)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);
    const Entity env = w.create();
    REQUIRE(w.add<Environment>(env, Environment{}) != nullptr);  // ALL DEFAULTS, spelled as such

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.environmentCount == 1);
    const EnvironmentData expected{};
    CHECK((view.environment.backgroundMode == expected.backgroundMode));
    CHECK(view.environment.skyColor == expected.skyColor);
    CHECK(view.environment.horizonColor == expected.horizonColor);
    CHECK(view.environment.groundColor == expected.groundColor);
    CHECK(view.environment.solidColor == expected.solidColor);
    CHECK((view.environment.ambientMode == expected.ambientMode));
    CHECK(view.environment.ambientColor == expected.ambientColor);
    CHECK(view.environment.ambientIntensity == expected.ambientIntensity);
}

TEST_CASE("scene_render: out-of-range Environment selectors clamp to their default modes (task E.2.1)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);
    const Entity env = w.create();
    auto* stored = w.add<Environment>(env, Environment{});
    REQUIRE(stored != nullptr);

    SUBCASE("out of range -> the default enumerator on both selectors") {
        stored->backgroundMode = 7U;
        stored->ambientMode = 300U;
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK((view.environment.backgroundMode == BackgroundMode::Sky));
        CHECK((view.environment.ambientMode == AmbientMode::Hemisphere));
    }

    // THE ANTI-VACUITY ARM: without it a clamp that always returned 0 would pass the arm above.
    SUBCASE("in range -> the value asked for") {
        stored->backgroundMode = 1U;
        stored->ambientMode = 1U;
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK((view.environment.backgroundMode == BackgroundMode::Solid));
        CHECK((view.environment.ambientMode == AmbientMode::Flat));
    }
}

TEST_CASE("scene_render: the 0-camera early return leaves the environment untouched (task E.2.1, INV-4)") {
    World w;
    RenderViewScratch scratch;
    for (int i = 0; i < 3; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Environment>(e, Environment{.skyColor = Vec3{1.0F, 0.0F, 0.0F}}) != nullptr);
    }

    SUBCASE("no camera, no override: the walk never runs") {
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK_FALSE(view.hasCamera);
        CHECK(view.environmentCount == 0);  // exactly as directionalCount stays 0 here
        CHECK(view.environment == EnvironmentData{});
    }

    SUBCASE("an override reaches the light block, so the walk runs normally") {
        const RenderView view = buildRenderView(w, scratch, VIEWPORT, &distinctiveOverride);
        CHECK(view.hasCamera);
        CHECK(view.environmentCount == 3);
        CHECK(view.environment.skyColor == Vec3{1.0F, 0.0F, 0.0F});
    }
}

// ---- task E.2.2: the SpotLight walk -------------------------------------------------------------
// Every case here adds the camera the light block needs: the walk sits AFTER the 0-camera early
// return, exactly as the point walk and the environment walk do.

TEST_CASE("scene_render: a SpotLight takes its position and its aim from the Transform (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    const Entity e = w.create();
    const Quat rotateXBy90 = engine::fromAxisAngle(Vec3::unitX(), engine::radians(90.0F));
    REQUIRE(w.add<Transform>(e, Transform{Vec3{2.0F, 3.0F, 4.0F}, rotateXBy90, Vec3::one()}) != nullptr);
    // NON-DEFAULT on all five, because the bridge's assignment is a brace-init and a version that
    // appended without naming the new fields would leave them at their defaults and still compile.
    REQUIRE(w.add<SpotLight>(e, SpotLight{.color = Vec3{0.5F, 0.6F, 0.7F},
                                          .intensity = 2.5F,
                                          .range = 33.0F,
                                          .innerConeRadians = 0.11F,
                                          .outerConeRadians = 0.22F}) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.spots.size() == 1);
    // EXACTLY: the translation column is COPIED out of the world matrix, never computed.
    CHECK(view.spots[0].position == Vec3{2.0F, 3.0F, 4.0F});
    // Ground truth via the same primitive buildRenderView itself uses, proving the WIRING...
    const Vec3 expectedDirection =
        engine::normalize(engine::transformDirection(engine::worldMatrix(w, e), Vec3{0.0F, 0.0F, -1.0F}));
    CHECK(engine::approxEquals(view.spots[0].direction, expectedDirection));
    // ...and the LITERAL, which is what says WHICH way the convention turns: a right-handed +90 deg
    // turn about X sends -Z to +Y (y' = y cos t - z sin t). MEASURED on this tree's own
    // fromAxisAngle: (0, 1, -5.96e-08).
    CHECK(engine::approxEquals(view.spots[0].direction, Vec3{0.0F, 1.0F, 0.0F}));
    CHECK(view.spots[0].color == Vec3{0.5F, 0.6F, 0.7F});
    CHECK(view.spots[0].intensity == 2.5F);
    CHECK(view.spots[0].range == 33.0F);
    CHECK(view.spots[0].innerConeRadians == 0.11F);
    CHECK(view.spots[0].outerConeRadians == 0.22F);
    CHECK_FALSE(view.spotsTruncated);
}

TEST_CASE("scene_render: a PARENTED SpotLight resolves in WORLD space (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    // Parent at (1, 2, 3) turned +90 deg about Y; child two units down its own -Z. R_y(90) maps
    // (0, 0, -2) to (-2, 0, 0), so the child lands at (-1, 2, 3), and it maps -Z to -X. The two
    // literals ARE the oracle -- a bridge reading the LOCAL translation would report (0, 0, -2).
    const Entity parent = w.create();
    REQUIRE(w.add<Transform>(
                parent, Transform{Vec3{1.0F, 2.0F, 3.0F}, engine::fromAxisAngle(Vec3::unitY(), engine::radians(90.0F)),
                                  Vec3::one()}) != nullptr);
    const Entity child = w.create();
    REQUIRE(w.add<Transform>(child, Transform{Vec3{0.0F, 0.0F, -2.0F}, Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(w.add<SpotLight>(child, SpotLight{}) != nullptr);
    REQUIRE(w.setParent(child, parent));

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.spots.size() == 1);
    CHECK(engine::approxEquals(view.spots[0].position, Vec3{-1.0F, 2.0F, 3.0F}));
    CHECK(engine::approxEquals(view.spots[0].direction, Vec3{-1.0F, 0.0F, 0.0F}));
}

TEST_CASE("scene_render: nine SpotLights truncate in iteration order, and the points do not (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    for (int i = 0; i < 9; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<SpotLight>(e, SpotLight{.intensity = static_cast<float>(i)}) != nullptr);
    }
    const Entity bulb = w.create();
    REQUIRE(w.add<Transform>(bulb) != nullptr);
    REQUIRE(w.add<PointLight>(bulb) != nullptr);

    // THE ORACLE IS THE WORLD'S OWN WALK, not a predicted literal: EnTT's storage order is NOT
    // creation order (measured -- it visits the nine above back to front), and this case is about the
    // BRIDGE'S CLAMP, not about EnTT's direction. Collecting the walk here and comparing element for
    // element says exactly "the FIRST EIGHT the walk visits, in that order", which is the contract,
    // and it catches a clamp that kept the LAST eight instead.
    std::vector<float> walkOrder;
    w.each<SpotLight>([&](Entity, SpotLight& sl) { walkOrder.push_back(sl.intensity); });
    REQUIRE(walkOrder.size() == 9);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.spots.size() == engine::render::MAX_SPOT_LIGHTS);
    for (std::size_t i = 0; i < view.spots.size(); ++i) {
        CAPTURE(i);
        CHECK(view.spots[i].intensity == walkOrder[i]);
    }
    // ...and the NINTH the walk visits is absent, which is what "dropped" means.
    CHECK(std::none_of(view.spots.begin(), view.spots.end(),
                       [&](const engine::render::SpotLightData& s) { return s.intensity == walkOrder[8]; }));
    CHECK(view.spotsTruncated);
    // THE INDEPENDENCE, one half of it: the spot walk must not touch the point budget.
    CHECK(view.points.size() == 1);
    CHECK_FALSE(view.pointsTruncated);
}

TEST_CASE("scene_render: nine PointLights and one SpotLight -- the reverse direction (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    for (int i = 0; i < 9; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<PointLight>(e) != nullptr);
    }
    const Entity lamp = w.create();
    REQUIRE(w.add<Transform>(lamp) != nullptr);
    REQUIRE(w.add<SpotLight>(lamp) != nullptr);

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.points.size() == engine::render::MAX_POINT_LIGHTS);
    CHECK(view.pointsTruncated);
    CHECK(view.spots.size() == 1);
    CHECK_FALSE(view.spotsTruncated);  // the other half of INV-7
}

// THE CROSS-BOUNDARY WITNESS. engine::SpotLight and engine::render::SpotLightData duplicate one set
// of five defaults across a layer boundary NEITHER header can cross -- `render` never learns about
// `scene`, and `scene` never learns about `render` -- so this bridge case is the ONLY thing anywhere
// that catches the two sets drifting apart. The expected side is a LITERAL SpotLightData{}, never a
// second buildRenderView on the same World: a test that reads both sides off the thing under test
// asserts nothing at all (E.1.2's GR8).
TEST_CASE("scene_render: a default SpotLight resolves field-for-field to a default SpotLightData (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);
    const Entity lamp = w.create();
    REQUIRE(w.add<Transform>(lamp) != nullptr);               // IDENTITY, so the resolved values are the defaults
    REQUIRE(w.add<SpotLight>(lamp, SpotLight{}) != nullptr);  // ALL DEFAULTS, spelled as such

    // The relocated PF12 arm: RenderViewScratch is engine::scene_render's, so it cannot be named
    // from a render-only TU.
    CHECK(RenderViewScratch{}.spots.empty());

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.spots.size() == 1);
    CHECK(scratch.spots.size() == 1);  // the span really does view the scratch
    const engine::render::SpotLightData expected{};
    CHECK(view.spots[0].position == expected.position);
    CHECK(engine::approxEquals(view.spots[0].direction, expected.direction, 1e-6F));
    CHECK(view.spots[0].color == expected.color);
    CHECK(view.spots[0].intensity == expected.intensity);
    CHECK(view.spots[0].range == expected.range);
    CHECK(view.spots[0].innerConeRadians == expected.innerConeRadians);
    CHECK(view.spots[0].outerConeRadians == expected.outerConeRadians);
    // ...and BY NUMBER, so a swap or a drift on EITHER side reddens with a readable value.
    CHECK(view.spots[0].intensity == 1.0F);
    CHECK(view.spots[0].range == 10.0F);
    CHECK(view.spots[0].innerConeRadians == engine::radians(20.0F));
    CHECK(view.spots[0].outerConeRadians == engine::radians(30.0F));
}

TEST_CASE("scene_render: a SpotLight with NO Transform sits at the origin pointing -Z (task E.2.2)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);
    // createEntity would ALWAYS add a Transform; world.create() does not, which is the whole point.
    const Entity lamp = w.create();
    REQUIRE(w.add<SpotLight>(lamp, SpotLight{}) != nullptr);
    REQUIRE_FALSE(w.has<Transform>(lamp));

    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    REQUIRE(view.spots.size() == 1);
    // EXACTLY, not approximately: worldMatrix's identity contribution makes the translation column
    // literally zero and normalize({0, 0, -1}) divides by 1.0F.
    CHECK(view.spots[0].position == Vec3{});
    CHECK(view.spots[0].direction == Vec3{0.0F, 0.0F, -1.0F});
}

TEST_CASE("scene_render: the 0-camera early return leaves the spots empty (task E.2.2, INV-4)") {
    World w;
    RenderViewScratch scratch;
    for (int i = 0; i < 9; ++i) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        REQUIRE(w.add<SpotLight>(e) != nullptr);
    }

    SUBCASE("no camera, no override: the walk never runs") {
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        CHECK_FALSE(view.hasCamera);
        CHECK(view.spots.empty());
        CHECK_FALSE(view.spotsTruncated);
    }

    SUBCASE("an override reaches the light block, so the walk runs normally") {
        const RenderView view = buildRenderView(w, scratch, VIEWPORT, &distinctiveOverride);
        CHECK(view.hasCamera);
        CHECK(view.spots.size() == engine::render::MAX_SPOT_LIGHTS);
        CHECK(view.spotsTruncated);
    }
}

TEST_CASE("scene_render: activeDirectionalLight is buildRenderView's own winner (task E.2.3)") {
    // THE SEAM, ASSERTED ACROSS IT rather than inside one side. render::RenderView is scene-free by
    // the golden rule and can never carry an Entity, so the editor's "which directional light did the
    // bridge ignore?" had no answer that was not a SECOND resolution -- and a second walk with a
    // different iteration mechanism is exactly how buildSelectionMaskSet's D11 says a tie-break
    // drifts. buildRenderView calls this function, so the two agree BY CONSTRUCTION; this is the arm
    // that reddens if either walk ever changes its tie-break alone.
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    // THREE lights with DISTINCT colour and intensity, created in a SHUFFLED order relative to the
    // one the tie-break picks, so "the winner's own values reached the view" is a claim about the
    // rule and not about creation order.
    const auto seedDirectional = [&w](Vec3 color, float intensity) {
        const Entity e = w.create();
        REQUIRE(w.add<Transform>(e) != nullptr);
        const DirectionalLight light{.color = color, .intensity = intensity};
        REQUIRE(w.add<DirectionalLight>(e, light) != nullptr);
        return e;
    };
    const Entity first = seedDirectional(Vec3{0.9F, 0.1F, 0.2F}, 3.0F);
    const Entity second = seedDirectional(Vec3{0.1F, 0.8F, 0.3F}, 5.0F);
    const Entity third = seedDirectional(Vec3{0.2F, 0.3F, 0.7F}, 7.0F);

    const Entity active = engine::scene_render::activeDirectionalLight(w);
    REQUIRE(active.valid());
    CHECK(active == first);  // lowest entity index (D6), whatever order the store walks in

    const DirectionalLight* winner = w.get<DirectionalLight>(active);
    REQUIRE(winner != nullptr);
    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK(view.directional.color == winner->color);
    CHECK(view.directional.intensity == winner->intensity);
    // ...and the diagnostic still counts EVERY light rather than describing the winner.
    CHECK(view.directionalCount == 3);

    SUBCASE("anti-vacuity: the two lights the bridge ignored have DIFFERENT values") {
        // Without this the assertions above would hold on a world whose three lights are identical,
        // which would say nothing about which one won.
        const DirectionalLight* secondLight = w.get<DirectionalLight>(second);
        const DirectionalLight* thirdLight = w.get<DirectionalLight>(third);
        REQUIRE(secondLight != nullptr);
        REQUIRE(thirdLight != nullptr);
        CHECK_FALSE(view.directional.intensity == secondLight->intensity);
        CHECK_FALSE(view.directional.intensity == thirdLight->intensity);
    }
}

TEST_CASE("scene_render: activeDirectionalLight is invalid with no directional light (task E.2.3)") {
    // An INVALID handle means "the scene has none", which is what lets the editor's tint table mute
    // NOTHING rather than everything when the caller forgot to resolve it.
    SUBCASE("an empty world") {
        World w;
        CHECK_FALSE(engine::scene_render::activeDirectionalLight(w).valid());
    }

    SUBCASE("a world with every other light kind, and a camera") {
        World w;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        const Entity point = w.create();
        REQUIRE(w.add<Transform>(point) != nullptr);
        REQUIRE(w.add<PointLight>(point) != nullptr);
        const Entity spot = w.create();
        REQUIRE(w.add<Transform>(spot) != nullptr);
        REQUIRE(w.add<SpotLight>(spot) != nullptr);
        CHECK_FALSE(engine::scene_render::activeDirectionalLight(w).valid());

        // ...and adding ONE directional light makes it valid, so the arm above is a statement about
        // the absence rather than about a resolver that always answers invalid.
        const Entity directional = w.create();
        REQUIRE(w.add<Transform>(directional) != nullptr);
        REQUIRE(w.add<DirectionalLight>(directional) != nullptr);
        const Entity active = engine::scene_render::activeDirectionalLight(w);
        CHECK(active.valid());
        CHECK(active == directional);
    }
}

TEST_CASE("scene_render: resolveDirectionalLight IS buildRenderView's sun, direction included (task E.2.4)") {
    // THE NOVELTY HERE IS THE TIE, NOT THE DIRECTION. The case at the top of this file ("directional
    // light direction resolves from the entity's -Z world axis (D6)") already asserts buildRenderView's
    // own direction on a non-identity Transform; what nothing asserted before this task is that
    // resolveDirectionalLight's answer IS the answer buildRenderView writes.
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    // THREE lights, created in index order, with their COMPONENTS added in an order that is NOT index
    // order -- so a resolver that took "the first one seen" would pick the last-created one. Distinct
    // colours, distinct intensities AND distinct rotations, so the two directions that lose are
    // different from the winner's and from each other.
    const Entity first = w.create();
    const Entity second = w.create();
    const Entity third = w.create();
    REQUIRE(first.index < second.index);
    REQUIRE(second.index < third.index);
    const Quat rotateXByMinus50 = engine::fromAxisAngle(Vec3::unitX(), engine::radians(-50.0F));
    const Quat rotateYBy90 = engine::fromAxisAngle(Vec3::unitY(), engine::radians(90.0F));
    REQUIRE(w.add<Transform>(third, Transform{Vec3::zero(), Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(w.add<DirectionalLight>(third, DirectionalLight{.color = Vec3{0.2F, 0.3F, 0.7F}, .intensity = 7.0F}) !=
            nullptr);
    REQUIRE(w.add<Transform>(first, Transform{Vec3::zero(), rotateXByMinus50, Vec3::one()}) != nullptr);
    REQUIRE(w.add<DirectionalLight>(first, DirectionalLight{.color = Vec3{0.9F, 0.1F, 0.2F},
                                                            .intensity = 3.0F,
                                                            .castsShadows = false,
                                                            .shadowBias = 0.004F,
                                                            .shadowNormalBias = 0.07F,
                                                            .shadowDistance = 33.0F}) != nullptr);
    REQUIRE(w.add<Transform>(second, Transform{Vec3::zero(), rotateYBy90, Vec3::one()}) != nullptr);
    REQUIRE(w.add<DirectionalLight>(second, DirectionalLight{.color = Vec3{0.1F, 0.8F, 0.3F}, .intensity = 5.0F}) !=
            nullptr);

    const engine::scene_render::ResolvedDirectionalLight resolved = engine::scene_render::resolveDirectionalLight(w);
    CHECK(resolved.entity == first);  // lowest entity index (D6), whatever order the store walks in
    CHECK(resolved.count == 3);       // every light COUNTED, not just the winner

    SUBCASE("the WIRING arm: buildRenderView reads the resolver") {
        // After the extraction both sides are ONE computation, so this asserts that buildRenderView
        // reads the resolver -- the wiring -- and says NOTHING about the arithmetic. The oracle arm
        // below is what says the arithmetic is right. (E.1.2's GR8 lesson, stated where it applies
        // rather than tripped over.)
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        checkDirectionalEqual(resolved.data, view.directional);
        CHECK(view.directionalCount == resolved.count);
    }

    SUBCASE("the ORACLE arm: the direction is the entity's -Z world axis, independently derived") {
        const Vec3 expected =
            engine::normalize(engine::transformDirection(engine::worldMatrix(w, first), Vec3{0.0F, 0.0F, -1.0F}));
        CHECK(engine::approxEquals(resolved.data.direction, expected, 1e-6F));
        // Anti-vacuity, three ways. Without these a resolver that returned the DEFAULT direction on
        // an identity-rotated seed would satisfy both arms.
        CHECK_FALSE(engine::approxEquals(resolved.data.direction, Vec3{0.0F, 0.0F, -1.0F}, 1e-4F));
        const Vec3 secondDirection =
            engine::normalize(engine::transformDirection(engine::worldMatrix(w, second), Vec3{0.0F, 0.0F, -1.0F}));
        const Vec3 thirdDirection =
            engine::normalize(engine::transformDirection(engine::worldMatrix(w, third), Vec3{0.0F, 0.0F, -1.0F}));
        CHECK_FALSE(engine::approxEquals(resolved.data.direction, secondDirection, 1e-4F));
        CHECK_FALSE(engine::approxEquals(resolved.data.direction, thirdDirection, 1e-4F));
    }

    SUBCASE("the winner's own colour, intensity and four shadow fields land") {
        const DirectionalLight* winner = w.get<DirectionalLight>(first);
        REQUIRE(winner != nullptr);
        CHECK(resolved.data.color == winner->color);
        CHECK(resolved.data.intensity == winner->intensity);
        CHECK(resolved.data.castsShadows == winner->castsShadows);
        CHECK(resolved.data.shadowBias == winner->shadowBias);
        CHECK(resolved.data.shadowNormalBias == winner->shadowNormalBias);
        CHECK(resolved.data.shadowDistance == winner->shadowDistance);
        // Anti-vacuity: the two losers carry different intensities, so "the winner's own values
        // landed" is a claim about the tie-break rather than about three identical lights.
        CHECK_FALSE(resolved.data.intensity == 5.0F);
        CHECK_FALSE(resolved.data.intensity == 7.0F);
    }
}

TEST_CASE("scene_render: resolveDirectionalLight with no sun encodes 'none' exactly as the view does (task E.2.4)") {
    SUBCASE("an empty world") {
        World w;
        const engine::scene_render::ResolvedDirectionalLight resolved =
            engine::scene_render::resolveDirectionalLight(w);
        CHECK_FALSE(resolved.entity.valid());
        CHECK(resolved.count == 0);
        // The "none" encoding, spelled out: intensity 0 is what the shader reads as "no sun".
        checkDirectionalEqual(resolved.data, engine::render::DirectionalLightData{});
        CHECK(resolved.data.intensity == 0.0F);
    }

    SUBCASE("a camera, a PointLight and a SpotLight, and no directional at all") {
        World w;
        RenderViewScratch scratch;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        const Entity point = w.create();
        REQUIRE(w.add<Transform>(point) != nullptr);
        REQUIRE(w.add<PointLight>(point) != nullptr);
        const Entity spot = w.create();
        REQUIRE(w.add<Transform>(spot) != nullptr);
        REQUIRE(w.add<SpotLight>(spot) != nullptr);

        const engine::scene_render::ResolvedDirectionalLight resolved =
            engine::scene_render::resolveDirectionalLight(w);
        CHECK_FALSE(resolved.entity.valid());
        CHECK(resolved.count == 0);
        checkDirectionalEqual(resolved.data, engine::render::DirectionalLightData{});
        // THE TWO "NONE" ENCODINGS ARE ONE ENCODING: the view's own default and the resolver's.
        const RenderView view = buildRenderView(w, scratch, VIEWPORT);
        checkDirectionalEqual(view.directional, engine::render::DirectionalLightData{});
        checkDirectionalEqual(resolved.data, view.directional);

        // ...and adding ONE DirectionalLight flips all three, without which an implementation that
        // always returned the default would pass every line above.
        const Entity sun = w.create();
        REQUIRE(w.add<Transform>(sun) != nullptr);
        REQUIRE(w.add<DirectionalLight>(sun, DirectionalLight{.intensity = 2.0F}) != nullptr);
        const engine::scene_render::ResolvedDirectionalLight lit = engine::scene_render::resolveDirectionalLight(w);
        CHECK(lit.entity.valid());
        CHECK(lit.count == 1);
        CHECK(lit.data.intensity != 0.0F);
    }
}

TEST_CASE("scene_render: resolveEnvironment IS buildRenderView's environment (task E.2.4)") {
    World w;
    RenderViewScratch scratch;
    const Entity cam = w.create();
    REQUIRE(w.add<Transform>(cam) != nullptr);
    REQUIRE(w.add<Camera>(cam) != nullptr);

    // Three entities in index order with their COMPONENTS added out of index order, the LOWEST index
    // carrying OUT-OF-RANGE selectors, so both the tie-break and both clamps are exercised at once.
    const Entity envA = w.create();
    const Entity envB = w.create();
    const Entity envC = w.create();
    REQUIRE(envA.index < envB.index);
    REQUIRE(envB.index < envC.index);
    const Environment outOfRange{.backgroundMode = 7U, .skyColor = Vec3{0.10F, 0.11F, 0.12F}, .ambientMode = 300U};
    REQUIRE(w.add<Environment>(envC, Environment{.skyColor = Vec3{0.30F, 0.31F, 0.32F}}) != nullptr);
    REQUIRE(w.add<Environment>(envA, outOfRange) != nullptr);
    REQUIRE(w.add<Environment>(envB, Environment{.skyColor = Vec3{0.20F, 0.21F, 0.22F}}) != nullptr);

    const engine::scene_render::ResolvedEnvironment resolved = engine::scene_render::resolveEnvironment(w);
    CHECK(resolved.entity == envA);
    CHECK(resolved.count == 3);
    // Field for field against the bridge's own answer -- the :393 shape, with the two enum
    // comparisons in DOUBLE parentheses.
    const RenderView view = buildRenderView(w, scratch, VIEWPORT);
    CHECK((resolved.data.backgroundMode == view.environment.backgroundMode));
    CHECK(resolved.data.skyColor == view.environment.skyColor);
    CHECK(resolved.data.horizonColor == view.environment.horizonColor);
    CHECK(resolved.data.groundColor == view.environment.groundColor);
    CHECK(resolved.data.solidColor == view.environment.solidColor);
    CHECK((resolved.data.ambientMode == view.environment.ambientMode));
    CHECK(resolved.data.ambientColor == view.environment.ambientColor);
    CHECK(resolved.data.ambientIntensity == view.environment.ambientIntensity);
    CHECK(view.environmentCount == resolved.count);
    // Both out-of-range selectors CLAMP to their defaults (the clampPrimitive rule).
    CHECK((resolved.data.backgroundMode == BackgroundMode::Sky));
    CHECK((resolved.data.ambientMode == AmbientMode::Hemisphere));
    CHECK(resolved.data.skyColor == Vec3{0.10F, 0.11F, 0.12F});

    SUBCASE("in-range selectors are NOT clamped away") {
        // The anti-vacuity arm: without it a clamp that returned the default for EVERY input passes.
        World inRange;
        const Entity env = inRange.create();
        REQUIRE(inRange.add<Environment>(env, Environment{.backgroundMode = 1U, .ambientMode = 1U}) != nullptr);
        const engine::scene_render::ResolvedEnvironment solid = engine::scene_render::resolveEnvironment(inRange);
        CHECK((solid.data.backgroundMode == BackgroundMode::Solid));
        CHECK((solid.data.ambientMode == AmbientMode::Flat));
    }

    SUBCASE("no Environment at all: 'none' is the render view's own default") {
        World empty;
        const engine::scene_render::ResolvedEnvironment none = engine::scene_render::resolveEnvironment(empty);
        CHECK_FALSE(none.entity.valid());
        CHECK(none.count == 0);
        // Field for field for the readable failure, matching :393, even though EnvironmentData does
        // carry a defaulted operator==.
        const EnvironmentData want{};
        CHECK((none.data.backgroundMode == want.backgroundMode));
        CHECK(none.data.skyColor == want.skyColor);
        CHECK(none.data.horizonColor == want.horizonColor);
        CHECK(none.data.groundColor == want.groundColor);
        CHECK(none.data.solidColor == want.solidColor);
        CHECK((none.data.ambientMode == want.ambientMode));
        CHECK(none.data.ambientColor == want.ambientColor);
        CHECK(none.data.ambientIntensity == want.ambientIntensity);
    }
}

#if AERO_SHADER_TOOLS_ENABLED

    #include <aero/core/log.hpp>
    #include <aero/core/vfs.hpp>
    #include <aero/platform/platform.hpp>
    #include <aero/rhi/rhi.hpp>

    #include "rhi_test_support.hpp"

    // <ostream> is load-bearing on MSVC for string_view/enum CHECKs (see render_cube_test.cpp's note).
    // <algorithm> and <vector> are NOT repeated here: task E.2.2's tier-0 truncation case needs both
    // unconditionally, so they are included at the top of the file.
    #include <memory>
    #include <optional>
    #include <ostream>
    #include <string>
    #include <string_view>
    #include <utility>

TEST_CASE("scene_render: GPU draw smoke — SceneRenderer draws a world for >=3 frames incl. a resize (AC-9)") {
    engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto window = ctx.createWindow({.title = "aero scene-render test", .width = 320, .height = 180});
    if (!window.has_value()) {
        AERO_SKIP_OR_FAIL("no real window available");
    }
    auto renderer = engine::render::Renderer::create(*device, *window, {.depth = true});
    REQUIRE(renderer.has_value());

    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));  // shared define (CORRECTION 1)
    auto sceneRenderer =
        engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
    REQUIRE(sceneRenderer.has_value());

    // An in-code World: a camera looking toward the origin, a cube + a sphere either side of it, a
    // directional light, and a point light — every consumer of the shading model, drawn together.
    World world;
    const Entity camEntity = world.create();
    REQUIRE(world.add<Transform>(camEntity, Transform{Vec3{0.0F, 1.5F, 4.0F}, Quat::identity(), Vec3::one()}) !=
            nullptr);
    REQUIRE(world.add<Camera>(camEntity, Camera{}) != nullptr);

    const Entity cubeEntity = world.create();
    REQUIRE(world.add<Transform>(cubeEntity, Transform{Vec3{-1.0F, 0.0F, 0.0F}, Quat::identity(), Vec3::one()}) !=
            nullptr);
    REQUIRE(world.add<MeshRenderer>(cubeEntity, MeshRenderer{static_cast<std::uint32_t>(PrimitiveId::Cube),
                                                             Vec3{0.85F, 0.30F, 0.30F}}) != nullptr);

    const Entity sphereEntity = world.create();
    REQUIRE(world.add<Transform>(sphereEntity, Transform{Vec3{1.0F, 0.0F, 0.0F}, Quat::identity(), Vec3::one()}) !=
            nullptr);
    REQUIRE(world.add<MeshRenderer>(sphereEntity, MeshRenderer{static_cast<std::uint32_t>(PrimitiveId::Sphere),
                                                               Vec3{0.30F, 0.80F, 0.30F}}) != nullptr);

    const Entity dirEntity = world.create();
    REQUIRE(world.add<Transform>(dirEntity,
                                 Transform{Vec3::zero(), engine::fromAxisAngle(Vec3::unitX(), engine::radians(45.0F)),
                                           Vec3::one()}) != nullptr);
    REQUIRE(world.add<DirectionalLight>(dirEntity, DirectionalLight{Vec3::one(), 1.0F}) != nullptr);

    const Entity pointEntity = world.create();
    REQUIRE(world.add<Transform>(pointEntity, Transform{Vec3{0.0F, 2.0F, 2.0F}, Quat::identity(), Vec3::one()}) !=
            nullptr);
    REQUIRE(world.add<PointLight>(pointEntity, PointLight{Vec3{1.0F, 0.6F, 0.2F}, 3.0F, 8.0F}) != nullptr);

    const engine::rhi::Color sky{0.05F, 0.07F, 0.10F, 1.0F};
    for (int i = 0; i < 3; ++i) {
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(world, *f);
        CHECK(renderer->endFrame(std::move(*f)));
    }

    // Exercise the resize path (render_cube_test.cpp's C-4 pattern): the depth target and the scene's
    // projection aspect both must survive a live extent change.
    window->setSize(640, 360);
    ctx.newFrame();
    engine::platform::Event ev;
    while (ctx.pollEvent(ev)) {
    }
    if (std::optional<engine::render::Frame> f = renderer->beginFrame(sky)) {
        sceneRenderer->render(world, *f);
        CHECK(renderer->endFrame(std::move(*f)));
    }
}

namespace {
// task 2.3.1: captures every WARN+ record for the WARN-suppression case below (F30 -- no editor type
// is needed, aero_tests already links aero::core directly).
struct WarnCapture {
    std::vector<std::string> messages;
};

[[nodiscard]] bool contains(const std::vector<std::string>& messages, std::string_view needle) {
    return std::any_of(messages.begin(), messages.end(),
                       [&](const std::string& m) { return m.find(needle) != std::string::npos; });
}

// task E.2.1: the INVERSE of render_sky_test.cpp's SingleShaderPrefixBackend -- it admits every
// cooked shader EXCEPT the ones under one prefix. That asymmetry is the whole case: the
// ForwardRenderer must SUCCEED and the SkyPass must then FAIL, which is the only route a caller has
// to SkyPass::create's half-loaded path through SceneRenderer.
class ExcludingPrefixBackend final : public engine::FileSystemBackend {
public:
    ExcludingPrefixBackend(std::string_view rootDirectory, std::string_view refusedPrefix)
        : inner(rootDirectory), prefix(refusedPrefix) {}

    [[nodiscard]] bool exists(std::string_view relPath) const override {
        return admits(relPath) && inner.exists(relPath);
    }
    [[nodiscard]] std::optional<std::uint64_t> fileSize(std::string_view relPath) const override {
        return admits(relPath) ? inner.fileSize(relPath) : std::nullopt;
    }
    [[nodiscard]] std::optional<engine::ByteBuffer> readFile(std::string_view relPath) const override {
        return admits(relPath) ? inner.readFile(relPath) : std::nullopt;
    }

private:
    [[nodiscard]] bool admits(std::string_view relPath) const { return !relPath.starts_with(prefix); }

    engine::DirectoryBackend inner;
    std::string prefix;
};

// RAII, so a REQUIRE-failure mid-case cannot leak the callback into a later TEST_CASE (the
// QuietTraceLogging precedent, imgui_layer_test.cpp).
struct WarnCaptureScope {
    explicit WarnCaptureScope(WarnCapture& capture) {
        engine::initLogging(engine::LogConfig{.level = engine::LogLevel::Trace, .console = false});
        engine::setLogCallback([&capture](const engine::LogRecord& r) {
            if (r.level >= engine::LogLevel::Warn) {
                capture.messages.emplace_back(r.message);
            }
        });
    }
    ~WarnCaptureScope() {
        engine::setLogCallback({});
        engine::initLogging();
    }
    WarnCaptureScope(const WarnCaptureScope&) = delete;
    WarnCaptureScope& operator=(const WarnCaptureScope&) = delete;
    WarnCaptureScope(WarnCaptureScope&&) = delete;
    WarnCaptureScope& operator=(WarnCaptureScope&&) = delete;
};
}  // namespace

TEST_CASE("scene_render: cameraOverride suppresses the two CAMERA WARNs; light WARNs unaffected (task 2.3.1, AC-4)") {
    engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto window = ctx.createWindow({.title = "aero scene-render warn test", .width = 320, .height = 180});
    if (!window.has_value()) {
        AERO_SKIP_OR_FAIL("no real window available");
    }
    auto renderer = engine::render::Renderer::create(*device, *window, {.depth = true});
    REQUIRE(renderer.has_value());

    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));

    WarnCapture cap;
    const WarnCaptureScope logScope(cap);

    const engine::rhi::Color sky{0.05F, 0.07F, 0.10F, 1.0F};
    const engine::render::CameraView cameraView{engine::Mat4::identity(),
                                                engine::perspective(engine::radians(60.0F), 16.0F / 9.0F, 0.1F, 100.0F),
                                                Vec3::zero()};

    // Arm a: 0 Cameras, render WITH the override -> no "no Camera in world" message.
    {
        World w;
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f, &cameraView);
        CHECK(renderer->endFrame(std::move(*f)));
        CHECK_FALSE(contains(cap.messages, "no Camera in world"));
    }

    // Arm b: 0 Cameras, render WITHOUT the override -> exactly one "no Camera in world" message.
    cap.messages.clear();
    {
        World w;
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f);
        CHECK(renderer->endFrame(std::move(*f)));
        const std::string expected = "SceneRenderer: no Camera in world; nothing rendered";
        const auto warnCount = std::count(cap.messages.begin(), cap.messages.end(), expected);
        CHECK(warnCount == 1);
    }

    // Arm c: 3 Cameras, render WITH the override -> no "multiple Cameras" message.
    cap.messages.clear();
    {
        World w;
        for (int i = 0; i < 3; ++i) {
            const Entity e = w.create();
            REQUIRE(w.add<Transform>(e) != nullptr);
            REQUIRE(w.add<Camera>(e) != nullptr);
        }
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f, &cameraView);
        CHECK(renderer->endFrame(std::move(*f)));
        CHECK_FALSE(contains(cap.messages, "multiple Cameras"));
    }

    // Arm d: 3 DirectionalLights (+1 Camera), render WITH the override -> the directional WARN STILL
    // fires -- an override suppresses ONLY the two camera WARNs (D3).
    cap.messages.clear();
    {
        World w;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        for (int i = 0; i < 3; ++i) {
            const Entity e = w.create();
            REQUIRE(w.add<Transform>(e) != nullptr);
            REQUIRE(w.add<DirectionalLight>(e) != nullptr);
        }
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f, &cameraView);
        CHECK(renderer->endFrame(std::move(*f)));
        CHECK(contains(cap.messages, "multiple DirectionalLights"));
    }
}

TEST_CASE("scene_render: the multiple-Environment WARN latches once, and one Environment is silent (task E.2.1)") {
    engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto window = ctx.createWindow({.title = "aero scene-render env test", .width = 320, .height = 180});
    if (!window.has_value()) {
        AERO_SKIP_OR_FAIL("no real window available");
    }
    auto renderer = engine::render::Renderer::create(*device, *window, {.depth = true});
    REQUIRE(renderer.has_value());

    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));

    WarnCapture cap;
    const WarnCaptureScope logScope(cap);

    const engine::rhi::Color sky{0.05F, 0.07F, 0.10F, 1.0F};
    const std::string expected = "SceneRenderer: multiple Environments; using lowest entity index";

    // Arm a: TWO Environments, THREE renders -> exactly ONE message. Latched per SceneRenderer
    // lifetime, never per frame -- the AC-4 case's shape.
    {
        World w;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        for (int i = 0; i < 2; ++i) {
            REQUIRE(w.add<Environment>(w.create()) != nullptr);
        }
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        for (int frameIndex = 0; frameIndex < 3; ++frameIndex) {
            std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
            REQUIRE(f.has_value());
            sceneRenderer->render(w, *f);
            CHECK(renderer->endFrame(std::move(*f)));
        }
        CHECK(std::count(cap.messages.begin(), cap.messages.end(), expected) == 1);
    }

    // Arm b: ONE Environment -> nothing at all. Zero is NOT a diagnostic either, and the case above
    // would pass a renderer that warned on every count, so this arm is what makes it a claim.
    cap.messages.clear();
    {
        World w;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        REQUIRE(w.add<Environment>(w.create()) != nullptr);
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f);
        CHECK(renderer->endFrame(std::move(*f)));
        CHECK_FALSE(contains(cap.messages, "multiple Environments"));
    }

    // Arm c: ZERO Environments -> still nothing. The absence of a component is the ordinary state of
    // every scene authored before this task and must stay silent.
    cap.messages.clear();
    {
        World w;
        const Entity cam = w.create();
        REQUIRE(w.add<Transform>(cam) != nullptr);
        REQUIRE(w.add<Camera>(cam) != nullptr);
        auto sceneRenderer =
            engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
        REQUIRE(sceneRenderer.has_value());
        std::optional<engine::render::Frame> f = renderer->beginFrame(sky);
        REQUIRE(f.has_value());
        sceneRenderer->render(w, *f);
        CHECK(renderer->endFrame(std::move(*f)));
        CHECK_FALSE(contains(cap.messages, "Environment"));
    }
}

TEST_CASE("scene_render: SceneRenderer::create fails on a non-depth Renderer (D11/AC-12)") {
    engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto window = ctx.createWindow({.title = "aero scene-render test", .width = 320, .height = 180});
    if (!window.has_value()) {
        AERO_SKIP_OR_FAIL("no real window available");
    }
    auto renderer = engine::render::Renderer::create(*device, *window, {.depth = false});
    REQUIRE(renderer.has_value());
    CHECK((renderer->depthFormat() ==
           engine::rhi::TextureFormat::Invalid));  // extra parens: no operator<< (rhi_types_test.cpp precedent)

    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));
    auto sceneRenderer =
        engine::scene_render::SceneRenderer::create(*device, vfs, renderer->colorFormat(), renderer->depthFormat());
    CHECK_FALSE(sceneRenderer.has_value());
}

TEST_CASE(
    "scene_render: SceneRenderer::create fails when the sky's shaders are missing, and leaks "
    "nothing (task E.2.1)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(
        *device, {64, 64}, {.colorFormat = engine::rhi::TextureFormat::RGBA16Float, .depth = true, .quantum = 1});
    if (!target.has_value()) {
        AERO_SKIP_OR_FAIL("no RGBA16Float color target available");
    }

    WarnCapture cap;
    {
        const WarnCaptureScope scope{cap};
        {
            // EVERY engine shader except sky.frag. The ForwardRenderer therefore succeeds and the
            // SkyPass then fails -- and it is that ORDER which makes the leak arm meaningful: a
            // FULLY built ForwardRenderer is destroyed through its own destructor on the way out.
            engine::VirtualFileSystem partialVfs;
            partialVfs.mount(std::make_unique<ExcludingPrefixBackend>(AERO_SHADERS_DIR, "sky.frag"));
            CHECK(partialVfs.exists("res://scene.vert.json"));  // the ForwardRenderer's half resolves
            CHECK(partialVfs.exists("res://sky.vert.json"));    // ...and so does the sky's VERTEX half
            CHECK_FALSE(partialVfs.exists("res://sky.frag.json"));
            CHECK_FALSE(engine::scene_render::SceneRenderer::create(*device, partialVfs, target->colorFormat(),
                                                                    target->depthFormat())
                            .has_value());
        }
        // The target holds a Device* and must die FIRST; then ~Device is what would report a leak.
        target.reset();
        device.reset();
    }
    // ~Device RELEASES a leaked shader or pipeline (so ASan sees no process leak) and merely WARNs
    // about it, which is why this claim can only be read off the log.
    CHECK_FALSE(contains(cap.messages, "leaked"));
    // ANTI-VACUITY: the capture is live at all. ~Device is silent on a clean teardown, so this asserts
    // the CALLBACK ran rather than that a particular line appeared -- the refused create() above logs
    // its own ERROR through the same sink.
    CHECK_FALSE(cap.messages.empty());
}

TEST_CASE(
    "scene_render: render() issues exactly one sky draw per call, and none without a camera "
    "(task E.2.1)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(
        *device, {64, 64}, {.colorFormat = engine::rhi::TextureFormat::RGBA16Float, .depth = true, .quantum = 1});
    if (!target.has_value()) {
        AERO_SKIP_OR_FAIL("no RGBA16Float color target available");
    }
    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));
    auto sceneRenderer =
        engine::scene_render::SceneRenderer::create(*device, vfs, target->colorFormat(), target->depthFormat());
    REQUIRE(sceneRenderer.has_value());
    CHECK(sceneRenderer->skyPass().drawCount() == 0U);

    const auto renderOnce = [&](World& w) {
        std::optional<engine::render::Frame> frame = target->beginFrame({0.0F, 0.0F, 0.0F, 1.0F});
        REQUIRE(frame.has_value());
        sceneRenderer->render(w, *frame);
        REQUIRE(target->endFrame(std::move(*frame)));
    };

    World world;
    const Entity cam = world.create();
    REQUIRE(world.add<Transform>(cam, Transform{Vec3{0.0F, 0.0F, 5.0F}, Quat::identity(), Vec3::one()}) != nullptr);
    REQUIRE(world.add<Camera>(cam, Camera{}) != nullptr);
    for (int i = 0; i < 3; ++i) {
        renderOnce(world);
    }
    // ONE per render(), not one per frame the pass was merely bound in.
    CHECK(sceneRenderer->skyPass().drawCount() == 3U);

    // ...and a World with NO camera moves it not at all -- the sky's 0-camera rule is the forward
    // pass's, and a missing camera is NOT a degenerate one, so nothing latches either.
    World cameraless;
    const Entity cube = cameraless.create();
    REQUIRE(cameraless.add<Transform>(cube) != nullptr);
    REQUIRE(cameraless.add<MeshRenderer>(
                cube, MeshRenderer{static_cast<std::uint32_t>(PrimitiveId::Cube), Vec3::one()}) != nullptr);
    renderOnce(cameraless);
    CHECK(sceneRenderer->skyPass().drawCount() == 3U);
    CHECK_FALSE(sceneRenderer->skyPass().hasWarnedDegenerateCamera());
}

// task E.2.4 (code-review round): AC-11 requires both resolvers to be "pure, GPU-free and LOG-FREE
// on every path", and nothing asserted the log-free half. The existing WARN cases here read
// `contains(...)` -- presence, never a COUNT -- so a record a resolver started emitting would be
// invisible to every one of them, and the only thing behind AC-11 was a source grep run once by hand
// at the gate rather than by CI.
//
// THE REGRESSION THIS CATCHES IS NOT HYPOTHETICAL. EditorApp::tick calls BOTH resolvers every frame,
// OUTSIDE SceneRenderer::render's latch. A `count > 1` WARN added inside resolveDirectionalLight
// would therefore spam the Console at frame rate in any scene with two directional lights -- and the
// latched WARN this file already tests would still fire exactly once, so every existing case stays
// green. The latch belongs to render(); the resolvers must stay silent.
//
// APPEND-ONLY: not one byte of any pre-existing case is touched, which is what AC-12's behaviour-free
// proof rests on. AC-12 forbids EDITING the cases that stand as that proof, not adding to the file.
TEST_CASE("scene_render: the resolvers emit NO log record on any path (task E.2.4)") {
    World w;
    // Three of each, which is the shape that makes a count-based WARN fire if one were ever added.
    for (int i = 0; i < 3; ++i) {
        const Entity le = w.create();
        REQUIRE(w.add<Transform>(le) != nullptr);
        REQUIRE(w.add<DirectionalLight>(le) != nullptr);
        const Entity ee = w.create();
        REQUIRE(w.add<Environment>(ee) != nullptr);
    }

    WarnCapture cap;
    {
        const WarnCaptureScope scope{cap};
        const engine::scene_render::ResolvedDirectionalLight sun = engine::scene_render::resolveDirectionalLight(w);
        const engine::scene_render::ResolvedEnvironment env = engine::scene_render::resolveEnvironment(w);
        // Anti-vacuity for the RESOLUTION: the walks really did see all three of each, so "silent"
        // is a claim about a path that ran rather than about one that returned early.
        CHECK(sun.count == 3U);
        CHECK(env.count == 3U);
        CHECK(sun.entity.valid());
        CHECK(env.entity.valid());
    }
    CHECK(cap.messages.empty());

    // ANTI-VACUITY FOR THE CAPTURE ITSELF, without which `messages.empty()` passes for a capture that
    // was never armed -- the single most repeated failure shape in this tree's review rounds.
    WarnCapture control;
    {
        const WarnCaptureScope scope{control};
        // FORMAT-STYLE, like scene_renderer.cpp:49 -- AERO_LOG_WARN(...) forwards to a formatter, so
        // a two-string call logs the FIRST string and silently drops the second.
        AERO_LOG_WARN("{}", "resolver log-free control");
    }
    CHECK(contains(control.messages, "resolver log-free control"));
}

#endif  // AERO_SHADER_TOOLS_ENABLED

// ---- task F.1.5: resolveCameraView, and Play's refusal of a Camera that cannot be drawn (CV1-CV7) ----

namespace {
constexpr engine::rhi::Extent2D CV_EXTENT{800U, 600U};

// RAII like WarnCaptureScope, but it keeps every record whatever its level and is not inside the
// AERO_SHADER_TOOLS_ENABLED section, so the cases below run in a shader-tools-OFF build too.
struct CvLogCapture {
    std::vector<std::string> messages;

    CvLogCapture() {
        engine::initLogging(engine::LogConfig{.level = engine::LogLevel::Trace, .console = false});
        engine::setLogCallback([this](const engine::LogRecord& r) { messages.emplace_back(r.message); });
    }
    ~CvLogCapture() {
        engine::setLogCallback({});
        engine::initLogging();
    }
    CvLogCapture(const CvLogCapture&) = delete;
    CvLogCapture& operator=(const CvLogCapture&) = delete;
    CvLogCapture(CvLogCapture&&) = delete;
    CvLogCapture& operator=(CvLogCapture&&) = delete;
};

[[nodiscard]] Entity cvAddCamera(World& w, const Transform& transform, const Camera& camera) {
    const Entity e = w.create();
    REQUIRE(w.add<Transform>(e, transform) != nullptr);
    REQUIRE(w.add<Camera>(e, camera) != nullptr);
    return e;
}

void cvAddScene(World& w) {
    const Entity sun = w.create();
    REQUIRE(w.add<Transform>(sun) != nullptr);
    REQUIRE(w.add<DirectionalLight>(sun) != nullptr);
    const Entity cube = w.create();
    REQUIRE(w.add<Transform>(cube) != nullptr);
    REQUIRE(w.add<MeshRenderer>(cube) != nullptr);
}
}  // namespace

TEST_CASE("scene_render: resolveCameraView resolves the view, the projection and the eye (task F.1.5, CV1)") {
    World w;
    const Transform pose{Vec3{1.0F, 2.0F, 3.0F}, engine::fromAxisAngle(Vec3::unitY(), 0.7F), Vec3::one()};
    const Camera camera{};
    const Entity e = cvAddCamera(w, pose, camera);
    const Mat4 world = engine::worldMatrix(w, e);

    const ResolvedCameraView r = resolveCameraView(w, e, camera, CV_EXTENT);
    CHECK((r.fault == engine::CameraFault::None));
    CHECK(r.camera.view == engine::inverse(world));
    CHECK(r.camera.proj == engine::projectionMatrix(camera, 800.0F / 600.0F));
    CHECK(r.camera.eyePosition == engine::xyz(world.columns[3]));

    const ResolvedCameraView flat = resolveCameraView(w, e, camera, engine::rhi::Extent2D{800U, 0U});
    CHECK((flat.fault == engine::CameraFault::None));
    CHECK(flat.camera.proj == engine::projectionMatrix(camera, 1.0F));
}

TEST_CASE("scene_render: a refused Camera leaves the light walk skipped and the instances set (task F.1.5, CV2)") {
    World w;
    RenderViewScratch scratch;
    cvAddScene(w);
    Camera bad{};
    bad.nearPlane = 0.0F;
    const Entity e = cvAddCamera(w, Transform{}, bad);

    const RenderView refused = buildRenderView(w, scratch, CV_EXTENT);
    CHECK_FALSE(refused.hasCamera);
    CHECK(refused.cameraCount == 1);
    CHECK(refused.directionalCount == 0);
    CHECK(refused.instances.size() == 1);

    REQUIRE(w.get<Camera>(e) != nullptr);
    w.get<Camera>(e)->nearPlane = 0.1F;
    const RenderView control = buildRenderView(w, scratch, CV_EXTENT);
    CHECK(control.hasCamera);
    CHECK(control.directionalCount == 1);
}

TEST_CASE("scene_render: a refused lowest Camera does not fall through to the next one (task F.1.5, CV3)") {
    World w;
    RenderViewScratch scratch;
    cvAddScene(w);
    Camera bad{};
    bad.farPlane = bad.nearPlane;
    static_cast<void>(cvAddCamera(w, Transform{}, bad));
    static_cast<void>(cvAddCamera(w, Transform{Vec3{5.0F, 0.0F, 0.0F}, Quat::identity(), Vec3::one()}, Camera{}));

    const RenderView view = buildRenderView(w, scratch, CV_EXTENT);
    CHECK_FALSE(view.hasCamera);
    CHECK(view.cameraCount == 2);
}

TEST_CASE("scene_render: Play's camera is the one resolveCameraView resolves (task F.1.5, CV4)") {
    World w;
    RenderViewScratch scratch;
    const Entity parent = w.create();
    REQUIRE(w.add<Transform>(parent, Transform{Vec3{4.0F, -2.0F, 7.0F}, engine::fromAxisAngle(Vec3::unitX(), 0.4F),
                                               Vec3{2.0F, 2.0F, 2.0F}}) != nullptr);
    Camera camera{};
    camera.fovYRadians = 1.1F;
    camera.nearPlane = 0.3F;
    camera.farPlane = 55.0F;
    const Entity child = cvAddCamera(w, Transform{Vec3{0.5F, 1.0F, 0.0F}, Quat::identity(), Vec3::one()}, camera);
    REQUIRE(w.setParent(child, parent));

    const RenderView view = buildRenderView(w, scratch, CV_EXTENT);
    const ResolvedCameraView resolved = resolveCameraView(w, child, camera, CV_EXTENT);
    REQUIRE(view.hasCamera);
    REQUIRE((resolved.fault == engine::CameraFault::None));
    CHECK(view.camera.view == resolved.camera.view);
    CHECK(view.camera.proj == resolved.camera.proj);
    CHECK(view.camera.eyePosition == resolved.camera.eyePosition);
}

TEST_CASE("scene_render: a zero-width extent refuses as Aspect where a zero height reads as 1 (task F.1.5, CV5)") {
    World w;
    RenderViewScratch scratch;
    cvAddScene(w);
    const Camera camera{};
    const Entity e = cvAddCamera(w, Transform{}, camera);

    const ResolvedCameraView r = resolveCameraView(w, e, camera, engine::rhi::Extent2D{0U, 600U});
    CHECK((r.fault == engine::CameraFault::Aspect));
    const RenderView view = buildRenderView(w, scratch, engine::rhi::Extent2D{0U, 600U});
    CHECK_FALSE(view.hasCamera);
}

TEST_CASE("scene_render: a camera override still wins over a refused scene Camera (task F.1.5, CV6)") {
    World w;
    RenderViewScratch scratch;
    cvAddScene(w);
    Camera bad{};
    bad.nearPlane = -1.0F;
    static_cast<void>(cvAddCamera(w, Transform{}, bad));

    engine::render::CameraView override{};
    override.view = engine::inverse(engine::translation(Vec3{0.0F, 3.0F, 9.0F}));
    override.proj = engine::projectionMatrix(Camera{}, 2.0F);
    override.eyePosition = Vec3{0.0F, 3.0F, 9.0F};

    const RenderView view = buildRenderView(w, scratch, CV_EXTENT, &override);
    CHECK(view.hasCamera);
    CHECK(view.camera.view == override.view);
    CHECK(view.camera.proj == override.proj);
    CHECK(view.camera.eyePosition == override.eyePosition);
    CHECK(view.directionalCount == 1);
}

TEST_CASE("scene_render: the pure builders log nothing over a refused Camera (task F.1.5, CV7)") {
    World w;
    RenderViewScratch scratch;
    cvAddScene(w);
    Camera bad{};
    bad.fovYRadians = 0.0F;
    const Entity e = cvAddCamera(w, Transform{}, bad);

    CvLogCapture capture;
    const ResolvedCameraView r = resolveCameraView(w, e, bad, CV_EXTENT);
    const RenderView view = buildRenderView(w, scratch, CV_EXTENT);
    CHECK((r.fault == engine::CameraFault::FieldOfView));
    CHECK_FALSE(view.hasCamera);
    CHECK(capture.messages.empty());
}
