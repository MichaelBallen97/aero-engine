// tests/editor/picking_test.cpp — task 2.3.2: the screen mapping, the basis ray, the local-box hit
// test, the world pick walk and the pure click decision. Tier-0 and UNGATED. SEVENTH TU of
// aero_editor_shell_test (no DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN here -- shell_test.cpp supplies
// main()). Must pass identically with AERO_REQUIRE_GPU unset and set.
//
// Cases 1-6 (step 1) are the pure screen mapping, the basis ray and the local-box slab test; cases
// 7-13 (step 2, appended here) are the world pick walk, the click decision and the Selection write.
//
// Case 11's LogFixture follows scene_bounds_test.cpp's case-12b idiom -- declared FIRST in its case
// so it destructs LAST, after the LogSinkScope.
#include <aero/core/guid.hpp>
#include <aero/core/log.hpp>
#include <aero/editor/console_model.hpp>
#include <aero/editor/pick_geometry.hpp>
#include <aero/editor/picking.hpp>
#include <aero/editor/scene_bounds.hpp>
#include <aero/editor/selection.hpp>
#include <aero/scene/scene.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <optional>
#include <ostream>
#include <utility>
#include <vector>

using engine::Entity;
using engine::Guid;
using engine::Mat4;
using engine::MeshRenderer;
using engine::Quat;
using engine::Transform;
using engine::Vec2;
using engine::Vec3;
using engine::Vec4;
using engine::World;
using engine::editor::Aabb;
using engine::editor::applyPickAction;
using engine::editor::CLIP_W_EPSILON;
using engine::editor::EditorCamera;
using engine::editor::entityBounds;
using engine::editor::MeshBoundsKey;
using engine::editor::MeshBoundsLookup;
using engine::editor::outermostAncestor;
using engine::editor::PICK_NO_MATERIAL;
using engine::editor::PickAction;
using engine::editor::pickClickTarget;
using engine::editor::pickEntity;
using engine::editor::PickGeometryLookup;
using engine::editor::PickMeshGeometry;
using engine::editor::PickRequest;
using engine::editor::PickResult;
using engine::editor::PickSection;
using engine::editor::pickSelectionAction;
using engine::editor::PickSubmesh;
using engine::editor::PickTarget;
using engine::editor::POINT_PICK_RADIUS_POINTS;
using engine::editor::projectToViewport;
using engine::editor::Ray;
using engine::editor::rayLocalBoxHit;
using engine::editor::rayLocalBoxOverlap;
using engine::editor::Selection;
using engine::editor::selectionBounds;
using engine::editor::VIEWPORT_ICON_HALF_POINTS;
using engine::editor::viewportNdc;
using engine::editor::viewportRay;

namespace {

// task E.1.3: the PERSPECTIVE mode, spelled once. projectToViewport took a NON-DEFAULTED
// ProjectionMode at that task, and both pre-existing sites below are PERSPECTIVE sites whose
// behaviour must be byte-identical (AC-8).
constexpr auto PERSP = engine::editor::ProjectionMode::Perspective;

constexpr float EPS = 1.0e-4F;
constexpr float INF_F = std::numeric_limits<float>::infinity();
// NEVER spell this `NAN` -- <cmath> defines NAN as a macro.
constexpr float QUIET_NAN = std::numeric_limits<float>::quiet_NaN();
constexpr Vec2 VIEWPORT_POINTS{800.0F, 600.0F};

// A camera with CLOSED-FORM geometry: pivot at the origin, yaw 0, pitch 0, distance 10
//   -> position() == {0,0,10}, forward() == {0,0,-1}, right() == {1,0,0}, up() == {0,1,0}
// (position() == pivot - forward()*distance, EditorCamera's INV-1). Every setter clamps through
// clampState(), and 0/0/10 all sit inside their clamps, so the pose lands exactly.
[[nodiscard]] EditorCamera testCamera() {
    EditorCamera camera;
    camera.setPivot(Vec3::zero());
    camera.setYaw(0.0F);
    camera.setPitch(0.0F);
    camera.setDistance(10.0F);
    return camera;
}

// "Click exactly where this world point projects." Built from the SAME view-projection pickEntity
// derives, so a case reads as an intent ("click the cube's centre") rather than as arithmetic.
[[nodiscard]] Vec2 ndcOf(const EditorCamera& camera, float aspect, Vec3 worldPoint) {
    const Vec4 clip = camera.projectionMatrix(aspect) * camera.viewMatrix() * engine::toVec4(worldPoint, 1.0F);
    return Vec2{clip.x / clip.w, clip.y / clip.w};
}

// Nudge an NDC by a screen-space offset in POINTS. ndcToViewportPoints scales by size/2, so the
// inverse scales by 2/size; y is negated because NDC y is UP and points are DOWN.
[[nodiscard]] Vec2 offsetNdcByPoints(Vec2 ndc, Vec2 deltaPoints, Vec2 sizePoints) {
    return Vec2{ndc.x + (2.0F * deltaPoints.x / sizePoints.x), ndc.y - (2.0F * deltaPoints.y / sizePoints.y)};
}

[[nodiscard]] Entity makeMesh(World& world, Vec3 position, Quat rotation = Quat::identity(), Vec3 scale = Vec3::one()) {
    const Entity e = world.create();
    world.add<Transform>(e, Transform{.position = position, .rotation = rotation, .scale = scale});
    world.add<MeshRenderer>(e, MeshRenderer{});
    return e;
}

// A Transform-only entity: entityBounds(..., false) documents this as the single POINT at its world
// translation (F3), which is exactly D5's pick point.
[[nodiscard]] Entity makePoint(World& world, Vec3 position) {
    const Entity e = world.create();
    world.add<Transform>(e, Transform{.position = position});
    return e;
}

[[nodiscard]] PickRequest requestAt(Vec2 ndc) {
    return PickRequest{.ndc = ndc, .aspect = 1.0F, .viewportSizePoints = VIEWPORT_POINTS};
}

}  // namespace

TEST_CASE("picking: viewportNdc maps points to NDC with y flipped (AC-1)") {
    const Vec2 origin{100.0F, 50.0F};
    const Vec2 size{800.0F, 400.0F};

    SUBCASE("centre") {
        const Vec2 ndc = viewportNdc(Vec2{500.0F, 250.0F}, origin, size);
        CHECK(std::abs(ndc.x) < EPS);
        CHECK(std::abs(ndc.y) < EPS);
    }
    SUBCASE("corners") {
        const Vec2 topLeft = viewportNdc(origin, origin, size);
        CHECK(std::abs(topLeft.x - (-1.0F)) < EPS);
        CHECK(std::abs(topLeft.y - 1.0F) < EPS);
        const Vec2 bottomRight = viewportNdc(Vec2{900.0F, 450.0F}, origin, size);
        CHECK(std::abs(bottomRight.x - 1.0F) < EPS);
        CHECK(std::abs(bottomRight.y - (-1.0F)) < EPS);
    }
    SUBCASE("the y flip, as a sign") {
        const Vec2 above = viewportNdc(Vec2{500.0F, 200.0F}, origin, size);
        CHECK(above.y > 0.0F);
        const Vec2 below = viewportNdc(Vec2{500.0F, 300.0F}, origin, size);
        CHECK(below.y < 0.0F);
    }
    SUBCASE("linearity") {
        const Vec2 a = viewportNdc(Vec2{300.0F, 150.0F}, origin, size);
        CHECK(std::abs(a.x - (-0.5F)) < EPS);
        CHECK(std::abs(a.y - 0.5F) < EPS);
        const Vec2 b = viewportNdc(Vec2{700.0F, 350.0F}, origin, size);
        CHECK(std::abs(b.x - 0.5F) < EPS);
        CHECK(std::abs(b.y - (-0.5F)) < EPS);
    }
    SUBCASE("E6 totality") {
        CHECK(viewportNdc(Vec2{500.0F, 250.0F}, origin, Vec2{0.0F, 0.0F}) == Vec2::zero());
        CHECK(viewportNdc(Vec2{500.0F, 250.0F}, origin, Vec2{-800.0F, 400.0F}) == Vec2::zero());
        CHECK(viewportNdc(Vec2{500.0F, 250.0F}, origin, Vec2{QUIET_NAN, 400.0F}) == Vec2::zero());
        CHECK(viewportNdc(Vec2{500.0F, 250.0F}, origin, Vec2{INF_F, 400.0F}) == Vec2::zero());
        CHECK(viewportNdc(Vec2{QUIET_NAN, 250.0F}, origin, size) == Vec2::zero());
    }
}

TEST_CASE("picking: viewportRay closed forms (AC-2)") {
    const EditorCamera camera = testCamera();
    const float tanHalf = std::tan(camera.fovYRadians() * 0.5F);

    SUBCASE("centre ray equals forward, unit length") {
        const Ray ray = viewportRay(camera, Vec2::zero(), 1.0F);
        CHECK(engine::approxEquals(ray.origin, camera.position()));
        CHECK(engine::approxEquals(ray.direction, camera.forward(), 1.0e-4F));
        CHECK(std::abs(engine::length(ray.direction) - 1.0F) < EPS);
    }
    SUBCASE("aspect scales x, not y") {
        const float aspect = 1.6F;
        const Ray ray = viewportRay(camera, Vec2{1.0F, 0.0F}, aspect);
        const float expected = (aspect * tanHalf) / std::sqrt(1.0F + (aspect * tanHalf * aspect * tanHalf));
        CHECK(std::abs(engine::dot(ray.direction, camera.right()) - expected) < 1.0e-4F);
        CHECK(std::abs(engine::dot(ray.direction, camera.up())) < 1.0e-4F);
        CHECK(std::abs(engine::length(ray.direction) - 1.0F) < EPS);
    }
    SUBCASE("aspect scales the corner ratio exactly") {
        const Ray one = viewportRay(camera, Vec2{1.0F, 1.0F}, 1.0F);
        const Ray two = viewportRay(camera, Vec2{1.0F, 1.0F}, 2.0F);
        const float ratioOne = engine::dot(one.direction, camera.right()) / engine::dot(one.direction, camera.up());
        const float ratioTwo = engine::dot(two.direction, camera.right()) / engine::dot(two.direction, camera.up());
        CHECK(std::abs(ratioTwo - (2.0F * ratioOne)) < 1.0e-4F);
    }
    SUBCASE("hostile aspect/ndc totality") {
        const Ray a = viewportRay(camera, Vec2{QUIET_NAN, 0.0F}, 1.0F);
        CHECK(a.direction == Vec3::zero());
        CHECK(a.origin == camera.position());
        const Ray b = viewportRay(camera, Vec2::zero(), QUIET_NAN);
        CHECK(b.direction == Vec3::zero());
        CHECK(b.origin == camera.position());
        const Ray c = viewportRay(camera, Vec2::zero(), 0.0F);
        CHECK(c.direction == Vec3::zero());
        CHECK(c.origin == camera.position());
        const Ray d = viewportRay(camera, Vec2::zero(), INF_F);
        CHECK(d.direction == Vec3::zero());
        CHECK(d.origin == camera.position());
    }
}

TEST_CASE("picking: the round trip NDC -> ray -> project -> NDC holds off-axis (AC-3)") {
    // Deliberately off-axis so a basis/matrix disagreement cannot hide behind an identity pose.
    EditorCamera camera;
    camera.setYaw(engine::radians(35.0F));
    camera.setPitch(engine::radians(-15.0F));

    // std::array, not a braced range-for -- that needs <initializer_list> on libstdc++.
    const std::array<float, 2> aspects{1.0F, 0.5F};
    const std::array<Vec2, 5> ndcSamples{{{0.0F, 0.0F}, {-1.0F, 1.0F}, {1.0F, 1.0F}, {-1.0F, -1.0F}, {1.0F, -1.0F}}};

    for (const float aspect : aspects) {
        for (const Vec2 ndc : ndcSamples) {
            const Mat4 viewProj = camera.projectionMatrix(aspect) * camera.viewMatrix();
            const Ray ray = viewportRay(camera, ndc, aspect);
            REQUIRE(engine::lengthSquared(ray.direction) > 0.0F);
            const Vec3 world = ray.origin + (ray.direction * 5.0F);
            const Vec4 clip = viewProj * engine::toVec4(world, 1.0F);
            REQUIRE(clip.w > 0.0F);
            // D4's basis and D14's projection are inverses.
            CHECK(std::abs((clip.x / clip.w) - ndc.x) < 1.0e-3F);
            CHECK(std::abs((clip.y / clip.w) - ndc.y) < 1.0e-3F);
            Vec2 points{};
            REQUIRE(projectToViewport(viewProj, PERSP, world, VIEWPORT_POINTS, points));
            CHECK(engine::approxEquals(viewportNdc(points, Vec2::zero(), VIEWPORT_POINTS), ndc, 1.0e-3F));
        }
    }
}

TEST_CASE("picking: projectToViewport rejects a FINITE point whose viewport mapping overflows (E4)") {
    const EditorCamera camera = testCamera();
    const Mat4 viewProj = camera.projectionMatrix(1.0F) * camera.viewMatrix();
    // 5e37 world units off-axis, one unit in front of the eye. Everything up to and INCLUDING the NDC
    // stays finite -- only ndcToViewportPoints' multiply by viewportWidth/2 overflows to +inf. That is
    // precisely why the E4 guard exists: ImDrawList consumes a +inf happily and corrupts the whole
    // frame's vertex buffer. The round-trip case above only ever feeds this function points that
    // project cleanly, so without this case the guard has no coverage at all.
    const Vec3 worldPoint{5.0e37F, 0.0F, 9.0F};
    const Vec4 clip = viewProj * engine::toVec4(worldPoint, 1.0F);

    // ANTI-VACUITY: prove that neither the input nor the near-plane test is what rejects this, so a
    // green CHECK_FALSE below can only come from the finiteness guard.
    REQUIRE(std::isfinite(worldPoint.x));
    REQUIRE(std::isfinite(clip.x));
    REQUIRE(std::isfinite(clip.w));
    REQUIRE(clip.w > CLIP_W_EPSILON);
    REQUIRE(std::isfinite(clip.x / clip.w));

    Vec2 out{12345.0F, 54321.0F};
    CHECK_FALSE(projectToViewport(viewProj, PERSP, worldPoint, VIEWPORT_POINTS, out));
    CHECK(out.x == 12345.0F);  // left UNTOUCHED on a rejection, like rayLocalBoxHit's outT
    CHECK(out.y == 54321.0F);
}

TEST_CASE("picking: rayLocalBoxHit core geometry (AC-4/D3)") {
    constexpr float H = 0.5F;
    SUBCASE("entry hit") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
        CHECK(std::abs(t - 9.5F) < EPS);
    }
    SUBCASE("aimed away") {
        float t = 12345.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, 1.0F}, H, t));
        CHECK(t == 12345.0F);
    }
    SUBCASE("box entirely behind") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, -10.0F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
    }
    SUBCASE("origin inside, axis-aligned") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 0.0F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
    }
    SUBCASE("origin inside, diagonal") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.25F, 0.25F, 0.25F}, engine::normalize(Vec3{1.0F, 1.0F, 1.0F}), H, t));
    }
    SUBCASE("origin exactly on a face") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 0.5F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
    }
    SUBCASE("parallel and outside") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{2.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
    }
    SUBCASE("parallel and inside") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.25F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, H, t));
        CHECK(std::abs(t - 9.5F) < EPS);
    }
}

TEST_CASE("picking: rayLocalBoxHit totality against hostile inputs (AC-7)") {
    float t = 12345.0F;
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3::zero(), 0.5F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{QUIET_NAN, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, 0.5F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{INF_F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, 0.5F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{QUIET_NAN, 0.0F, -1.0F}, 0.5F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, 0.0F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, -0.5F, t));
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, QUIET_NAN, t));
    CHECK(t == 12345.0F);
}

// ---- task 3.1.5: the Aabb overload (PK1-PK7) ----------------------------------------------------
// The min/max generalisation, and the one every real mesh uses. Its whole reason for existing is that
// a ZERO-THICKNESS axis is LEGAL -- the flat Plane primitive's own shape -- so the precondition is
// min <= max, never min < max. Written BEFORE the overload existed, which is what retires V5's
// "unproven on a degenerate box" note: PK6 and PK7 are the degenerate cases, and they were the first
// thing typed.

TEST_CASE("picking: the Aabb overload's slab battery (PK1-PK5)") {
    const Aabb box{Vec3{-0.5F, -0.5F, -0.5F}, Vec3{0.5F, 0.5F, 0.5F}};

    SUBCASE("PK1 axis-aligned entry hit") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, box, t));
        CHECK(std::abs(t - 9.5F) < EPS);
    }
    SUBCASE("PK2 aimed away is a miss, outT untouched") {
        float t = 12345.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, 1.0F}, box, t));
        CHECK(t == 12345.0F);
    }
    SUBCASE("PK3 entry hits ONLY -- an origin inside the box is a miss") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 0.0F}, Vec3{0.0F, 0.0F, -1.0F}, box, t));
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.25F, 0.25F, 0.25F}, engine::normalize(Vec3{1.0F, 1.0F, 1.0F}), box, t));
    }
    SUBCASE("PK4 parallel and OUTSIDE a slab") {
        float t = 0.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{2.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, box, t));
    }
    SUBCASE("PK5 parallel and INSIDE a slab constrains nothing") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.25F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, box, t));
        CHECK(std::abs(t - 9.5F) < EPS);
    }
}

TEST_CASE("picking: a ZERO-THICKNESS axis is legal and hittable from above (PK6, retiring V5)") {
    // The flat Plane primitive's own box. A precondition of min < max instead of min <= max rejects
    // this box outright and makes every plane in every scene unclickable -- which is S33b.
    const Aabb flat{Vec3{-0.5F, 0.0F, -0.5F}, Vec3{0.5F, 0.0F, 0.5F}};
    CHECK(flat.valid());

    SUBCASE("straight down onto the middle") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.0F, 4.0F, 0.0F}, Vec3{0.0F, -1.0F, 0.0F}, flat, t));
        CHECK(std::abs(t - 4.0F) < EPS);
    }
    SUBCASE("straight up from below") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{0.1F, -3.0F, -0.2F}, Vec3{0.0F, 1.0F, 0.0F}, flat, t));
        CHECK(std::abs(t - 3.0F) < EPS);
    }
    SUBCASE("obliquely from above, landing inside") {
        float t = 0.0F;
        CHECK(rayLocalBoxHit(Vec3{-0.4F, 1.0F, 0.0F}, engine::normalize(Vec3{0.4F, -1.0F, 0.0F}), flat, t));
    }
    SUBCASE("down, but OUTSIDE the quad") {
        float t = 12345.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{3.0F, 4.0F, 0.0F}, Vec3{0.0F, -1.0F, 0.0F}, flat, t));
        CHECK(t == 12345.0F);
    }
}

TEST_CASE("picking: a ray exactly EDGE-ON to the flat plane is total (PK7)") {
    const Aabb flat{Vec3{-0.5F, 0.0F, -0.5F}, Vec3{0.5F, 0.0F, 0.5F}};
    float t = 0.0F;

    SUBCASE("in the plane's own y, aimed along -Z: parallel to the zero-thickness slab AND inside it") {
        // The 0 * inf -> NaN path the |d| < DIR_EPSILON branch exists to keep out. y == 0 is exactly on
        // both slab planes at once, which is the input a strict min < max ladder cannot express at all.
        CHECK(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, flat, t));
        CHECK(std::abs(t - 9.5F) < EPS);
    }
    SUBCASE("edge-on but OFFSET in y: parallel and outside") {
        float miss = 12345.0F;
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.25F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, flat, miss));
        CHECK(miss == 12345.0F);
    }
    SUBCASE("an origin ON the quad is an origin INSIDE the box -- a miss, not a hit at 0") {
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 0.0F}, Vec3{0.0F, 0.0F, -1.0F}, flat, t));
    }
}

// The case above drives rayLocalBoxHit with RAY-level arguments only. AC-7's other two clauses -- a
// zero scale (a singular model matrix) and a non-finite Transform -- are properties of an ENTITY, and
// nothing else in this file builds a degenerate one and hands it to pickEntity. Without this case the
// E5 asymmetry has only one of its two halves proved: selection_overlay_test.cpp asserts that a
// zero-scaled entity still DRAWS its 12 segments, while "you cannot CLICK a zero-volume object" is
// asserted nowhere.
TEST_CASE("picking: a degenerate or non-finite ENTITY is never picked (AC-7/E5)") {
    const EditorCamera camera = testCamera();
    // Every subcase clicks the centre, ndc {0,0}, where a SANE entity at the world origin is picked --
    // the first subcase proves exactly that. So a CHECK_FALSE(hit()) below reports the degeneracy and
    // not a badly aimed ray.

    SUBCASE("ANTI-VACUITY: the same entity with a SANE transform IS picked") {
        World w;
        const Entity sane = makeMesh(w, Vec3::zero());
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK(r.entity == sane);
        CHECK(std::abs(r.distance - 9.5F) < 1.0e-3F);
    }
    SUBCASE("zero scale on every axis -- a singular model matrix") {
        World w;
        (void)makeMesh(w, Vec3::zero(), Quat::identity(), Vec3::zero());
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK_FALSE(r.hit());
        CHECK(std::isfinite(r.distance));
    }
    SUBCASE("zero scale on ONE axis -- singular too, and geometrically ON the ray") {
        // The collapsed box is a unit quad at local z = 0 that the -Z ray passes straight through, so
        // this is not a miss for want of geometry: it is a miss because zero VOLUME is not pickable.
        World w;
        (void)makeMesh(w, Vec3::zero(), Quat::identity(), Vec3{1.0F, 1.0F, 0.0F});
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK_FALSE(r.hit());
        CHECK(std::isfinite(r.distance));
    }
    SUBCASE("a non-finite position") {
        World w;
        (void)makeMesh(w, Vec3{INF_F, 0.0F, 0.0F});
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK_FALSE(r.hit());
        CHECK(std::isfinite(r.distance));
    }
    SUBCASE("a non-finite scale") {
        World w;
        (void)makeMesh(w, Vec3::zero(), Quat::identity(), Vec3{QUIET_NAN, 1.0F, 1.0F});
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK_FALSE(r.hit());
        CHECK(std::isfinite(r.distance));
    }
    SUBCASE("a TINY but non-degenerate entity stays pickable") {
        // The other half of the determinant contract, and the half that regresses silently: the guard
        // rejects zero VOLUME, never small OBJECTS. A uniform 1e-4 scale has det 1e-12 -- eight orders
        // of magnitude above DETERMINANT_EPSILON -- and must still be clickable. Raising that epsilon
        // "to be safe" would make small objects quietly unselectable in the editor, and reddens here.
        World w;
        const Entity tiny = makeMesh(w, Vec3::zero(), Quat::identity(), Vec3{1.0e-4F, 1.0e-4F, 1.0e-4F});
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK(r.entity == tiny);
        CHECK_FALSE(r.isPoint);
        CHECK(std::abs(r.distance - 10.0F) < 1.0e-3F);  // the eye is 10 away; the box is 1e-4 across
    }
    SUBCASE("a degenerate entity NEARER than a sane one never shadows it") {
        // The walk must SKIP the degenerate candidate and keep going, not abandon the click.
        World w;
        (void)makeMesh(w, Vec3{0.0F, 0.0F, 4.0F}, Quat::identity(), Vec3::zero());
        const Entity sane = makeMesh(w, Vec3::zero());
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK(r.entity == sane);
        CHECK(std::abs(r.distance - 9.5F) < 1.0e-3F);
    }
}

TEST_CASE("picking: rayLocalBoxHit's t is in WORLD units, not local units (AC-5/D2, arm A)") {
    const Mat4 unscaled =
        engine::localMatrix(Transform{.position = Vec3::zero(), .rotation = Quat::identity(), .scale = Vec3::one()});
    const Mat4 scaled = engine::localMatrix(
        Transform{.position = Vec3::zero(), .rotation = Quat::identity(), .scale = Vec3{10.0F, 10.0F, 10.0F}});
    const Mat4 invUnscaled = engine::inverse(unscaled);
    const Mat4 invScaled = engine::inverse(scaled);

    const Vec3 worldOrigin{0.0F, 0.0F, 100.0F};
    const Vec3 worldDir{0.0F, 0.0F, -1.0F};

    float tUnscaled = 0.0F;
    REQUIRE(rayLocalBoxHit(engine::transformPoint(invUnscaled, worldOrigin),
                           engine::transformDirection(invUnscaled, worldDir), 0.5F, tUnscaled));
    float tScaled = 0.0F;
    REQUIRE(rayLocalBoxHit(engine::transformPoint(invScaled, worldOrigin),
                           engine::transformDirection(invScaled, worldDir), 0.5F, tScaled));

    CHECK(std::abs(tUnscaled - 99.5F) < 1.0e-3F);
    CHECK(std::abs(tScaled - 95.0F) < 1.0e-3F);  // the 10x box's front face is at world z = 5
    CHECK(tScaled > 90.0F);  // normalising localDir reports 9.5 -- a TENTH. S2 reddens exactly here.
}

TEST_CASE("picking: a rotated cube is MISSED where its world AABB would be hit (AC-6/D2)") {
    // NOT a Y rotation: a Y-rotated cube viewed along -Z has EXACTLY the same silhouette as its own
    // world AABB (for every world x in [-0.7071, 0.7071] some z lies inside the rotated footprint),
    // so no -Z ray can discriminate the two and the case would be vacuous. A Z rotation puts the
    // difference in the XY plane, where the -Z ray can see it.
    World w;
    const EditorCamera camera = testCamera();
    const Entity cube = makeMesh(w, Vec3::zero(), engine::fromAxisAngle(Vec3::unitZ(), engine::radians(45.0F)));

    SUBCASE("a ray at the centre HITS") {
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == cube);
        CHECK_FALSE(r.isPoint);
        CHECK(std::abs(r.distance - 9.5F) < 1.0e-3F);
    }
    SUBCASE("a ray inside the world AABB but OUTSIDE the cube MISSES -- S3's discriminator") {
        // The rotated cube's world AABB is [-0.7071, 0.7071]^2 x [-0.5, 0.5]. World {0.6, 0.6, 0} is
        // INSIDE it and OUTSIDE the cube (local x = 0.8485 > 0.5). An AABB test enters at z = 0.5
        // with x = y = 0.57 and HITS; the OBB test gives tMin 9.534 > tMax 5.91 and MISSES.
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3{0.6F, 0.6F, 0.0F})));
        CHECK_FALSE(r.hit());
    }
}

TEST_CASE("picking: pickEntity selects among entities (AC-8/E15)") {
    World w;
    const EditorCamera camera = testCamera();

    SUBCASE("nearest of three collinear cubes wins") {
        const Entity near = makeMesh(w, Vec3{0.0F, 0.0F, 0.0F});
        const Entity mid = makeMesh(w, Vec3{0.0F, 0.0F, -5.0F});
        const Entity far = makeMesh(w, Vec3{0.0F, 0.0F, -10.0F});
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == near);
        CHECK(std::abs(r.distance - 9.5F) < 1.0e-3F);
        (void)mid;
        (void)far;
    }
    SUBCASE("destroy the nearest and the middle wins") {
        const Entity near = makeMesh(w, Vec3{0.0F, 0.0F, 0.0F});
        const Entity mid = makeMesh(w, Vec3{0.0F, 0.0F, -5.0F});
        const Entity far = makeMesh(w, Vec3{0.0F, 0.0F, -10.0F});
        REQUIRE(w.destroy(near));
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == mid);
        CHECK(std::abs(r.distance - 14.5F) < 1.0e-3F);
        (void)far;
    }
    SUBCASE("parenting: the child's WORLD transform is what gets clicked") {
        const Entity parent = makePoint(w, Vec3{3.0F, 0.0F, 0.0F});
        const Entity child = makeMesh(w, Vec3{0.0F, 2.0F, 0.0F});
        REQUIRE(w.setParent(child, parent));
        // The child's world position is {3,2,0}: clicking there picks the child.
        const PickResult hit = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3{3.0F, 2.0F, 0.0F})));
        CHECK(hit.entity == child);
        // Where the child would be WITHOUT the parent transform -- the parent's own projection is far
        // outside the 8-point radius at this distance, so it never competes and this is a clean miss.
        const PickResult miss = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3{0.0F, 2.0F, 0.0F})));
        CHECK_FALSE(miss.hit());
    }
    SUBCASE("dead and null handles are skipped") {
        const Entity doomed = makeMesh(w, Vec3::zero());
        REQUIRE(w.destroy(doomed));
        const PickResult afterDeath = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK_FALSE(afterDeath.hit());  // a null Entity{} needs no special case: pickEntity only ever
                                        // sees what eachEntity yields, and a dead handle is never in it
        const Entity behind = makeMesh(w, Vec3{0.0F, 0.0F, -5.0F});
        const PickResult afterLive = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3{0.0F, 0.0F, -5.0F})));
        CHECK(afterLive.entity == behind);
    }
    SUBCASE("two co-located cubes tie-break on the LOWEST index, whatever eachEntity's order (D16/E15)") {
        // eachEntity walks es.data()[0 .. free_list()) (engine/scene/src/world.cpp:264-278), which is
        // CREATION order when nothing has been destroyed -- and creation order is ALSO index order, so
        // the `e.index < mesh.entity.index` branch would never be entered and S4 could not redden.
        // Recycling one slot inverts the visit order: destroy() swaps the erased entity with the last
        // in-use element, so [a,b,c] - destroy(b) -> [a,c,b], and the next create() recycles b's index
        // with a bumped generation. The walk then yields index 0, index 2, index 1.
        const Entity decoy = makeMesh(w, Vec3{0.0F, 0.0F, -50.0F});  // index 0, far away
        const Entity doomed = w.create();                            // index 1
        const Entity high = makeMesh(w, Vec3::zero());               // index 2
        REQUIRE(w.destroy(doomed));
        const Entity low = makeMesh(w, Vec3::zero());  // index 1 recycled, generation 2

        // ANTI-VACUITY: assert the inversion exists. If EnTT's packing ever changes, this REQUIRE
        // fails LOUDLY instead of the case passing for the wrong reason.
        std::vector<std::uint32_t> visited;
        w.eachEntity([&](Entity e) { visited.push_back(e.index); });
        REQUIRE(visited.size() == 3);
        const auto highPos = std::find(visited.begin(), visited.end(), high.index);
        const auto lowPos = std::find(visited.begin(), visited.end(), low.index);
        REQUIRE(highPos != visited.end());
        REQUIRE(lowPos != visited.end());
        REQUIRE(highPos < lowPos);  // a HIGHER index is visited BEFORE a lower one

        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == low);  // S4 (dropping the tie-break) returns `high` and reddens here
        CHECK(low.index < high.index);
        (void)decoy;
    }
}

TEST_CASE("picking: pickEntity's distance is in WORLD units, not local units (AC-5/D2, arm B)") {
    // A 10x-scaled cube at the origin has its front face at world z = 5 -> t = 5 from the eye at z = 10.
    // A UNIT cube at {0,0,5.5} has its front face at z = 6 -> t = 4. The unit cube is NEARER and must
    // win. Normalising the local direction reports the scaled cube at t = 0.5 -- a tenth -- so it
    // wrongly wins, which is S2 at the pickEntity seed site.
    World w;
    const EditorCamera camera = testCamera();
    const Entity big = makeMesh(w, Vec3::zero(), Quat::identity(), Vec3{10.0F, 10.0F, 10.0F});
    const Entity small = makeMesh(w, Vec3{0.0F, 0.0F, 5.5F});
    const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
    CHECK(r.entity == small);
    CHECK(std::abs(r.distance - 4.0F) < 1.0e-3F);
    (void)big;
}

TEST_CASE("picking: point candidates by screen radius (AC-9/D5)") {
    World w;
    const EditorCamera camera = testCamera();

    SUBCASE("dead centre hits, 20 points away misses, 4 points away still hits") {
        const Entity light = makePoint(w, Vec3{2.0F, 0.0F, 0.0F});
        const Vec2 ndc = ndcOf(camera, 1.0F, Vec3{2.0F, 0.0F, 0.0F});

        const PickResult centre = pickEntity(w, camera, requestAt(ndc));
        CHECK(centre.entity == light);
        CHECK(centre.isPoint);
        CHECK(std::abs(centre.distance - engine::length(Vec3{2.0F, 0.0F, 0.0F} - camera.position())) < 1.0e-3F);

        const PickResult farAway =
            pickEntity(w, camera, requestAt(offsetNdcByPoints(ndc, Vec2{20.0F, 0.0F}, VIEWPORT_POINTS)));
        CHECK_FALSE(farAway.hit());

        const PickResult stillInside =
            pickEntity(w, camera, requestAt(offsetNdcByPoints(ndc, Vec2{4.0F, 0.0F}, VIEWPORT_POINTS)));
        CHECK(stillInside.entity == light);
    }
    SUBCASE("a light behind the camera cannot be picked") {
        (void)makePoint(w, Vec3{0.0F, 0.0F, 20.0F});
        const PickResult r = pickEntity(w, camera, requestAt(Vec2::zero()));
        CHECK_FALSE(r.hit());
    }
    SUBCASE("the nearer-on-screen candidate wins regardless of index order") {
        const Vec3 clickWorld{2.0F, 0.0F, 0.0F};
        // ~3.1 points away at this depth -- inside the 8-point radius, so it is a REAL competitor.
        const Entity far = makePoint(w, Vec3{2.0F, 0.06F, 0.0F});  // created FIRST -- the LOWER index
        const Entity near = makePoint(w, clickWorld);              // created SECOND -- the HIGHER index
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, clickWorld)));
        CHECK(r.entity == near);  // wins on DISTANCE despite the higher index
        (void)far;
    }
    SUBCASE("equal screen distance ties break on the LOWEST index, whatever eachEntity's order") {
        // Both candidates sit at the EXACT SAME world point as the click itself, which makes their
        // screenDistance BIT-IDENTICAL (both zero) by construction -- a floating round trip through
        // the projection matrix could never be trusted to reproduce an exact tie, but two identical
        // calls with identical inputs are deterministic under IEEE arithmetic.
        //
        // CREATION ORDER ALONE CANNOT EXERCISE THE TIE-BREAK. eachEntity walks creation order, which
        // is also index order, so the lower index is visited FIRST and wins on the plain
        // `screenDistance < bestScreenDistance` arm -- `e.index < point.entity.index` is never the
        // decider and deleting it changes nothing. Recycling a destroyed slot inverts the visit
        // order, exactly as case 8 above does for the MESH tie-break: destroy() swaps the erased
        // entity with the last in-use element, so [a,b,c] - destroy(b) -> [a,c,b], and the next
        // create() recycles b's index with a bumped generation.
        const Vec3 clickWorld{2.0F, 0.0F, 0.0F};
        const Entity decoy = makeMesh(w, Vec3{0.0F, 0.0F, -50.0F});  // index 0; this ray misses it
        const Entity doomed = w.create();                            // index 1
        const Entity high = makePoint(w, clickWorld);                // index 2
        REQUIRE(w.destroy(doomed));
        const Entity low = makePoint(w, clickWorld);  // index 1 recycled, generation 2

        // ANTI-VACUITY: assert the inversion exists. If EnTT's packing ever changes, this REQUIRE
        // fails LOUDLY instead of the case passing for the wrong reason.
        std::vector<std::uint32_t> visited;
        w.eachEntity([&](Entity e) { visited.push_back(e.index); });
        REQUIRE(visited.size() == 3);
        const auto highPos = std::find(visited.begin(), visited.end(), high.index);
        const auto lowPos = std::find(visited.begin(), visited.end(), low.index);
        REQUIRE(highPos != visited.end());
        REQUIRE(lowPos != visited.end());
        REQUIRE(highPos < lowPos);  // a HIGHER index is visited BEFORE a lower one

        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, clickWorld)));
        CHECK(r.entity == low);  // dropping the index tie-break returns `high` and reddens here
        CHECK(low.index < high.index);
        (void)decoy;
    }
}

TEST_CASE("picking: the depth rule decides between a mesh hit and a point candidate (AC-10/D5)") {
    World w;
    const EditorCamera camera = testCamera();
    const Entity cube = makeMesh(w, Vec3::zero());  // front face z = 0.5, t = 9.5 from the eye

    SUBCASE("a light IN FRONT of the cube wins") {
        const Entity light = makePoint(w, Vec3{0.0F, 0.0F, 2.0F});  // eye distance 8 <= 9.5
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == light);
        CHECK(r.isPoint);
        (void)cube;
    }
    SUBCASE("a light BEHIND the cube loses to the cube") {
        const Entity light = makePoint(w, Vec3{0.0F, 0.0F, -2.0F});  // eye distance 12 > 9.5
        const PickResult r = pickEntity(w, camera, requestAt(ndcOf(camera, 1.0F, Vec3::zero())));
        CHECK(r.entity == cube);
        CHECK_FALSE(r.isPoint);
        (void)light;
    }
}

namespace {
// A TU-local component NO registerComponent call ever touches -- the positive control below.
struct NeverRegistered {
    int value = 0;
};
struct LogFixture {
    LogFixture() { engine::initLogging(engine::LogConfig{.level = engine::LogLevel::Trace, .console = false}); }
    ~LogFixture() { engine::shutdownLogging(); }
    LogFixture(const LogFixture&) = delete;
    LogFixture& operator=(const LogFixture&) = delete;
    LogFixture(LogFixture&&) = delete;
    LogFixture& operator=(LogFixture&&) = delete;
};
}  // namespace

TEST_CASE("picking: pickEntity emits NO log record on any path (AC-11/INV-5)") {
    const LogFixture fixture;  // declared FIRST: destructs LAST
    const engine::editor::LogSinkScope scope;
    std::vector<engine::editor::LogEntry> records;

    SUBCASE("a populated scene") {
        World w;
        const EditorCamera camera = testCamera();
        (void)makeMesh(w, Vec3::zero());
        (void)makeMesh(w, Vec3{2.0F, 0.0F, 0.0F});
        (void)makePoint(w, Vec3{-2.0F, 0.0F, 0.0F});
        (void)pickEntity(w, camera, requestAt(Vec2::zero()));
        (void)pickEntity(w, camera, requestAt(Vec2{0.9F, -0.9F}));  // a miss, too
        scope.sink()->take(records);
        CHECK(records.empty());
    }
    SUBCASE("an empty World") {
        const World w;
        (void)pickEntity(w, testCamera(), requestAt(Vec2::zero()));
        scope.sink()->take(records);
        CHECK(records.empty());
    }
    SUBCASE("a MOVED-FROM World") {
        // std::optional + reading back through source-> is what keeps bugprone-use-after-move from
        // flagging a deliberate moved-from assertion (the scene_bounds_test.cpp precedent).
        std::optional<World> source;
        source.emplace();
        const World movedTo(std::move(*source));
        (void)pickEntity(*source, testCamera(), requestAt(Vec2::zero()));
        scope.sink()->take(records);
        CHECK(records.empty());
        (void)movedTo;
    }
    SUBCASE("ANTI-VACUITY: the sink IS listening -- each<T> over an unregistered type DOES log") {
        // Without this arm, "zero records" would be green even if the callback had never been
        // installed. It is also the F15 asymmetry in one place: has/get are silent, each<T> is not.
        World w;
        const Entity e = w.create();
        CHECK_FALSE(w.has<NeverRegistered>(e));
        scope.sink()->take(records);
        CHECK(records.empty());
        w.each<NeverRegistered>([](Entity /*entity*/, NeverRegistered& /*value*/) {});
        std::vector<engine::editor::LogEntry> afterEach;
        scope.sink()->take(afterEach);
        CHECK_FALSE(afterEach.empty());
    }
}

TEST_CASE("picking: pickSelectionAction covers all sixteen rows of the D9 table (AC-12/D9)") {
    struct ActionRow {
        bool hit;
        bool ctrlOrCmd;
        bool shift;
        PickAction expected;
    };
    constexpr std::array<ActionRow, 8> ROWS{{
        {true, false, false, PickAction::Select},
        {true, true, false, PickAction::Toggle},
        {true, false, true, PickAction::Add},
        {true, true, true, PickAction::Toggle},    // Ctrl/Cmd BEFORE Shift
        {false, false, false, PickAction::Clear},  // the universal "click empty space to deselect"
        {false, true, false, PickAction::None},    // a modifier-held MISS never clears
        {false, false, true, PickAction::None},
        {false, true, true, PickAction::None},
    }};
    for (const ActionRow& row : ROWS) {
        CAPTURE(static_cast<int>(row.expected));
        CHECK(pickSelectionAction(row.hit, false, row.ctrlOrCmd, row.shift) == row.expected);
        CHECK(pickSelectionAction(row.hit, true, row.ctrlOrCmd, row.shift) == row.expected);
    }
}

TEST_CASE("picking: applyPickAction is the one place a PickAction becomes a Selection mutation") {
    const Entity a{1, 1};
    const Entity b{2, 1};
    const Entity c{3, 1};

    SUBCASE("Select replaces the whole selection") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        applyPickAction(selection, PickAction::Select, c);
        CHECK(selection.count() == 1);
        CHECK(selection.contains(c));
        CHECK(selection.primary() == c);
    }
    SUBCASE("Toggle appends an absent entity and it becomes primary") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        applyPickAction(selection, PickAction::Toggle, c);
        CHECK(selection.contains(c));
        CHECK(selection.primary() == c);
    }
    SUBCASE("Toggle removes an already-present entity") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        const std::size_t before = selection.count();
        applyPickAction(selection, PickAction::Toggle, b);
        CHECK_FALSE(selection.contains(b));
        CHECK(selection.count() == before - 1);
    }
    SUBCASE("Add appends an absent entity and it becomes primary") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        applyPickAction(selection, PickAction::Add, c);
        CHECK(selection.contains(c));
        CHECK(selection.primary() == c);
    }
    SUBCASE("Add on an already-present entity is a no-op (D9)") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        const std::size_t countBefore = selection.count();
        const Entity primaryBefore = selection.primary();
        applyPickAction(selection, PickAction::Add, a);
        CHECK(selection.count() == countBefore);
        CHECK(selection.primary() == primaryBefore);
    }
    SUBCASE("Clear empties the selection") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        applyPickAction(selection, PickAction::Clear, c);
        CHECK(selection.empty());
    }
    SUBCASE("None touches nothing") {
        Selection selection;
        selection.set(a);
        selection.add(b);
        const std::size_t countBefore = selection.count();
        const Entity primaryBefore = selection.primary();
        const std::vector<Entity> entitiesBefore(selection.entities().begin(), selection.entities().end());
        applyPickAction(selection, PickAction::None, c);
        CHECK(selection.count() == countBefore);
        CHECK(selection.primary() == primaryBefore);
        const std::vector<Entity> entitiesAfter(selection.entities().begin(), selection.entities().end());
        CHECK(entitiesAfter == entitiesBefore);
    }
}

// ================================================================================================
// task 3.1.5 (PK8-PK12): the reference pick arm, the invalid-box refusal, the two overloads agreeing,
// and the drop placement helper.
// ================================================================================================

namespace {
[[nodiscard]] Guid pickMeshGuid(std::uint64_t ordinal) { return Guid{ordinal, 0xC0FFEEULL}; }

// An entity holding a REFERENCE rather than a primitive selector.
[[nodiscard]] Entity makeReferenced(World& world, Vec3 position, Guid mesh, std::uint32_t meshIndex) {
    const Entity e = world.create();
    world.add<Transform>(e, Transform{.position = position});
    world.add<MeshRenderer>(e, MeshRenderer{.mesh = mesh, .meshIndex = meshIndex});
    return e;
}

// task F.1.1: a closed box as triangles. One section of eight corners (scene_bounds' aabbCorner order, bit 0 x,
// bit 1 y, bit 2 z), twelve triangles wound counter-clockwise seen from OUTSIDE (from INSIDE when `inward`), one
// submesh. Each face is a cyclic quad of corner indices, split on its first corner, and the winding is decided
// by the face's outward axis rather than by hand, so no triangle is wound the wrong way by a typo.
void appendBox(PickMeshGeometry& geometry, const Aabb& box, std::uint32_t meshIndex, std::uint32_t materialIndex,
               bool inward) {
    struct Face {
        std::array<std::uint32_t, 4> corners;
        Vec3 outward;
    };
    const std::array<Face, 6> faces{{{{1, 3, 7, 5}, Vec3{1.0F, 0.0F, 0.0F}},
                                     {{0, 2, 6, 4}, Vec3{-1.0F, 0.0F, 0.0F}},
                                     {{2, 3, 7, 6}, Vec3{0.0F, 1.0F, 0.0F}},
                                     {{0, 1, 5, 4}, Vec3{0.0F, -1.0F, 0.0F}},
                                     {{4, 5, 7, 6}, Vec3{0.0F, 0.0F, 1.0F}},
                                     {{0, 1, 3, 2}, Vec3{0.0F, 0.0F, -1.0F}}}};
    const auto firstVertex = static_cast<std::uint32_t>(geometry.positions.size());
    const auto firstIndex = static_cast<std::uint32_t>(geometry.indices.size());
    for (std::size_t i = 0; i < 8; ++i) {
        geometry.positions.push_back(engine::editor::aabbCorner(box, i));
    }
    const auto at = [&](std::uint32_t corner) { return geometry.positions[firstVertex + corner]; };
    for (const Face& face : faces) {
        for (std::size_t k = 1; k + 1 < 4; ++k) {
            const std::uint32_t a = face.corners[0];
            std::uint32_t b = face.corners[k];
            std::uint32_t c = face.corners[k + 1];
            const float facing = engine::dot(engine::cross(at(b) - at(a), at(c) - at(a)), face.outward);
            if ((facing < 0.0F) != inward) {
                std::swap(b, c);
            }
            geometry.indices.insert(geometry.indices.end(), {a, b, c});
        }
    }
    geometry.sections.push_back(PickSection{.firstVertex = firstVertex, .vertexCount = 8});
    geometry.submeshes.push_back(
        PickSubmesh{.sourceMeshIndex = meshIndex,
                    .section = static_cast<std::uint32_t>(geometry.sections.size() - 1),
                    .firstIndex = firstIndex,
                    .indexCount = static_cast<std::uint32_t>(geometry.indices.size()) - firstIndex,
                    .materialIndex = materialIndex});
}

[[nodiscard]] PickMeshGeometry boxGeometry(const Aabb& box, std::uint32_t meshIndex, bool inward = false) {
    PickMeshGeometry geometry;
    appendBox(geometry, box, meshIndex, PICK_NO_MATERIAL, inward);
    return geometry;
}

// Two boxes at the ENDS of `outer` (each `slabWidth` wide in x, the full extent in y and z), nothing between:
// a wide, mostly empty box, as a rowboat's paddles are. Both submeshes carry `meshIndex`.
[[nodiscard]] PickMeshGeometry slabsGeometry(const Aabb& outer, float slabWidth, std::uint32_t meshIndex) {
    PickMeshGeometry geometry;
    appendBox(geometry, Aabb{outer.min, Vec3{outer.min.x + slabWidth, outer.max.y, outer.max.z}}, meshIndex,
              PICK_NO_MATERIAL, false);
    appendBox(geometry, Aabb{Vec3{outer.max.x - slabWidth, outer.min.y, outer.min.z}, outer.max}, meshIndex,
              PICK_NO_MATERIAL, false);
    return geometry;
}

// A flat quad in z = 0 as two triangles, wound clockwise as the eye (on +Z) sees it when `clockwise`.
[[nodiscard]] PickMeshGeometry quadGeometry(float half, bool clockwise, std::uint8_t ownDoubleSided) {
    PickMeshGeometry geometry;
    geometry.positions = {Vec3{-half, -half, 0.0F}, Vec3{half, -half, 0.0F}, Vec3{half, half, 0.0F},
                          Vec3{-half, half, 0.0F}};
    geometry.indices =
        clockwise ? std::vector<std::uint32_t>{0, 3, 2, 0, 2, 1} : std::vector<std::uint32_t>{0, 1, 2, 0, 2, 3};
    geometry.sections.push_back(PickSection{.firstVertex = 0, .vertexCount = 4});
    geometry.submeshes.push_back(
        PickSubmesh{.sourceMeshIndex = 0, .section = 0, .firstIndex = 0, .indexCount = 6, .materialIndex = 0});
    geometry.materialDoubleSided = {ownDoubleSided};
    return geometry;
}

// The request every F.1.1 case builds: the lookups named explicitly, in declaration order.
[[nodiscard]] PickRequest meshRequest(Vec2 ndc, const MeshBoundsLookup* bounds, const PickGeometryLookup* geometry) {
    return PickRequest{.ndc = ndc,
                       .aspect = 1.0F,
                       .viewportSizePoints = VIEWPORT_POINTS,
                       .meshBounds = bounds,
                       .meshGeometry = geometry};
}
}  // namespace

TEST_CASE("picking: a LARGE mesh is picked where the old half-unit box missed (PK8)") {
    // S31's witness: a localBoundsFor that answered primitiveLocalBounds(0) on the reference arm makes
    // this click a miss. The click lands 3 units off the entity's origin, well outside [-0.5, 0.5]^3
    // and well inside the referenced box.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 4.0F / 3.0F;
    World world;
    const Entity e = makeReferenced(world, Vec3::zero(), pickMeshGuid(1), 0);

    MeshBoundsLookup lookup;
    const Aabb big{Vec3{-4.0F, -4.0F, -1.0F}, Vec3{4.0F, 4.0F, 1.0F}};
    lookup.set(MeshBoundsKey{pickMeshGuid(1), 0}, big);
    PickGeometryLookup geometry;  // task F.1.1: the triangles beside the box
    geometry.setMesh(pickMeshGuid(1), boxGeometry(big, 0));

    const PickRequest request{.ndc = ndcOf(camera, ASPECT, Vec3{3.0F, 0.0F, 0.0F}),
                              .aspect = ASPECT,
                              .viewportSizePoints = VIEWPORT_POINTS,
                              .meshBounds = &lookup,
                              .meshGeometry = &geometry};

    SUBCASE("with the lookup published, the big box is hit") {
        const PickResult result = pickEntity(world, camera, request);
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK_FALSE(result.isPoint);
    }
    SUBCASE("the SAME click against the cube's box would be a mesh miss") {
        // The control: the identical entity as a PRIMITIVE, whose box really is [-0.5, 0.5]^3.
        World primitiveWorld;
        (void)makeMesh(primitiveWorld, Vec3::zero());
        const PickResult result = pickEntity(primitiveWorld, camera, request);
        CHECK_FALSE(result.hit());
    }
}

TEST_CASE("picking: an UNRESOLVED reference falls through to the screen disc (PK9)") {
    // AC-34: an entity mid-load stays selectable. The mesh arm must NOT return unconditionally, or a
    // dropped model is unclickable for the whole of its load and the user cannot undo it by selecting
    // it.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 4.0F / 3.0F;
    World world;
    const Entity loading = makeReferenced(world, Vec3::zero(), pickMeshGuid(1), 0);

    const PickRequest request{
        .ndc = ndcOf(camera, ASPECT, Vec3::zero()), .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS};

    SUBCASE("no lookup at all") {
        const PickResult result = pickEntity(world, camera, request);
        REQUIRE(result.hit());
        CHECK(result.entity == loading);
        CHECK(result.isPoint);  // the DISC, exactly as a light is picked
    }
    SUBCASE("a lookup that does not hold this guid") {
        MeshBoundsLookup lookup;
        lookup.set(MeshBoundsKey{pickMeshGuid(9), 0}, Aabb{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}});
        PickRequest withLookup = request;
        withLookup.meshBounds = &lookup;
        const PickResult result = pickEntity(world, camera, withLookup);
        REQUIRE(result.hit());
        CHECK(result.entity == loading);
        CHECK(result.isPoint);
    }
    SUBCASE("...and a click well outside the disc still misses, so the disc is a DISC") {
        const PickRequest far{.ndc = offsetNdcByPoints(request.ndc, Vec2{120.0F, 0.0F}, VIEWPORT_POINTS),
                              .aspect = ASPECT,
                              .viewportSizePoints = VIEWPORT_POINTS};
        CHECK_FALSE(pickEntity(world, camera, far).hit());
    }
    SUBCASE("once the box IS published, the same entity is picked as a MESH") {
        MeshBoundsLookup lookup;
        const Aabb unit{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}};
        lookup.set(MeshBoundsKey{pickMeshGuid(1), 0}, unit);
        PickGeometryLookup geometry;  // task F.1.1: resolved means the box AND the triangles
        geometry.setMesh(pickMeshGuid(1), boxGeometry(unit, 0));
        PickRequest withLookup = request;
        withLookup.meshBounds = &lookup;
        withLookup.meshGeometry = &geometry;
        const PickResult result = pickEntity(world, camera, withLookup);
        REQUIRE(result.hit());
        CHECK(result.entity == loading);
        CHECK_FALSE(result.isPoint);
    }
}

TEST_CASE("picking: an INVALID box is a miss and leaves outT untouched (PK10)") {
    float t = 12345.0F;
    SUBCASE("min > max on one axis") {
        const Aabb inverted{Vec3{1.0F, -0.5F, -0.5F}, Vec3{-1.0F, 0.5F, 0.5F}};
        CHECK_FALSE(inverted.valid());
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, inverted, t));
    }
    SUBCASE("Aabb::empty()'s inverted sentinel") {
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, Aabb::empty(), t));
    }
    SUBCASE("a non-finite corner") {
        const Aabb infinite{Vec3{-INF_F, -0.5F, -0.5F}, Vec3{0.5F, 0.5F, 0.5F}};
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, infinite, t));
        const Aabb nanBox{Vec3{QUIET_NAN, -0.5F, -0.5F}, Vec3{0.5F, 0.5F, 0.5F}};
        CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, nanBox, t));
    }
    CHECK(t == 12345.0F);
}

TEST_CASE("picking: the half-extent overload DELEGATES to the Aabb one, answer for answer (PK11)") {
    // The half-extent overload's own published battery above is UNMOVED -- that is the first half of
    // AC-32. This is the second: the two forms cannot drift, because there is only one slab ladder.
    const std::array<Vec3, 6> origins{Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -10.0F}, Vec3{0.0F, 0.0F, 0.0F},
                                      Vec3{2.0F, 0.0F, 10.0F}, Vec3{0.25F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, 0.5F}};
    const std::array<Vec3, 3> directions{Vec3{0.0F, 0.0F, -1.0F}, Vec3{0.0F, 0.0F, 1.0F},
                                         engine::normalize(Vec3{1.0F, 1.0F, 1.0F})};
    for (const float h : {0.5F, 1.0F, 3.0F}) {
        const Aabb box{Vec3{-h, -h, -h}, Vec3{h, h, h}};
        for (const Vec3 origin : origins) {
            for (const Vec3 direction : directions) {
                float viaExtent = -1.0F;
                float viaBox = -2.0F;
                const bool hitExtent = rayLocalBoxHit(origin, direction, h, viaExtent);
                const bool hitBox = rayLocalBoxHit(origin, direction, box, viaBox);
                CHECK(hitExtent == hitBox);
                if (hitExtent) {
                    CHECK(viaExtent == viaBox);
                }
            }
        }
    }
    // ...and the half-extent form keeps its STRICTER precondition: h <= 0 is refused before a box
    // exists, where the Aabb form would happily accept the point box {0,0,0}..{0,0,0}.
    float t = 0.0F;
    CHECK_FALSE(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, 0.0F, t));
    CHECK(rayLocalBoxHit(Vec3{0.0F, 0.0F, 10.0F}, Vec3{0.0F, 0.0F, -1.0F}, Aabb{Vec3::zero(), Vec3::zero()}, t));
}

TEST_CASE("picking: dropPlacementPoint's four arms, and it is TOTAL (PK12)") {
    using engine::editor::DROP_FALLBACK_DISTANCE;
    using engine::editor::dropPlacementPoint;

    SUBCASE("arm 4: a downward ray meets y = 0 at the expected point") {
        const Ray ray{.origin = Vec3{2.0F, 10.0F, -3.0F}, .direction = engine::normalize(Vec3{0.0F, -1.0F, 0.0F})};
        const Vec3 point = dropPlacementPoint(ray);
        CHECK(std::abs(point.y) < EPS);
        CHECK(std::abs(point.x - 2.0F) < EPS);
        CHECK(std::abs(point.z - (-3.0F)) < EPS);
    }
    SUBCASE("arm 2: PARALLEL to the ground plane -> the fixed fallback distance") {
        const Ray ray{.origin = Vec3{0.0F, 5.0F, 0.0F}, .direction = Vec3{0.0F, 0.0F, -1.0F}};
        const Vec3 point = dropPlacementPoint(ray);
        CHECK(std::abs(point.y - 5.0F) < EPS);  // still at the eye's height -- the plane is never met
        CHECK(std::abs(point.z - (-DROP_FALLBACK_DISTANCE)) < EPS);
    }
    SUBCASE("arm 3: the plane is BEHIND the eye -> the same fallback, never a negative t") {
        // Looking UP from above the plane: t = -10/+1 = -10, which arm 3 rejects. A body that returned
        // origin + dir * t unconditionally (S30) lands 10 units BEHIND the camera, under the floor.
        const Ray ray{.origin = Vec3{0.0F, 10.0F, 0.0F}, .direction = Vec3{0.0F, 1.0F, 0.0F}};
        const Vec3 point = dropPlacementPoint(ray);
        CHECK(std::abs(point.y - (10.0F + DROP_FALLBACK_DISTANCE)) < EPS);
        CHECK(point.y > ray.origin.y);  // IN FRONT of the eye, which the rejected t is not
    }
    SUBCASE("arm 1: an unbuildable (zero) direction -> the ray origin") {
        const Ray ray{.origin = Vec3{7.0F, 8.0F, 9.0F}, .direction = Vec3::zero()};
        CHECK(dropPlacementPoint(ray) == Vec3{7.0F, 8.0F, 9.0F});
    }
    SUBCASE("arm 4's finiteness re-check: a finite t can still produce an infinite point") {
        const Ray ray{.origin = Vec3{0.0F, 1.0e30F, 0.0F}, .direction = engine::normalize(Vec3{1.0F, -1.0e-20F, 0.0F})};
        const Vec3 point = dropPlacementPoint(ray);
        CHECK(std::isfinite(point.x));
        CHECK(std::isfinite(point.y));
        CHECK(std::isfinite(point.z));
    }
    SUBCASE("every result is FINITE, including from the four NDC corners of a real viewport") {
        const EditorCamera camera = testCamera();
        constexpr float ASPECT = 4.0F / 3.0F;
        for (const Vec2 ndc :
             {Vec2{-1.0F, -1.0F}, Vec2{1.0F, -1.0F}, Vec2{-1.0F, 1.0F}, Vec2{1.0F, 1.0F}, Vec2{0.0F, 0.0F}}) {
            const Vec3 point = dropPlacementPoint(viewportRay(camera, ndc, ASPECT));
            CHECK(std::isfinite(point.x));
            CHECK(std::isfinite(point.y));
            CHECK(std::isfinite(point.z));
        }
    }
}

// ---- task E.1.3: the orthographic arms ----------------------------------------------------------

namespace {

constexpr auto ORTHO = engine::editor::ProjectionMode::Orthographic;

// testCamera(), switched to the parallel lens. Same closed-form pose: position {0,0,10},
// forward {0,0,-1}, right {1,0,0}, up {0,1,0}.
[[nodiscard]] EditorCamera orthoCamera() {
    EditorCamera camera = testCamera();
    camera.setProjectionMode(ORTHO);
    return camera;
}

}  // namespace

TEST_CASE("picking: an ORTHO ray is PARALLEL -- one direction, many origins (PK13)") {
    // The defining property of the parallel arm, and the exact inverse of the perspective one, where
    // the origin is shared and the direction varies. Seed S7 drops the arm entirely; this is what
    // catches it, because the perspective ray's directions genuinely differ between these two ndc.
    const EditorCamera camera = orthoCamera();
    constexpr float ASPECT = 4.0F / 3.0F;
    const Ray centre = viewportRay(camera, Vec2{0.0F, 0.0F}, ASPECT);
    const Ray corner = viewportRay(camera, Vec2{0.8F, -0.6F}, ASPECT);

    SUBCASE("the DIRECTIONS are equal, and both are forward()") {
        CHECK(std::abs(centre.direction.x - corner.direction.x) < 1.0e-6F);
        CHECK(std::abs(centre.direction.y - corner.direction.y) < 1.0e-6F);
        CHECK(std::abs(centre.direction.z - corner.direction.z) < 1.0e-6F);
        CHECK(std::abs(centre.direction.z - (-1.0F)) < 1.0e-6F);
    }
    SUBCASE("the ORIGINS differ, by exactly right*(ndc.x*halfW) + up*(ndc.y*halfH)") {
        // Read off the CAMERA, not recomputed from viewportRay's own formula -- the GR8 rule.
        const float halfH = camera.orthoHalfHeight();
        const float halfW = halfH * ASPECT;
        const Vec3 expected = camera.position() + (camera.right() * (0.8F * halfW)) + (camera.up() * (-0.6F * halfH));
        CHECK(std::abs(corner.origin.x - expected.x) < 1.0e-4F);
        CHECK(std::abs(corner.origin.y - expected.y) < 1.0e-4F);
        CHECK(std::abs(corner.origin.z - expected.z) < 1.0e-4F);
        // ...and they really are different origins, which is the half a shared-origin ray would fail.
        CHECK(engine::length(corner.origin - centre.origin) > 1.0F);
        // The CENTRE ray still starts at the eye, in both modes.
        CHECK(engine::length(centre.origin - camera.position()) < 1.0e-4F);
    }
    SUBCASE("anti-vacuity: under PERSPECTIVE the SAME two ndc give DIFFERENT directions") {
        const EditorCamera persp = testCamera();
        const Ray pCentre = viewportRay(persp, Vec2{0.0F, 0.0F}, ASPECT);
        const Ray pCorner = viewportRay(persp, Vec2{0.8F, -0.6F}, ASPECT);
        CHECK(engine::length(pCorner.direction - pCentre.direction) > 0.1F);
        CHECK(engine::length(pCorner.origin - pCentre.origin) < 1.0e-6F);  // ...and ONE origin
    }
}

TEST_CASE("picking: the ortho clip gate, and the ACCEPTED asymmetry with perspective (PK14)") {
    // Seed S6 puts the perspective `w` test in the ortho arm, where it is vacuous -- so it would
    // accept a point behind the eye. The first two arms catch that; the third RECORDS the one-sided
    // difference the two gates genuinely have, so it is a documented property rather than a surprise.
    const EditorCamera camera = orthoCamera();
    constexpr float ASPECT = 1.0F;
    const Mat4 orthoViewProj = camera.projectionMatrix(ASPECT) * camera.viewMatrix();
    const EditorCamera persp = testCamera();
    const Mat4 perspViewProj = persp.projectionMatrix(ASPECT) * persp.viewMatrix();

    SUBCASE("a point IN FRONT is accepted, and lands near the image centre") {
        Vec2 out{};
        CHECK(projectToViewport(orthoViewProj, ORTHO, Vec3::zero(), VIEWPORT_POINTS, out));
        CHECK(std::abs(out.x - (VIEWPORT_POINTS.x * 0.5F)) < 1.0F);
        CHECK(std::abs(out.y - (VIEWPORT_POINTS.y * 0.5F)) < 1.0F);
    }
    SUBCASE("a point BEHIND the eye is REFUSED, and out is left untouched") {
        // The eye is at z = +10 looking down -Z, so z = +50 is well behind it.
        Vec2 out{12345.0F, 54321.0F};
        CHECK_FALSE(projectToViewport(orthoViewProj, ORTHO, Vec3{0.0F, 0.0F, 50.0F}, VIEWPORT_POINTS, out));
        CHECK(out.x == 12345.0F);
        CHECK(out.y == 54321.0F);
    }
    SUBCASE("THE ASYMMETRY: a point between the eye and nearPlane is accepted in PERSPECTIVE and refused in ORTHO") {
        // Perspective's `w > 0` means "in front of the EYE"; ortho's `z > 0` means "beyond the NEAR
        // PLANE". Both are correct for their own mode and they are NOT equivalent. This is recorded
        // rather than fixed: making the perspective gate z-based too is 2.3.2's contract to change.
        // nearPlane is 0.1 by default, so 0.05 in front of the eye is inside the band.
        const Vec3 tooClose{0.0F, 0.0F, camera.position().z - 0.05F};
        Vec2 orthoOut{};
        Vec2 perspOut{};
        CHECK(projectToViewport(perspViewProj, PERSP, tooClose, VIEWPORT_POINTS, perspOut));
        CHECK_FALSE(projectToViewport(orthoViewProj, ORTHO, tooClose, VIEWPORT_POINTS, orthoOut));
    }
    SUBCASE("clipSegmentToNearPlane's ortho arm agrees with the same gate") {
        // Both endpoints behind -> the whole segment is refused; both in front -> untouched.
        Vec4 behindA = orthoViewProj * engine::toVec4(Vec3{0.0F, 0.0F, 50.0F}, 1.0F);
        Vec4 behindB = orthoViewProj * engine::toVec4(Vec3{1.0F, 0.0F, 40.0F}, 1.0F);
        CHECK_FALSE(clipSegmentToNearPlane(behindA, behindB, ORTHO));

        Vec4 frontA = orthoViewProj * engine::toVec4(Vec3{0.0F, 0.0F, 0.0F}, 1.0F);
        Vec4 frontB = orthoViewProj * engine::toVec4(Vec3{1.0F, 0.0F, -1.0F}, 1.0F);
        const Vec4 frontACopy = frontA;
        CHECK(clipSegmentToNearPlane(frontA, frontB, ORTHO));
        CHECK(frontA.x == frontACopy.x);  // an endpoint already in front is left UNTOUCHED
        CHECK(frontA.z == frontACopy.z);
    }
}

TEST_CASE("picking: ortho picking, and the ray-origin depth fix (PK15)") {
    const EditorCamera camera = orthoCamera();
    constexpr float ASPECT = 1.0F;

    SUBCASE("a centre click hits a box AT THE PIVOT in ortho") {
        World world;
        const Entity cube = makeMesh(world, Vec3::zero());
        const PickResult hit =
            pickEntity(world, camera,
                       PickRequest{.ndc = Vec2{0.0F, 0.0F}, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS});
        CHECK(hit.hit());
        CHECK(hit.entity == cube);
        CHECK_FALSE(hit.isPoint);
    }
    SUBCASE("a box BEHIND the eye is NOT picked -- the entry-hits-only rule does it, unchanged") {
        // t is measured from the eye PLANE rather than the eye POINT in ortho, so geometry behind it
        // yields t < 0 and rayLocalBoxHit's `tMin > 0` correctly misses. No change was needed there.
        World world;
        (void)makeMesh(world, Vec3{0.0F, 0.0F, 50.0F});
        const PickResult hit =
            pickEntity(world, camera,
                       PickRequest{.ndc = Vec2{0.0F, 0.0F}, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS});
        CHECK_FALSE(hit.hit());
    }
    SUBCASE("an OFF-CENTRE click hits the box under IT, not the one at the pivot") {
        // The property that only a parallel ray has: in ortho, what is under the cursor is decided by
        // the ORIGIN offset, not by a spreading direction.
        World world;
        const Entity centre = makeMesh(world, Vec3::zero());
        const Entity offset = makeMesh(world, Vec3{2.0F, 0.0F, 0.0F});
        const Vec2 ndc = ndcOf(camera, ASPECT, Vec3{2.0F, 0.0F, 0.0F});
        const PickResult hit =
            pickEntity(world, camera, PickRequest{.ndc = ndc, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS});
        CHECK(hit.hit());
        CHECK(hit.entity == offset);
        CHECK(hit.entity != centre);
    }
    SUBCASE("the ray-origin depth CHANGES A PICK OUTCOME in ortho -- seed S9's discriminator") {
        // ADDED BY THE SABOTAGE MATRIX: the first draft of this case asserted the change was a no-op
        // in perspective and never built a scene where it mattered in ortho, so seeding
        // camera.position() back in reddened NOTHING. The `distance` field is read in exactly one
        // place -- pickEntity's point-vs-mesh depth arbitration, `point.distance <= mesh.distance` --
        // so a discriminator needs a POINT candidate and a MESH candidate competing for one click.
        //
        // In ortho the ray origin is offset laterally to the click, so for an OFF-AXIS entity the two
        // spellings differ by the whole lateral offset:
        //   correct: |(6,0,0) - (6,0,10)| = 10.0     -- the point is IN FRONT of the mesh, and wins
        //   seeded : |(6,0,0) - (0,0,10)| = 11.66    -- now further than the mesh at ~11.5, and loses
        // The user clicks a light sitting clearly in front of a wall and selects the wall.
        World world;
        const Entity light = makePoint(world, Vec3{6.0F, 0.0F, 0.0F});
        const Entity wall = makeMesh(world, Vec3{6.0F, 0.0F, -2.0F});
        const Vec2 ndc = ndcOf(camera, ASPECT, Vec3{6.0F, 0.0F, 0.0F});
        const PickResult hit =
            pickEntity(world, camera, PickRequest{.ndc = ndc, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS});
        REQUIRE(hit.hit());
        CHECK(hit.entity == light);  // the NEARER candidate, measured from the ray's own origin
        CHECK(hit.isPoint);
        CHECK(hit.entity != wall);
        // Anti-vacuity: the mesh really was a competing candidate rather than a miss.
        World meshOnly;
        const Entity onlyWall = makeMesh(meshOnly, Vec3{6.0F, 0.0F, -2.0F});
        const PickResult meshHit = pickEntity(
            meshOnly, camera, PickRequest{.ndc = ndc, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS});
        REQUIRE(meshHit.hit());
        CHECK(meshHit.entity == onlyWall);
        // ...and the two distances really do straddle, which is what makes the seed flip the verdict.
        CHECK(hit.distance < meshHit.distance);
    }
    SUBCASE("the eye -> ray.origin change is a PROVABLE NO-OP in perspective") {
        // Seed S9 puts camera.position() back in the point-pick depth. In perspective viewportRay
        // returns .origin = camera.position() on EVERY path, so the two spellings are the same value
        // -- asserted here directly, over several ndc including the unbuildable one, so the seed's
        // "green in perspective" half is recorded rather than assumed.
        const EditorCamera persp = testCamera();
        for (const Vec2 ndc : {Vec2{0.0F, 0.0F}, Vec2{0.9F, -0.9F}, Vec2{-0.4F, 0.7F}, Vec2{QUIET_NAN, 0.0F}}) {
            CAPTURE(ndc.x);
            CAPTURE(ndc.y);
            const Ray ray = viewportRay(persp, ndc, 1.0F);
            CHECK(ray.origin.x == persp.position().x);
            CHECK(ray.origin.y == persp.position().y);
            CHECK(ray.origin.z == persp.position().z);
        }
        // ...and in ORTHO it is genuinely different, which is why the change had to be made.
        const Ray orthoRay = viewportRay(camera, Vec2{0.9F, -0.9F}, 1.0F);
        CHECK(engine::length(orthoRay.origin - camera.position()) > 1.0F);
    }
}

TEST_CASE("picking: viewportRay's ortho arm has THREE finiteness guards (PK16)") {
    // Every one returns the documented unbuildable ray -- a ZERO direction with the origin at the eye
    // -- rather than a NaN ray a consumer would carry into a box test.
    const Ray reference = viewportRay(orthoCamera(), Vec2{0.0F, 0.0F}, 1.0F);
    REQUIRE(engine::lengthSquared(reference.direction) > 0.0F);  // anti-vacuity: the good case builds

    SUBCASE("GUARD 1 -- a NaN fov poisons orthoHalfHeight (distance * tan(fovY/2))") {
        // clampState deliberately leaves a directly-set NaN in fovYValue for stateIsFinite() to sweep
        // on the NEXT update(), so this state is reachable between a setFovYRadians and a frame.
        EditorCamera camera = orthoCamera();
        camera.setFovYRadians(QUIET_NAN);
        REQUIRE_FALSE(std::isfinite(camera.orthoHalfHeight()));  // the poison really landed
        const Ray ray = viewportRay(camera, Vec2{0.5F, 0.5F}, 1.0F);
        CHECK(engine::lengthSquared(ray.direction) == 0.0F);
    }
    SUBCASE("GUARDS 2 AND 3 -- a NaN yaw poisons BOTH the origin and forward()") {
        // normalizeOrZero returns NaN, NOT zero, for a NaN input, so the DIRECTION needs its own test
        // before it -- not only the origin.
        EditorCamera camera = orthoCamera();
        camera.setYaw(QUIET_NAN);
        REQUIRE_FALSE(std::isfinite(camera.forward().x));
        const Ray ray = viewportRay(camera, Vec2{0.5F, 0.5F}, 1.0F);
        CHECK(engine::lengthSquared(ray.direction) == 0.0F);
        // EXACTLY zero, component by component -- not merely "not the right answer". Without the
        // direction guard normalizeOrZero would hand back NaN, whose lengthSquared is also not > 0,
        // so the assertion above alone does NOT distinguish the two.
        CHECK(ray.direction.x == 0.0F);
        CHECK(ray.direction.y == 0.0F);
        CHECK(ray.direction.z == 0.0F);
    }
    SUBCASE("the SHARED guard above the branch -- a non-finite ndc or aspect") {
        const EditorCamera camera = orthoCamera();
        for (const Vec2 ndc : {Vec2{QUIET_NAN, 0.0F}, Vec2{0.0F, INF_F}}) {
            CAPTURE(ndc.x);
            CAPTURE(ndc.y);
            const Ray ray = viewportRay(camera, ndc, 1.0F);
            CHECK(engine::lengthSquared(ray.direction) == 0.0F);
            CHECK(ray.origin.z == camera.position().z);  // the origin is still the eye
        }
        for (const float aspect : {QUIET_NAN, INF_F, 0.0F, -1.0F}) {
            CAPTURE(aspect);
            CHECK(engine::lengthSquared(viewportRay(camera, Vec2{0.0F, 0.0F}, aspect).direction) == 0.0F);
        }
    }
}

// ---- task E.2.3: the icon arm ---------------------------------------------------------------

namespace {

// A light at `position`: a Transform plus one light component, so viewportIconFor answers for it and
// the pick's icon arm makes it a candidate.
[[nodiscard]] Entity makePointLight(World& world, Vec3 position) {
    const Entity e = world.create();
    world.add<Transform>(e, Transform{.position = position});
    world.add<engine::PointLight>(e, engine::PointLight{});
    return e;
}

// A cube four world units across, so a click 15 points off its centre is still comfortably on it
// while being well outside the icon's 11-point disc.
[[nodiscard]] Entity makeBigCube(World& world, Vec3 position) {
    return makeMesh(world, position, Quat::identity(), Vec3{4.0F, 4.0F, 4.0F});
}

}  // namespace

TEST_CASE("picking: a visible icon wins a click even with a NEARER mesh under it (PK17)") {
    // THE HEADLINE D9 CLAIM. 2.3.2's D5 depth rule justified itself entirely by the marker being
    // INVISIBLE; this task draws the icon, so the premise is gone and the icon wins outright.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;
    World world;
    const Entity cube = makeBigCube(world, Vec3::zero());                 // spans z in [-2, 2]
    const Entity light = makePointLight(world, Vec3{0.0F, 0.0F, -5.0F});  // BEHIND it

    const Vec2 centre = ndcOf(camera, ASPECT, Vec3{0.0F, 0.0F, -5.0F});

    SUBCASE("the click on the icon selects the LIGHT, not the cube in front of it") {
        const PickResult result = pickEntity(world, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == light);
        CHECK(result.isPoint);
    }
    SUBCASE("anti-vacuity 1: a click OFF the icon still selects the cube") {
        const Vec2 offIcon = offsetNdcByPoints(centre, Vec2{15.0F, 0.0F}, VIEWPORT_POINTS);
        const PickResult result = pickEntity(world, camera, requestAt(offIcon));
        REQUIRE(result.hit());
        CHECK(result.entity == cube);
        CHECK_FALSE(result.isPoint);
    }
    SUBCASE("anti-vacuity 2: the SAME click with the arm disabled selects the cube") {
        PickRequest request = requestAt(centre);
        request.iconRadiusPoints = 0.0F;
        const PickResult result = pickEntity(world, camera, request);
        REQUIRE(result.hit());
        CHECK(result.entity == cube);
        CHECK_FALSE(result.isPoint);
    }
    SUBCASE("the icon clause is FIRST: it beats a NEARER point candidate, not only a nearer mesh") {
        // ADDED BY THE SABOTAGE PASS, and the reason is worth keeping: with only the two arms above,
        // moving `if (icon.hit()) return icon;` BELOW D5's point rule changed nothing, because that
        // rule refuses a point candidate that is BEHIND the mesh and the fall-through then reached
        // the icon clause anyway. The order is only observable when the point rule would WIN.
        //
        // So: a Transform-only empty NEARER than the cube (which D5 elects over the cube), plus the
        // light behind it. Created FIRST so it takes the lower index and therefore wins the point
        // arm's own tie-break -- both candidates project to the same screen point.
        World ordered;
        const Entity empty = makePoint(ordered, Vec3{0.0F, 0.0F, 5.0F});
        const Entity cubeBehind = makeBigCube(ordered, Vec3::zero());
        const Entity lightBehind = makePointLight(ordered, Vec3{0.0F, 0.0F, -5.0F});
        const PickResult result = pickEntity(ordered, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == lightBehind);
        CHECK_FALSE(result.entity == empty);
        CHECK_FALSE(result.entity == cubeBehind);
        // ...and the control: with the arm disabled, D5's rule really does elect the NEARER empty,
        // which is what makes the assertion above a statement about the clause ORDER.
        PickRequest disabled = requestAt(centre);
        disabled.iconRadiusPoints = 0.0F;
        const PickResult fallback = pickEntity(ordered, camera, disabled);
        REQUIRE(fallback.hit());
        CHECK(fallback.entity == empty);
    }
}

TEST_CASE("picking: the new rule is ICON-ONLY -- D5's depth rule is unchanged otherwise (PK18)") {
    // The seed this catches: "the icon clause was written above the point clause for EVERYTHING".
    // A Transform-only empty draws no icon, so it must still lose to the wall in front of it.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;
    World world;
    const Entity cube = makeBigCube(world, Vec3::zero());
    const Entity empty = makePoint(world, Vec3{0.0F, 0.0F, -5.0F});

    const Vec2 centre = ndcOf(camera, ASPECT, Vec3{0.0F, 0.0F, -5.0F});
    const PickResult result = pickEntity(world, camera, requestAt(centre));
    REQUIRE(result.hit());
    CHECK(result.entity == cube);
    CHECK_FALSE(result.isPoint);
    CHECK_FALSE(result.entity == empty);
}

TEST_CASE("picking: the icon's radius is honoured, and it is WIDER than the point disc (PK19)") {
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;
    World world;
    const Entity light = makePointLight(world, Vec3::zero());
    const Vec2 centre = ndcOf(camera, ASPECT, Vec3::zero());

    const auto hitAt = [&](float offsetPoints) {
        return pickEntity(world, camera,
                          requestAt(offsetNdcByPoints(centre, Vec2{offsetPoints, 0.0F}, VIEWPORT_POINTS)));
    };

    constexpr float EPSILON_POINTS = 0.25F;
    SUBCASE("just inside the icon radius: a hit") {
        const PickResult result = hitAt(VIEWPORT_ICON_HALF_POINTS - EPSILON_POINTS);
        REQUIRE(result.hit());
        CHECK(result.entity == light);
    }
    SUBCASE("just outside it: a miss") { CHECK_FALSE(hitAt(VIEWPORT_ICON_HALF_POINTS + EPSILON_POINTS).hit()); }
    SUBCASE("past the POINT radius but inside the ICON radius: still a hit") {
        // The inequality VI11 and picking.hpp's own static_assert are about: the point arm has already
        // given up here, and the icon arm has not.
        const PickResult result = hitAt(POINT_PICK_RADIUS_POINTS + EPSILON_POINTS);
        REQUIRE(result.hit());
        CHECK(result.entity == light);
        // ...and with the icon arm disabled the SAME click is a miss, which is what makes the arm
        // above the discriminator rather than the point disc.
        PickRequest disabled = requestAt(
            offsetNdcByPoints(centre, Vec2{POINT_PICK_RADIUS_POINTS + EPSILON_POINTS, 0.0F}, VIEWPORT_POINTS));
        disabled.iconRadiusPoints = 0.0F;
        CHECK_FALSE(pickEntity(world, camera, disabled).hit());
    }
}

TEST_CASE("picking: iconRadiusPoints of 0, -1 and NaN each disable the arm entirely (PK20)") {
    // The NaN arm is about a NaN RADIUS, and the OUTER `iconRadiusPoints > 0.0F` gate is what refuses
    // it: NaN > 0 is false, so the whole arm is skipped. A NaN DISTANCE is a different question and is
    // UNREACHABLE through pickEntity -- projectToViewport refuses a non-finite projection, so the
    // screen point is finite whenever the gate runs -- which is why that half is held by the gate's
    // SPELLING (`d <= radius`, the point arm's own form) rather than by a case here.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;
    World world;
    const Entity cube = makeBigCube(world, Vec3::zero());
    const Entity light = makePointLight(world, Vec3{0.0F, 0.0F, -5.0F});
    const Vec2 centre = ndcOf(camera, ASPECT, Vec3{0.0F, 0.0F, -5.0F});

    // Enabled, the light wins -- the control that makes the three refusals below mean something.
    CHECK(pickEntity(world, camera, requestAt(centre)).entity == light);

    for (const float radius : {0.0F, -1.0F, QUIET_NAN}) {
        CAPTURE(radius);
        PickRequest request = requestAt(centre);
        request.iconRadiusPoints = radius;
        const PickResult result = pickEntity(world, camera, request);
        REQUIRE(result.hit());
        CHECK(result.entity == cube);  // byte-identical to 2.3.2's own answer
        CHECK_FALSE(result.isPoint);
    }
}

TEST_CASE("picking: two overlapping icons -- nearest in SCREEN distance, then lowest index (PK21)") {
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;

    SUBCASE("the nearer icon wins, in BOTH creation orders") {
        // The click sits on the origin light; the other is one world unit to the right. Creating them
        // in opposite orders is what makes this a statement about screen distance rather than about
        // which entity the walk happened to reach first.
        World first;
        const Entity firstNear = makePointLight(first, Vec3::zero());
        (void)makePointLight(first, Vec3{1.0F, 0.0F, 0.0F});
        World second;
        (void)makePointLight(second, Vec3{1.0F, 0.0F, 0.0F});
        const Entity secondNear = makePointLight(second, Vec3::zero());

        const Vec2 centre = ndcOf(camera, ASPECT, Vec3::zero());
        CHECK(pickEntity(first, camera, requestAt(centre)).entity == firstNear);
        CHECK(pickEntity(second, camera, requestAt(centre)).entity == secondNear);
    }
    SUBCASE("at a BIT-EQUAL screen distance the LOWEST index wins") {
        World world;
        const Entity low = makePointLight(world, Vec3::zero());
        const Entity high = makePointLight(world, Vec3::zero());
        REQUIRE(low.index < high.index);
        const Vec2 centre = ndcOf(camera, ASPECT, Vec3::zero());
        CHECK(pickEntity(world, camera, requestAt(centre)).entity == low);

        // ANTI-VACUITY: the other one really is a candidate -- removing the winner elects it.
        REQUIRE(world.destroy(low));
        CHECK(pickEntity(world, camera, requestAt(centre)).entity == high);
    }
}

TEST_CASE("picking: a mesh-carrying light is pickable by its ICON and by its BODY (PK22)") {
    // What running the icon arm BEFORE the mesh/point split buys, and the case that reddens if the
    // arm is moved below the mesh arm's early return, folded into the point arm, or made to read
    // entityBounds(..., lookup).center() -- the body is DELIBERATELY offset from the entity origin,
    // so "where the icon is drawn" and "where the geometry is" are different points.
    //
    // Note the mesh arm RETURNS on a resolved box whether it hits or misses, so without the icon arm
    // this entity is completely unpickable at its own origin.
    const EditorCamera camera = testCamera();
    constexpr float ASPECT = 1.0F;
    World world;
    const Entity e = makeReferenced(world, Vec3::zero(), pickMeshGuid(7), 0);
    world.add<engine::PointLight>(e, engine::PointLight{});
    MeshBoundsLookup lookup;
    const Aabb body{Vec3{2.0F, -1.0F, -1.0F}, Vec3{4.0F, 1.0F, 1.0F}};
    lookup.set(MeshBoundsKey{pickMeshGuid(7), 0}, body);
    PickGeometryLookup geometry;  // task F.1.1: the body's triangles beside its box
    geometry.setMesh(pickMeshGuid(7), boxGeometry(body, 0));

    const auto requestFor = [&lookup, &geometry](Vec2 ndc) {
        return PickRequest{.ndc = ndc,
                           .aspect = ASPECT,
                           .viewportSizePoints = VIEWPORT_POINTS,
                           .iconRadiusPoints = VIEWPORT_ICON_HALF_POINTS,
                           .meshBounds = &lookup,
                           .meshGeometry = &geometry};
    };

    SUBCASE("its ICON, at the entity ORIGIN") {
        const PickResult result = pickEntity(world, camera, requestFor(ndcOf(camera, ASPECT, Vec3::zero())));
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK(result.isPoint);
        // ANTI-VACUITY: with the arm disabled the origin is a complete miss, because the mesh arm
        // returns on its resolved box and the point arm is never reached for a mesh entity.
        PickRequest disabled = requestFor(ndcOf(camera, ASPECT, Vec3::zero()));
        disabled.iconRadiusPoints = 0.0F;
        CHECK_FALSE(pickEntity(world, camera, disabled).hit());
    }
    SUBCASE("its BODY, three units away from that origin") {
        const Vec2 body = ndcOf(camera, ASPECT, Vec3{3.0F, 0.0F, 0.0F});
        const PickResult result = pickEntity(world, camera, requestFor(body));
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK_FALSE(result.isPoint);  // the MESH arm answered, so the two coexist
    }
}

TEST_CASE("picking: the icon arm is projection-aware, and inherits E.1.3's asymmetry (PK23)") {
    // projectToViewport's ProjectionMode is NON-DEFAULTED (E.1.3 D12), so the new call site had to
    // choose. It reads camera.projectionMode(), which is what makes both arms below true.
    constexpr float ASPECT = 1.0F;

    SUBCASE("an icon is clickable under an ORTHOGRAPHIC camera") {
        const EditorCamera camera = orthoCamera();
        World world;
        const Entity light = makePointLight(world, Vec3::zero());
        const PickRequest request{.ndc = Vec2{0.0F, 0.0F}, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS};
        const PickResult result = pickEntity(world, camera, request);
        REQUIRE(result.hit());
        CHECK(result.entity == light);
        CHECK(result.isPoint);
    }
    SUBCASE("a light between the eye and the near plane is REFUSED in ortho and ACCEPTED in perspective") {
        // PK14's shipped asymmetry, re-asserted at the new call site: perspective's `w > 0` means
        // "in front of the EYE" and ortho's `z > 0` means "beyond the NEAR PLANE".
        const EditorCamera ortho = orthoCamera();
        const EditorCamera persp = testCamera();
        World world;
        const Entity light = makePointLight(world, Vec3{0.0F, 0.0F, persp.position().z - 0.05F});
        const PickRequest request{.ndc = Vec2{0.0F, 0.0F}, .aspect = ASPECT, .viewportSizePoints = VIEWPORT_POINTS};
        CHECK_FALSE(pickEntity(world, ortho, request).hit());
        CHECK(pickEntity(world, persp, request).entity == light);
    }
}

// ================================================================================================
// task F.1.1 (PK24-PK37): the nearest TRIANGLE decides, behind the box broadphase.
// ================================================================================================

namespace {

constexpr float DIST_EPS = 1.0e-3F;

[[nodiscard]] Aabb wideBox() { return Aabb{Vec3{-3.0F, -1.0F, -0.5F}, Vec3{3.0F, 1.0F, 0.5F}}; }

// A primitive entity: 0 cube, 1 sphere, 2 plane.
[[nodiscard]] Entity makePrimitive(World& world, std::uint32_t primitive, Vec3 position,
                                   Quat rotation = Quat::identity(), Vec3 scale = Vec3::one()) {
    const Entity e = makeMesh(world, position, rotation, scale);
    world.get<MeshRenderer>(e)->primitive = primitive;
    return e;
}

// PK24's layout: a referenced entity W at the origin whose box spans x -3..3 but whose triangles are two slabs at
// its ends, and a primitive cube C at (0,0,-3) that the box covers on screen.
struct SlabScene {
    World world;
    Entity wide{};
    Entity cube{};
    MeshBoundsLookup bounds;
    PickGeometryLookup geometry;
};

void buildSlabScene(SlabScene& scene, bool wideFirst) {
    const Guid guid = pickMeshGuid(24);
    if (wideFirst) {
        scene.wide = makeReferenced(scene.world, Vec3::zero(), guid, 0);
        scene.cube = makeMesh(scene.world, Vec3{0.0F, 0.0F, -3.0F});
    } else {
        scene.cube = makeMesh(scene.world, Vec3{0.0F, 0.0F, -3.0F});
        scene.wide = makeReferenced(scene.world, Vec3::zero(), guid, 0);
    }
    scene.bounds.set(MeshBoundsKey{guid, 0}, wideBox());
    scene.geometry.setMesh(guid, slabsGeometry(wideBox(), 1.0F, 0));
}

}  // namespace

TEST_CASE("picking: a cube behind a wide, mostly empty referenced box is picked, not the box (PK24)") {
    const EditorCamera camera = testCamera();
    for (const bool wideFirst : {true, false}) {
        CAPTURE(wideFirst);
        SlabScene scene;
        buildSlabScene(scene, wideFirst);

        // The click through the cube's centre passes the wide box's air.
        const Vec2 throughCube = ndcOf(camera, 1.0F, Vec3{0.0F, 0.0F, -3.0F});
        // Anti-vacuity: the same ray ENTERS the wide box before the cube, so the box rule picked the box.
        const Ray ray = viewportRay(camera, throughCube, 1.0F);
        float tWide = 0.0F;
        float tCube = 0.0F;
        REQUIRE(rayLocalBoxHit(ray.origin, ray.direction, wideBox(), tWide));
        REQUIRE(rayLocalBoxHit(ray.origin - Vec3{0.0F, 0.0F, -3.0F}, ray.direction,
                               engine::editor::primitiveLocalBounds(0), tCube));
        CHECK(std::abs(tWide - 9.5F) < DIST_EPS);
        CHECK(std::abs(tCube - 12.5F) < DIST_EPS);
        CHECK(tWide < tCube);

        const PickResult cube =
            pickEntity(scene.world, camera, meshRequest(throughCube, &scene.bounds, &scene.geometry));
        REQUIRE(cube.hit());
        CHECK(cube.entity == scene.cube);
        CHECK_FALSE(cube.isPoint);
        CHECK(std::abs(cube.distance - 12.5F) < DIST_EPS);

        // A click through a slab selects the model, at the slab's own surface.
        const Vec3 slabPoint{2.5F, 0.0F, 0.5F};
        const PickResult slab = pickEntity(scene.world, camera,
                                           meshRequest(ndcOf(camera, 1.0F, slabPoint), &scene.bounds, &scene.geometry));
        REQUIRE(slab.hit());
        CHECK(slab.entity == scene.wide);
        CHECK_FALSE(slab.isPoint);
        CHECK(std::abs(slab.distance - engine::length(slabPoint - camera.position())) < DIST_EPS);
    }
}

TEST_CASE("picking: a click in a sphere's box corner is a miss, its centre a hit (PK25)") {
    const EditorCamera camera = testCamera();
    World world;
    const Entity sphere = makePrimitive(world, 1, Vec3::zero());

    SUBCASE("inside the box's front face, outside the sphere") {
        const Vec2 corner = ndcOf(camera, 1.0F, Vec3{0.45F, 0.45F, 0.5F});
        // The box test alone would have hit, so the narrow phase is what refuses.
        const Ray ray = viewportRay(camera, corner, 1.0F);
        float tBox = 0.0F;
        REQUIRE(rayLocalBoxHit(ray.origin, ray.direction, engine::editor::primitiveLocalBounds(1), tBox));
        CHECK_FALSE(pickEntity(world, camera, requestAt(corner)).hit());
    }
    SUBCASE("through the centre") {
        const PickResult result = pickEntity(world, camera, requestAt(Vec2{0.0F, 0.0F}));
        REQUIRE(result.hit());
        CHECK(result.entity == sphere);
        CHECK_FALSE(result.isPoint);
        // The tessellation's facet depth is at most 0.5 * (1 - cos(pi / 16)), about 0.0096.
        CHECK(std::abs(result.distance - 9.5F) < 0.02F);
    }
}

TEST_CASE("picking: the pick's sides follow the material the renderer draws (PK26)") {
    const EditorCamera camera = testCamera();
    const Guid quadGuid = pickMeshGuid(26);
    const Guid materialGuid = pickMeshGuid(260);
    constexpr std::uint32_t QUAD = 1;
    constexpr std::uint32_t CUBE = 2;

    // A quad Q at z = 0 and a primitive cube behind it at z = -3. Returns which one the centre click selects.
    const auto pickWith = [&](bool clockwise, std::uint8_t own, bool nameMaterial, std::optional<bool> published) {
        World world;
        const Entity quad = makeReferenced(world, Vec3::zero(), quadGuid, 0);
        if (nameMaterial) {
            world.get<MeshRenderer>(quad)->material = materialGuid;
        }
        const Entity cube = makeMesh(world, Vec3{0.0F, 0.0F, -3.0F});
        MeshBoundsLookup bounds;
        bounds.set(MeshBoundsKey{quadGuid, 0}, Aabb{Vec3{-1.0F, -1.0F, 0.0F}, Vec3{1.0F, 1.0F, 0.0F}});
        PickGeometryLookup geometry;
        geometry.setMesh(quadGuid, quadGeometry(1.0F, clockwise, own));
        if (published.has_value()) {
            geometry.setMaterialSides(materialGuid, *published);
        }
        const PickResult result = pickEntity(world, camera, meshRequest(Vec2{0.0F, 0.0F}, &bounds, &geometry));
        if (!result.hit()) {
            return std::uint32_t{0};
        }
        return result.entity == quad ? QUAD : (result.entity == cube ? CUBE : std::uint32_t{0});
    };

    SUBCASE("control: a counter-clockwise quad with a single-sided own material is the quad") {
        CHECK(pickWith(false, 0, false, std::nullopt) == QUAD);
    }
    SUBCASE("a clockwise single-sided quad is seen through: the cube behind it") {
        CHECK(pickWith(true, 0, false, std::nullopt) == CUBE);
    }
    SUBCASE("a clockwise double-sided own material is the quad") {
        CHECK(pickWith(true, 1, false, std::nullopt) == QUAD);
    }
    SUBCASE("an override published double-sided wins over a single-sided own material") {
        CHECK(pickWith(true, 0, true, true) == QUAD);
    }
    SUBCASE("an override published single-sided wins over a double-sided own material") {
        CHECK(pickWith(true, 1, true, false) == CUBE);
    }
    SUBCASE("an override guid that is not published falls back to the own material") {
        CHECK(pickWith(true, 1, true, std::nullopt) == QUAD);
        CHECK(pickWith(true, 0, true, std::nullopt) == CUBE);
    }
}

TEST_CASE("picking: a primitive plane facing away is not picked unless its material is double-sided (PK27)") {
    const EditorCamera camera = testCamera();
    const Guid materialGuid = pickMeshGuid(270);
    const Quat away = engine::fromAxisAngle(Vec3::unitX(), engine::radians(-90.0F));
    const Quat toward = engine::fromAxisAngle(Vec3::unitX(), engine::radians(90.0F));
    const Vec2 centre{0.0F, 0.0F};

    SUBCASE("facing away, no lookup at all") {
        World world;
        (void)makePrimitive(world, 2, Vec3::zero(), away);
        CHECK_FALSE(pickEntity(world, camera, requestAt(centre)).hit());
    }
    SUBCASE("facing away, its material published double-sided") {
        World world;
        const Entity plane = makePrimitive(world, 2, Vec3::zero(), away);
        world.get<MeshRenderer>(plane)->material = materialGuid;
        PickGeometryLookup geometry;
        geometry.setMaterialSides(materialGuid, true);
        const PickResult result = pickEntity(world, camera, meshRequest(centre, nullptr, &geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == plane);
        CHECK_FALSE(result.isPoint);
        CHECK(std::abs(result.distance - 10.0F) < DIST_EPS);
    }
    SUBCASE("facing away, its material named but not published") {
        World world;
        const Entity plane = makePrimitive(world, 2, Vec3::zero(), away);
        world.get<MeshRenderer>(plane)->material = materialGuid;
        const PickGeometryLookup geometry;
        CHECK_FALSE(pickEntity(world, camera, meshRequest(centre, nullptr, &geometry)).hit());
    }
    SUBCASE("facing away, its material published single-sided") {
        World world;
        const Entity plane = makePrimitive(world, 2, Vec3::zero(), away);
        world.get<MeshRenderer>(plane)->material = materialGuid;
        PickGeometryLookup geometry;
        geometry.setMaterialSides(materialGuid, false);
        CHECK_FALSE(pickEntity(world, camera, meshRequest(centre, nullptr, &geometry)).hit());
    }
    SUBCASE("facing the eye, no lookup at all") {
        World world;
        const Entity plane = makePrimitive(world, 2, Vec3::zero(), toward);
        const PickResult result = pickEntity(world, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == plane);
        CHECK(std::abs(result.distance - 10.0F) < DIST_EPS);
    }
}

TEST_CASE("picking: a mirrored entity is picked on the faces it shows (PK28)") {
    const EditorCamera camera = testCamera();
    const Guid materialGuid = pickMeshGuid(280);
    const Vec2 centre{0.0F, 0.0F};

    SUBCASE("scaled (-1, 1, 1): the determinant is negative, the far face is the one drawn") {
        World world;
        const Entity cube = makePrimitive(world, 0, Vec3::zero(), Quat::identity(), Vec3{-1.0F, 1.0F, 1.0F});
        const PickResult result = pickEntity(world, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == cube);
        CHECK(std::abs(result.distance - 10.5F) < DIST_EPS);
    }
    SUBCASE("scaled (-1, -1, 1): the determinant is positive again, the near face") {
        World world;
        const Entity cube = makePrimitive(world, 0, Vec3::zero(), Quat::identity(), Vec3{-1.0F, -1.0F, 1.0F});
        const PickResult result = pickEntity(world, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == cube);
        CHECK(std::abs(result.distance - 9.5F) < DIST_EPS);
    }
    SUBCASE("scaled (-1, 1, 1) under a double-sided override: the near face") {
        World world;
        const Entity cube = makePrimitive(world, 0, Vec3::zero(), Quat::identity(), Vec3{-1.0F, 1.0F, 1.0F});
        world.get<MeshRenderer>(cube)->material = materialGuid;
        PickGeometryLookup geometry;
        geometry.setMaterialSides(materialGuid, true);
        const PickResult result = pickEntity(world, camera, meshRequest(centre, nullptr, &geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == cube);
        CHECK(std::abs(result.distance - 9.5F) < DIST_EPS);
    }
}

TEST_CASE("picking: with the eye inside a box the triangles decide (PK29)") {
    const EditorCamera camera = testCamera();  // the eye is at (0, 0, 10)
    const Vec2 centre{0.0F, 0.0F};

    SUBCASE("a single-sided cube around the eye is passed through") {
        World world;
        (void)makePrimitive(world, 0, Vec3{0.0F, 0.0F, 9.0F}, Quat::identity(), Vec3{4.0F, 4.0F, 4.0F});
        const Entity small = makePrimitive(world, 0, Vec3::zero());
        const PickResult result = pickEntity(world, camera, requestAt(centre));
        REQUIRE(result.hit());
        CHECK(result.entity == small);
        CHECK(std::abs(result.distance - 9.5F) < DIST_EPS);
    }
    SUBCASE("under a double-sided override the exit face is hit") {
        World world;
        const Entity big = makePrimitive(world, 0, Vec3{0.0F, 0.0F, 9.0F}, Quat::identity(), Vec3{4.0F, 4.0F, 4.0F});
        (void)makePrimitive(world, 0, Vec3::zero());
        const Guid materialGuid = pickMeshGuid(290);
        world.get<MeshRenderer>(big)->material = materialGuid;
        PickGeometryLookup geometry;
        geometry.setMaterialSides(materialGuid, true);
        const PickResult result = pickEntity(world, camera, meshRequest(centre, nullptr, &geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == big);
        CHECK(std::abs(result.distance - 3.0F) < DIST_EPS);
    }
    SUBCASE("a referenced room wound inward is hit at its far wall; wound outward it is not") {
        const Guid roomGuid = pickMeshGuid(291);
        const Aabb room{Vec3{-5.0F, -5.0F, -5.0F}, Vec3{5.0F, 5.0F, 12.0F}};
        MeshBoundsLookup bounds;
        bounds.set(MeshBoundsKey{roomGuid, 0}, room);
        World world;
        const Entity e = makeReferenced(world, Vec3::zero(), roomGuid, 0);
        PickGeometryLookup inward;
        inward.setMesh(roomGuid, boxGeometry(room, 0, /*inward=*/true));
        const PickResult result = pickEntity(world, camera, meshRequest(centre, &bounds, &inward));
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK_FALSE(result.isPoint);
        CHECK(std::abs(result.distance - 15.0F) < DIST_EPS);

        PickGeometryLookup outward;
        outward.setMesh(roomGuid, boxGeometry(room, 0, /*inward=*/false));
        CHECK_FALSE(pickEntity(world, camera, meshRequest(centre, &bounds, &outward)).hit());
    }
}

TEST_CASE("picking: a referenced entity whose triangles are all degenerate is no hit and no disc (PK30)") {
    const EditorCamera camera = testCamera();
    const Guid guid = pickMeshGuid(30);
    World world;
    (void)makeReferenced(world, Vec3::zero(), guid, 0);
    const Entity cube = makeMesh(world, Vec3{0.0F, 0.0F, -3.0F});

    PickMeshGeometry degenerate;
    degenerate.positions = {Vec3{-1.0F, -1.0F, 0.0F}, Vec3{-1.0F, -1.0F, 0.0F}, Vec3{1.0F, 1.0F, 0.0F},
                            Vec3{1.0F, 1.0F, 0.0F},   Vec3{1.0F, 1.0F, 0.0F},   Vec3{-1.0F, 1.0F, 0.0F}};
    degenerate.indices = {0, 1, 2, 3, 4, 5};
    degenerate.sections.push_back(PickSection{.firstVertex = 0, .vertexCount = 6});
    degenerate.submeshes.push_back(PickSubmesh{
        .sourceMeshIndex = 0, .section = 0, .firstIndex = 0, .indexCount = 6, .materialIndex = PICK_NO_MATERIAL});
    MeshBoundsLookup bounds;
    bounds.set(MeshBoundsKey{guid, 0}, Aabb{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}});
    PickGeometryLookup geometry;
    geometry.setMesh(guid, std::move(degenerate));

    const PickResult result = pickEntity(world, camera, meshRequest(Vec2{0.0F, 0.0F}, &bounds, &geometry));
    REQUIRE(result.hit());
    CHECK(result.entity == cube);
    CHECK_FALSE(result.isPoint);
}

TEST_CASE("picking: equal distances keep the lowest entity index, in either creation order (PK31)") {
    const EditorCamera camera = testCamera();
    const Vec2 centre{0.0F, 0.0F};

    SUBCASE("created in order") {
        World world;
        const Entity first = makeMesh(world, Vec3::zero());
        const Entity second = makeMesh(world, Vec3::zero());
        REQUIRE(first.index < second.index);
        CHECK(pickEntity(world, camera, requestAt(centre)).entity == first);
    }
    SUBCASE("the lower index created LAST (a destroyed slot is reused)") {
        World world;
        const Entity doomed = makeMesh(world, Vec3::zero());
        const Entity kept = makeMesh(world, Vec3::zero());
        REQUIRE(world.destroy(doomed));
        const Entity reused = makeMesh(world, Vec3::zero());
        REQUIRE(reused.index < kept.index);
        CHECK(pickEntity(world, camera, requestAt(centre)).entity == reused);
    }
}

TEST_CASE(
    "picking: orthographic picking sees through the wide box's air and ignores what is behind the eye plane "
    "(PK32)") {
    const EditorCamera camera = orthoCamera();
    SUBCASE("PK24's layout answers the cube") {
        SlabScene scene;
        buildSlabScene(scene, true);
        const PickResult result =
            pickEntity(scene.world, camera, meshRequest(Vec2{0.0F, 0.0F}, &scene.bounds, &scene.geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == scene.cube);
        CHECK(std::abs(result.distance - 12.5F) < DIST_EPS);
    }
    SUBCASE("a cube wholly behind the eye plane is no hit") {
        World world;
        (void)makePrimitive(world, 0, Vec3{0.0F, 0.0F, 11.0F});  // z from 10.5 to 11.5, the eye plane is z = 10
        CHECK_FALSE(pickEntity(world, camera, requestAt(Vec2{0.0F, 0.0F})).hit());
    }
}

TEST_CASE("picking: a disc is compared against the nearest SURFACE, not the box entry (PK33)") {
    const EditorCamera camera = testCamera();
    const Vec2 centre{0.0F, 0.0F};

    SUBCASE("a point in the wide box's air, nearer than the cube, wins") {
        SlabScene scene;
        buildSlabScene(scene, true);
        const Entity p = makePoint(scene.world, Vec3{0.0F, 0.0F, 0.2F});
        const PickResult result = pickEntity(scene.world, camera, meshRequest(centre, &scene.bounds, &scene.geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == p);
        CHECK(result.isPoint);
        CHECK(std::abs(result.distance - 9.8F) < DIST_EPS);
    }
    SUBCASE("a point behind the cube's surface loses to it") {
        SlabScene scene;
        buildSlabScene(scene, true);
        (void)makePoint(scene.world, Vec3{0.0F, 0.0F, -3.6F});
        const PickResult result = pickEntity(scene.world, camera, meshRequest(centre, &scene.bounds, &scene.geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == scene.cube);
        CHECK_FALSE(result.isPoint);
    }
}

TEST_CASE("picking: a visible icon still wins outright over a nearer triangle (PK34)") {
    const EditorCamera camera = testCamera();
    const Guid guid = pickMeshGuid(34);
    const Aabb box{Vec3{-1.0F, -1.0F, -0.5F}, Vec3{1.0F, 1.0F, 0.5F}};
    World world;
    const Entity closed = makeReferenced(world, Vec3::zero(), guid, 0);
    const Entity light = makePointLight(world, Vec3{0.0F, 0.0F, -2.0F});
    MeshBoundsLookup bounds;
    bounds.set(MeshBoundsKey{guid, 0}, box);
    PickGeometryLookup geometry;
    geometry.setMesh(guid, boxGeometry(box, 0));

    const Vec2 centre = ndcOf(camera, 1.0F, Vec3{0.0F, 0.0F, -2.0F});
    PickRequest request = meshRequest(centre, &bounds, &geometry);
    const PickResult icon = pickEntity(world, camera, request);
    REQUIRE(icon.hit());
    CHECK(icon.entity == light);
    CHECK(icon.isPoint);

    request.iconRadiusPoints = 0.0F;
    const PickResult body = pickEntity(world, camera, request);
    REQUIRE(body.hit());
    CHECK(body.entity == closed);
    CHECK_FALSE(body.isPoint);
    CHECK(std::abs(body.distance - 9.5F) < DIST_EPS);
}

TEST_CASE("picking: a reference resolves for the pick only with its box AND its triangles (PK35)") {
    const EditorCamera camera = testCamera();
    const Guid guid = pickMeshGuid(35);
    const Aabb box{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}};
    const Vec2 centre{0.0F, 0.0F};

    World world;
    const Entity e = makeReferenced(world, Vec3::zero(), guid, 0);
    MeshBoundsLookup bounds;
    bounds.set(MeshBoundsKey{guid, 0}, box);
    bounds.set(MeshBoundsKey{guid, 1}, box);
    PickGeometryLookup geometry;
    geometry.setMesh(guid, boxGeometry(box, 0));

    const auto expectDisc = [&](const MeshBoundsLookup* b, const PickGeometryLookup* g) {
        const PickResult result = pickEntity(world, camera, meshRequest(centre, b, g));
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK(result.isPoint);
    };

    SUBCASE("a published box and no geometry lookup at all") { expectDisc(&bounds, nullptr); }
    SUBCASE("a lookup that lacks the guid") {
        PickGeometryLookup other;
        other.setMesh(pickMeshGuid(36), boxGeometry(box, 0));
        expectDisc(&bounds, &other);
    }
    SUBCASE("the guid is present but no submesh carries the entity's meshIndex") {
        world.get<MeshRenderer>(e)->meshIndex = 1;
        expectDisc(&bounds, &geometry);
    }
    SUBCASE("triangles and no box") {
        expectDisc(nullptr, &geometry);
        const MeshBoundsLookup empty;
        expectDisc(&empty, &geometry);
    }
    SUBCASE("both published: the mesh") {
        const PickResult result = pickEntity(world, camera, meshRequest(centre, &bounds, &geometry));
        REQUIRE(result.hit());
        CHECK(result.entity == e);
        CHECK_FALSE(result.isPoint);
        CHECK(std::abs(result.distance - 9.0F) < DIST_EPS);
    }
}

TEST_CASE("picking: rayLocalBoxOverlap reads the same interval as rayLocalBoxHit (PK36)") {
    const Vec3 down{0.0F, 0.0F, -1.0F};
    float t = 0.0F;

    SUBCASE("the eye inside: an overlap, not an entry") {
        const Aabb box{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}};
        CHECK(rayLocalBoxOverlap(Vec3::zero(), down, box));
        CHECK_FALSE(rayLocalBoxHit(Vec3::zero(), down, box, t));
    }
    SUBCASE("a box wholly behind: neither") {
        const Aabb box{Vec3{-1.0F, -1.0F, 1.0F}, Vec3{1.0F, 1.0F, 2.0F}};
        CHECK_FALSE(rayLocalBoxOverlap(Vec3::zero(), down, box));
        CHECK_FALSE(rayLocalBoxHit(Vec3::zero(), down, box, t));
    }
    SUBCASE("a box whose far face is at the origin: tMax is zero, no overlap") {
        const Aabb box{Vec3{-1.0F, -1.0F, 0.0F}, Vec3{1.0F, 1.0F, 2.0F}};
        CHECK_FALSE(rayLocalBoxOverlap(Vec3::zero(), down, box));
        CHECK_FALSE(rayLocalBoxHit(Vec3::zero(), down, box, t));
    }
    SUBCASE("a box ahead: both") {
        const Aabb box{Vec3{-1.0F, -1.0F, -3.0F}, Vec3{1.0F, 1.0F, -2.0F}};
        CHECK(rayLocalBoxOverlap(Vec3::zero(), down, box));
        REQUIRE(rayLocalBoxHit(Vec3::zero(), down, box, t));
        CHECK(t == 2.0F);
    }
    SUBCASE("the flat plane's box, crossed") {
        const Aabb flat{Vec3{-1.0F, 0.0F, -1.0F}, Vec3{1.0F, 0.0F, 1.0F}};
        const Vec3 origin{0.0F, 5.0F, 0.0F};
        const Vec3 straightDown{0.0F, -1.0F, 0.0F};
        CHECK(rayLocalBoxOverlap(origin, straightDown, flat));
        CHECK(rayLocalBoxHit(origin, straightDown, flat, t));
    }
    SUBCASE("a non-finite origin and an invalid box are refused") {
        const Aabb box{Vec3{-1.0F, -1.0F, -3.0F}, Vec3{1.0F, 1.0F, -2.0F}};
        CHECK_FALSE(rayLocalBoxOverlap(Vec3{QUIET_NAN, 0.0F, 0.0F}, down, box));
        CHECK_FALSE(rayLocalBoxOverlap(Vec3::zero(), Vec3{INF_F, 0.0F, 0.0F}, box));
        const Aabb inverted{Vec3{1.0F, 1.0F, 1.0F}, Vec3{-1.0F, -1.0F, -1.0F}};
        CHECK_FALSE(rayLocalBoxOverlap(Vec3::zero(), down, inverted));
    }
}

TEST_CASE("picking: the triangle pick emits NO log record on any path (PK37)") {
    const LogFixture fixture;  // declared FIRST: destructs LAST
    const engine::editor::LogSinkScope scope;
    std::vector<engine::editor::LogEntry> records;
    const EditorCamera camera = testCamera();

    SlabScene scene;
    buildSlabScene(scene, true);
    const Guid hostileGuid = pickMeshGuid(371);
    (void)makeReferenced(scene.world, Vec3{0.0F, 0.0F, -6.0F}, hostileGuid, 0);
    (void)makeReferenced(scene.world, Vec3{0.0F, 0.0F, -9.0F}, pickMeshGuid(372), 0);  // never published

    PickMeshGeometry hostile;
    hostile.positions = {Vec3::zero(), Vec3::unitX(), Vec3::unitY()};
    hostile.sections = {PickSection{.firstVertex = 0, .vertexCount = 3},
                        PickSection{.firstVertex = 2, .vertexCount = 0xFFFFFFFFU}};
    hostile.indices = {0, 1, 2, 0, 1, 99};
    hostile.submeshes = {
        PickSubmesh{.sourceMeshIndex = 0, .section = 0, .firstIndex = 0, .indexCount = 6, .materialIndex = 0},
        PickSubmesh{.sourceMeshIndex = 0, .section = 7, .firstIndex = 0, .indexCount = 3, .materialIndex = 0},
        PickSubmesh{.sourceMeshIndex = 0, .section = 1, .firstIndex = 0, .indexCount = 3, .materialIndex = 0},
        PickSubmesh{.sourceMeshIndex = 0,
                    .section = 0,
                    .firstIndex = 0xFFFFFFFEU,
                    .indexCount = 10,
                    .materialIndex = PICK_NO_MATERIAL}};
    scene.bounds.set(MeshBoundsKey{hostileGuid, 0}, Aabb{Vec3{-1.0F, -1.0F, -1.0F}, Vec3{1.0F, 1.0F, 1.0F}});
    scene.geometry.setMesh(hostileGuid, std::move(hostile));

    for (const Vec3 target : {Vec3{0.0F, 0.0F, -3.0F}, Vec3{2.5F, 0.0F, 0.5F}, Vec3{0.0F, 0.0F, 0.0F},
                              Vec3{0.45F, 0.45F, 0.5F}, Vec3{0.2F, 0.2F, -6.0F}, Vec3{-2.5F, 0.9F, 0.5F}}) {
        (void)pickEntity(scene.world, camera, meshRequest(ndcOf(camera, 1.0F, target), &scene.bounds, &scene.geometry));
    }
    (void)pickEntity(scene.world, camera, meshRequest(Vec2{0.99F, -0.99F}, &scene.bounds, &scene.geometry));
    scope.sink()->take(records);
    CHECK(records.empty());

    // ANTI-VACUITY: the sink IS listening.
    World w;
    w.each<NeverRegistered>([](Entity /*entity*/, NeverRegistered& /*value*/) {});
    scope.sink()->take(records);
    CHECK_FALSE(records.empty());
}

// ================================================================================================
// task F.1.2 -- whole-model promotion: outermostAncestor, pickClickTarget (PK38-PK45)
// ================================================================================================

namespace {

// The gate boat's shape from primitives: R (Transform only), H (cube, child of R), P (cube at local {3,0,0}, child of
// H), L (Transform only, child of R -- a nested light's stand-in), and a top-level cube C away from them.
struct BoatScene {
    World world;
    Entity root{};
    Entity hull{};
    Entity paddles{};
    Entity lamp{};
    Entity cube{};
};

void buildBoat(BoatScene& boat) {
    boat.root = makePoint(boat.world, Vec3::zero());
    boat.hull = makeMesh(boat.world, Vec3::zero());
    boat.paddles = makeMesh(boat.world, Vec3{3.0F, 0.0F, 0.0F});
    boat.lamp = makePoint(boat.world, Vec3{0.0F, 2.0F, 0.0F});
    boat.cube = makeMesh(boat.world, Vec3{20.0F, 0.0F, 0.0F});
    REQUIRE(boat.world.setParent(boat.hull, boat.root));
    REQUIRE(boat.world.setParent(boat.paddles, boat.hull));
    REQUIRE(boat.world.setParent(boat.lamp, boat.root));
}

[[nodiscard]] PickResult meshHit(Entity entity) {
    return PickResult{.entity = entity, .distance = 1.0F, .isPoint = false};
}

[[nodiscard]] PickResult discHit(Entity entity) {
    return PickResult{.entity = entity, .distance = 1.0F, .isPoint = true};
}

[[nodiscard]] Selection selectionOf(std::initializer_list<Entity> entities) {
    Selection selection;
    for (const Entity e : entities) {
        selection.add(e);
    }
    return selection;
}

[[nodiscard]] bool boxContains(const Aabb& outer, const Aabb& inner) {
    return outer.min.x <= inner.min.x && outer.min.y <= inner.min.y && outer.min.z <= inner.min.z &&
           outer.max.x >= inner.max.x && outer.max.y >= inner.max.y && outer.max.z >= inner.max.z;
}

void checkTarget(const PickTarget& got, PickAction action, Entity entity) {
    CHECK(got.action == action);
    CHECK(got.entity == entity);
}

}  // namespace

TEST_CASE("picking: outermostAncestor walks to the parentless ancestor (PK38)") {
    BoatScene boat;
    buildBoat(boat);
    CHECK(outermostAncestor(boat.world, boat.cube) == boat.cube);
    CHECK(outermostAncestor(boat.world, boat.root) == boat.root);
    CHECK(outermostAncestor(boat.world, boat.hull) == boat.root);
    CHECK(outermostAncestor(boat.world, boat.paddles) == boat.root);  // three levels
    CHECK(outermostAncestor(boat.world, boat.lamp) == boat.root);
    CHECK(outermostAncestor(boat.world, Entity{}) == Entity{});

    const Entity doomed = makePoint(boat.world, Vec3::zero());
    REQUIRE(boat.world.destroy(doomed));
    CHECK(outermostAncestor(boat.world, doomed) == Entity{});
}

TEST_CASE("picking: a plain click promotes to the model, the second click picks the part (PK39)") {
    BoatScene b;
    buildBoat(b);
    const Selection none;
    checkTarget(pickClickTarget(b.world, none, meshHit(b.paddles), false, false), PickAction::Select, b.root);
    checkTarget(pickClickTarget(b.world, none, meshHit(b.hull), false, false), PickAction::Select, b.root);

    const Selection rootSel = selectionOf({b.root});
    checkTarget(pickClickTarget(b.world, rootSel, meshHit(b.paddles), false, false), PickAction::Select, b.paddles);
    checkTarget(pickClickTarget(b.world, rootSel, meshHit(b.hull), false, false), PickAction::Select, b.hull);

    const Selection hullSel = selectionOf({b.hull});
    checkTarget(pickClickTarget(b.world, hullSel, meshHit(b.paddles), false, false), PickAction::Select, b.paddles);

    const Selection both = selectionOf({b.root, b.hull});
    checkTarget(pickClickTarget(b.world, both, meshHit(b.paddles), false, false), PickAction::Select, b.paddles);

    const Selection paddleSel = selectionOf({b.paddles});
    checkTarget(pickClickTarget(b.world, paddleSel, meshHit(b.cube), false, false), PickAction::Select, b.cube);

    const Selection cubeSel = selectionOf({b.cube});
    checkTarget(pickClickTarget(b.world, cubeSel, meshHit(b.paddles), false, false), PickAction::Select, b.root);
}

TEST_CASE("picking: Ctrl/Cmd toggles the model or the part by what is selected (PK40)") {
    BoatScene b;
    buildBoat(b);
    for (const bool alsoShift : {false, true}) {
        CAPTURE(alsoShift);
        const auto ctrl = [&](const Selection& sel, Entity hit) {
            return pickClickTarget(b.world, sel, meshHit(hit), true, alsoShift);
        };
        checkTarget(ctrl(selectionOf({b.root}), b.paddles), PickAction::Toggle, b.root);
        checkTarget(ctrl(selectionOf({b.paddles}), b.hull), PickAction::Toggle, b.hull);
        checkTarget(ctrl(selectionOf({b.hull}), b.hull), PickAction::Toggle, b.hull);
        checkTarget(ctrl(Selection{}, b.paddles), PickAction::Toggle, b.root);
        checkTarget(ctrl(selectionOf({b.root, b.hull}), b.paddles), PickAction::Toggle, b.root);
        checkTarget(ctrl(selectionOf({b.cube}), b.paddles), PickAction::Toggle, b.root);
    }
}

TEST_CASE("picking: Shift adds the model unless a part of it is already selected (PK41)") {
    BoatScene b;
    buildBoat(b);
    const auto shift = [&](const Selection& sel, Entity hit) {
        return pickClickTarget(b.world, sel, meshHit(hit), false, true);
    };
    checkTarget(shift(selectionOf({b.root}), b.paddles), PickAction::Add, b.root);
    checkTarget(shift(selectionOf({b.paddles}), b.hull), PickAction::Add, b.hull);
    checkTarget(shift(Selection{}, b.paddles), PickAction::Add, b.root);
    checkTarget(shift(selectionOf({b.root, b.hull}), b.paddles), PickAction::Add, b.root);
}

TEST_CASE("picking: a miss, a disc and a dead hit never promote (PK42)") {
    BoatScene b;
    buildBoat(b);
    const Selection rootSel = selectionOf({b.root});
    const Selection none;
    const auto checkMiss = [&](const Selection& sel) {
        checkTarget(pickClickTarget(b.world, sel, PickResult{}, false, false), PickAction::Clear, Entity{});
        checkTarget(pickClickTarget(b.world, sel, PickResult{}, true, false), PickAction::None, Entity{});
        checkTarget(pickClickTarget(b.world, sel, PickResult{}, false, true), PickAction::None, Entity{});
        checkTarget(pickClickTarget(b.world, sel, PickResult{}, true, true), PickAction::None, Entity{});
    };
    checkMiss(none);
    checkMiss(rootSel);

    checkTarget(pickClickTarget(b.world, none, discHit(b.lamp), false, false), PickAction::Select, b.lamp);
    checkTarget(pickClickTarget(b.world, none, discHit(b.lamp), true, false), PickAction::Toggle, b.lamp);
    checkTarget(pickClickTarget(b.world, none, discHit(b.lamp), false, true), PickAction::Add, b.lamp);
    checkTarget(pickClickTarget(b.world, rootSel, discHit(b.lamp), false, false), PickAction::Select, b.lamp);

    const Entity doomed = makeMesh(b.world, Vec3{40.0F, 0.0F, 0.0F});
    REQUIRE(b.world.destroy(doomed));
    checkTarget(pickClickTarget(b.world, none, meshHit(doomed), false, false), PickAction::Clear, Entity{});
}

TEST_CASE("picking: every click makes exactly one Selection call (PK43)") {
    BoatScene b;
    buildBoat(b);
    Selection selection;
    const auto click = [&](PickResult hit, bool ctrl, bool shift) {
        const PickTarget target = pickClickTarget(b.world, selection, hit, ctrl, shift);
        applyPickAction(selection, target.action, target.entity);
    };
    const auto clickMoves = [&](PickResult hit, bool ctrl, bool shift, std::uint64_t expected) {
        const std::uint64_t before = selection.revision();
        click(hit, ctrl, shift);
        CHECK(selection.revision() - before == expected);
    };

    clickMoves(meshHit(b.paddles), false, false, 1);
    REQUIRE(selection.count() == 1);
    CHECK(selection.primary() == b.root);
    clickMoves(meshHit(b.paddles), false, false, 1);
    REQUIRE(selection.count() == 1);
    CHECK(selection.primary() == b.paddles);
    clickMoves(meshHit(b.hull), false, false, 1);
    REQUIRE(selection.count() == 1);
    CHECK(selection.primary() == b.hull);
    clickMoves(meshHit(b.hull), true, false, 1);
    CHECK(selection.empty());
    clickMoves(meshHit(b.paddles), true, false, 1);
    REQUIRE(selection.count() == 1);
    CHECK(selection.primary() == b.root);
    clickMoves(meshHit(b.paddles), false, true, 1);  // a no-change Shift-click still counts
    REQUIRE(selection.count() == 1);
    CHECK(selection.primary() == b.root);
    clickMoves(meshHit(b.paddles), true, false, 1);
    CHECK(selection.empty());
    clickMoves(PickResult{}, false, false, 1);
    CHECK(selection.empty());
    clickMoves(PickResult{}, false, true, 0);  // a modifier-held miss makes no call
}

TEST_CASE("picking: the first click's selection frames the whole model (PK44)") {
    BoatScene b;
    buildBoat(b);
    const PickTarget t = pickClickTarget(b.world, Selection{}, meshHit(b.paddles), false, false);
    REQUIRE(t.entity.valid());
    const std::array<Entity, 1> promoted{t.entity};
    const Aabb whole = selectionBounds(b.world, promoted);
    CHECK(boxContains(whole, entityBounds(b.world, b.hull, false)));
    CHECK(boxContains(whole, entityBounds(b.world, b.paddles, false)));

    // Anti-vacuity: the paddles alone do not contain the hull.
    const std::array<Entity, 1> partOnly{b.paddles};
    CHECK_FALSE(boxContains(selectionBounds(b.world, partOnly), entityBounds(b.world, b.hull, false)));
}

TEST_CASE("picking: a destroyed part left in an unpruned selection is not inside the model (PK45)") {
    BoatScene b;
    buildBoat(b);
    const Selection lampSel = selectionOf({b.lamp});
    // While the lamp lives it is a part of R, so a plain click keeps the part: the stale arm below asserts a change.
    checkTarget(pickClickTarget(b.world, lampSel, meshHit(b.paddles), false, false), PickAction::Select, b.paddles);

    REQUIRE(b.world.destroy(b.lamp));
    REQUIRE(lampSel.contains(b.lamp));  // not pruned: the Hierarchy has not drawn yet this frame
    checkTarget(pickClickTarget(b.world, lampSel, meshHit(b.paddles), false, false), PickAction::Select, b.root);
    checkTarget(pickClickTarget(b.world, lampSel, meshHit(b.paddles), true, false), PickAction::Toggle, b.root);
    checkTarget(pickClickTarget(b.world, lampSel, meshHit(b.paddles), false, true), PickAction::Add, b.root);

    const Selection mixed = selectionOf({b.cube, b.lamp});
    REQUIRE(mixed.contains(b.lamp));
    checkTarget(pickClickTarget(b.world, mixed, meshHit(b.hull), false, false), PickAction::Select, b.root);
}
