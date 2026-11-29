// tests/editor/pick_geometry_test.cpp -- task F.1.1: the pick-geometry pair. Tier-0 and UNGATED: the
// triangle test, the per-mesh narrow phase over hand-built and hostile geometry, the copy out of a parsed
// cooked mesh, the three primitive sets and the lookup. A TU of aero_editor_shell_test (shell_test.cpp
// supplies main()). Must pass identically with AERO_REQUIRE_GPU unset and set.
#include <aero/assets/cooked_mesh.hpp>
#include <aero/assets/mesh_cook.hpp>
#include <aero/core/guid.hpp>
#include <aero/core/math.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/mesh_cook_source.hpp>
#include <aero/editor/model_import.hpp>
#include <aero/editor/pick_geometry.hpp>
#include <aero/editor/picking.hpp>
#include <aero/editor/scene_bounds.hpp>
#include <aero/editor/text_file.hpp>
#include <aero/render/primitive_geometry.hpp>
#include <aero/scene/mesh_renderer.hpp>
#include <aero/scene/transform.hpp>
#include <aero/scene/world.hpp>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <optional>
#include <ostream>
#include <span>
#include <string>
#include <utility>
#include <vector>

using engine::Guid;
using engine::Quat;
using engine::Vec2;
using engine::Vec3;
using engine::Vec4;
using engine::assets::CookedIndexType;
using engine::assets::CookedMeshParseResult;
using engine::assets::CookedMeshStatus;
using engine::assets::cookMesh;
using engine::assets::MeshCookInput;
using engine::assets::MeshCookPrimitive;
using engine::assets::MeshCookResult;
using engine::assets::parseCookedMesh;
using engine::editor::PICK_NO_MATERIAL;
using engine::editor::pickGeometryFromCookedMesh;
using engine::editor::PickGeometryLookup;
using engine::editor::PickMeshGeometry;
using engine::editor::PickSection;
using engine::editor::PickSides;
using engine::editor::PickSubmesh;
using engine::editor::primitivePickGeometry;
using engine::editor::rayMeshHit;
using engine::editor::rayTriangleHit;

namespace {

constexpr float SENTINEL = 123.0F;
constexpr float INF = std::numeric_limits<float>::infinity();
constexpr float NAN_F = std::numeric_limits<float>::quiet_NaN();

// The unit right triangle in the z = 0 plane, counter-clockwise seen from +z.
constexpr Vec3 TRI_A{0.0F, 0.0F, 0.0F};
constexpr Vec3 TRI_B{1.0F, 0.0F, 0.0F};
constexpr Vec3 TRI_C{0.0F, 1.0F, 0.0F};

[[nodiscard]] bool hit(Vec3 origin, Vec3 direction, Vec3 a, Vec3 b, Vec3 c, PickSides sides, float& t) {
    return rayTriangleHit(origin, direction, a, b, c, sides, t);
}

// One section holding every vertex, one three-index submesh per triangle (section-relative == global here).
struct Tri {
    std::uint32_t mesh = 0;
    float z = 0.0F;
    bool ccw = true;  // seen from +z
    std::uint32_t material = PICK_NO_MATERIAL;
};

[[nodiscard]] PickMeshGeometry buildGeometry(const std::vector<Tri>& tris, std::vector<std::uint8_t> flags = {}) {
    PickMeshGeometry g;
    g.materialDoubleSided = std::move(flags);
    for (const Tri& tri : tris) {
        const auto base = static_cast<std::uint32_t>(g.positions.size());
        g.positions.push_back(Vec3{0.0F, 0.0F, tri.z});
        g.positions.push_back(Vec3{1.0F, 0.0F, tri.z});
        g.positions.push_back(Vec3{0.0F, 1.0F, tri.z});
        const auto first = static_cast<std::uint32_t>(g.indices.size());
        g.indices.push_back(base);
        g.indices.push_back(tri.ccw ? base + 1 : base + 2);
        g.indices.push_back(tri.ccw ? base + 2 : base + 1);
        g.submeshes.push_back(PickSubmesh{.sourceMeshIndex = tri.mesh,
                                          .section = 0,
                                          .firstIndex = first,
                                          .indexCount = 3,
                                          .materialIndex = tri.material});
    }
    g.sections.push_back(PickSection{.firstVertex = 0, .vertexCount = static_cast<std::uint32_t>(g.positions.size())});
    return g;
}

constexpr Vec3 RAY_ORIGIN{0.25F, 0.25F, 5.0F};
constexpr Vec3 RAY_DOWN{0.0F, 0.0F, -1.0F};

[[nodiscard]] bool meshHit(const PickMeshGeometry& g, std::uint32_t mesh, std::optional<bool> ovr, bool mirrored,
                           float& t) {
    return rayMeshHit(RAY_ORIGIN, RAY_DOWN, g, mesh, ovr, mirrored, t);
}

[[nodiscard]] MeshCookResult cook(const std::vector<MeshCookPrimitive>& prims) {
    return cookMesh(MeshCookInput{.sourceGuid = Guid{1, 2}, .primitives = std::span<const MeshCookPrimitive>(prims)});
}

[[nodiscard]] CookedMeshParseResult parse(const MeshCookResult& cooked) {
    return parseCookedMesh(std::span<const std::byte>(cooked.bytes));
}

}  // namespace

TEST_CASE("pick_geometry: a facing triangle is hit at the exact t and outT keeps its sentinel on a miss (TR1)") {
    float t = SENTINEL;
    CHECK(hit({0.25F, 0.25F, 2.0F}, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(t == 2.0F);

    // Every refusal leaves outT alone: outside the triangle, from behind, at the far side of the origin.
    t = SENTINEL;
    CHECK_FALSE(hit({0.9F, 0.9F, 2.0F}, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(t == SENTINEL);
    CHECK_FALSE(hit({0.25F, 0.25F, -2.0F}, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Both, t));
    CHECK(t == SENTINEL);
    CHECK_FALSE(hit({0.25F, 0.25F, -2.0F}, {0.0F, 0.0F, 1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(t == SENTINEL);
    CHECK_FALSE(hit({-0.5F, 0.25F, 2.0F}, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Both, t));
    CHECK(t == SENTINEL);
    CHECK_FALSE(hit({0.25F, -0.5F, 2.0F}, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Both, t));
    CHECK(t == SENTINEL);
}

TEST_CASE("pick_geometry: Front, Back and Both follow the winding the eye sees (TR2)") {
    const Vec3 origin{0.25F, 0.25F, 2.0F};
    const Vec3 down{0.0F, 0.0F, -1.0F};
    float t = SENTINEL;
    CHECK(hit(origin, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    t = SENTINEL;
    CHECK_FALSE(hit(origin, down, TRI_A, TRI_B, TRI_C, PickSides::Back, t));
    CHECK(t == SENTINEL);
    CHECK(hit(origin, down, TRI_A, TRI_B, TRI_C, PickSides::Both, t));

    // Reversed winding: the other way round.
    t = SENTINEL;
    CHECK_FALSE(hit(origin, down, TRI_A, TRI_C, TRI_B, PickSides::Front, t));
    CHECK(t == SENTINEL);
    CHECK(hit(origin, down, TRI_A, TRI_C, TRI_B, PickSides::Back, t));
    CHECK(t == 2.0F);
    t = SENTINEL;
    CHECK(hit(origin, down, TRI_A, TRI_C, TRI_B, PickSides::Both, t));
    CHECK(t == 2.0F);
}

TEST_CASE("pick_geometry: degenerate, parallel, non-finite and behind-the-origin inputs never hit (TR3)") {
    const Vec3 origin{0.25F, 0.25F, 2.0F};
    const Vec3 down{0.0F, 0.0F, -1.0F};
    float t = SENTINEL;
    const auto miss = [&t](Vec3 o, Vec3 d, Vec3 a, Vec3 b, Vec3 c) {
        t = SENTINEL;
        const bool h = rayTriangleHit(o, d, a, b, c, PickSides::Both, t);
        return !h && t == SENTINEL;
    };
    CHECK(miss(origin, down, TRI_A, TRI_A, TRI_C));                                         // coincident
    CHECK(miss(origin, down, TRI_A, TRI_B, TRI_B));                                         // coincident
    CHECK(miss(origin, down, {0.0F, 0.0F, 0.0F}, {1.0F, 1.0F, 0.0F}, {2.0F, 2.0F, 0.0F}));  // collinear
    CHECK(miss({-1.0F, 0.25F, 0.0F}, {1.0F, 0.0F, 0.0F}, TRI_A, TRI_B, TRI_C));             // parallel, in the plane
    CHECK(miss({-1.0F, 0.25F, 1.0F}, {1.0F, 0.0F, 0.0F}, TRI_A, TRI_B, TRI_C));             // parallel, above it
    CHECK(miss(origin, down, {NAN_F, 0.0F, 0.0F}, TRI_B, TRI_C));
    CHECK(miss(origin, down, {INF, 0.0F, 0.0F}, TRI_B, TRI_C));
    CHECK(miss(origin, down, TRI_A, {0.0F, -INF, 0.0F}, TRI_C));
    CHECK(miss({NAN_F, 0.25F, 2.0F}, down, TRI_A, TRI_B, TRI_C));
    CHECK(miss(origin, {NAN_F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C));
    CHECK(miss(origin, {0.0F, 0.0F, 0.0F}, TRI_A, TRI_B, TRI_C));   // zero direction
    CHECK(miss({0.25F, 0.25F, -2.0F}, down, TRI_A, TRI_B, TRI_C));  // behind the origin
    CHECK(miss({0.25F, 0.25F, 0.0F}, down, TRI_A, TRI_B, TRI_C));   // t == 0
}

TEST_CASE("pick_geometry: the barycentric epsilon closes a shared edge without fattening the silhouette (TR4)") {
    const Vec3 down{0.0F, 0.0F, -1.0F};
    float t = SENTINEL;
    CHECK(hit({-5.0e-7F, 0.5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(hit({0.5F, -5.0e-7F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    t = SENTINEL;
    CHECK_FALSE(hit({-2.0e-5F, 0.5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK_FALSE(hit({0.5F, -2.0e-5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(t == SENTINEL);

    // A unit quad split on its diagonal, turned about an oblique axis, scaled and moved: every ray aimed at the
    // shared diagonal hits one of the two triangles.
    const Quat turn = engine::fromAxisAngle(engine::normalize(Vec3{1.0F, 2.0F, 3.0F}), engine::radians(37.0F));
    const Vec3 shift{1.5F, -2.0F, 0.7F};
    const auto place = [&](Vec3 p) { return (turn * (p * 3.7F)) + shift; };
    const Vec3 q0 = place({0.0F, 0.0F, 0.0F});
    const Vec3 q1 = place({1.0F, 0.0F, 0.0F});
    const Vec3 q2 = place({1.0F, 1.0F, 0.0F});
    const Vec3 q3 = place({0.0F, 1.0F, 0.0F});
    const Vec3 normal = engine::normalize(engine::cross(q1 - q0, q3 - q0));
    for (int i = 1; i <= 17; ++i) {
        const Vec3 onDiagonal = q0 + ((q2 - q0) * (static_cast<float>(i) / 18.0F));
        float tA = SENTINEL;
        float tB = SENTINEL;
        const bool a = hit(onDiagonal + (normal * 5.0F), -normal, q0, q1, q2, PickSides::Both, tA);
        const bool b = hit(onDiagonal + (normal * 5.0F), -normal, q0, q2, q3, PickSides::Both, tB);
        CAPTURE(i);
        CHECK((a || b));
        CHECK(std::fabs((a ? tA : tB) - 5.0F) < 1.0e-3F);
    }
}

TEST_CASE("pick_geometry: the epsilon also closes the third edge, u + v == 1, and no further (TR16)") {
    // TR4 probes the u == 0 and v == 0 edges, where the third edge's test is not the one deciding. Here the ray
    // runs straight down onto the hypotenuse (x + y == 1) of the axis-aligned triangle, in exact arithmetic: u is
    // the origin's x and v its y.
    const Vec3 down{0.0F, 0.0F, -1.0F};
    float t = SENTINEL;
    CHECK(hit({0.5F, 0.5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));  // exactly on the edge
    CHECK(t == 1.0F);
    t = SENTINEL;
    CHECK(hit({0.5F, 0.5F + 5.0e-7F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));  // just outside
    CHECK(t == 1.0F);
    t = SENTINEL;
    CHECK(hit({0.5F + 5.0e-7F, 0.5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    t = SENTINEL;
    CHECK_FALSE(hit({0.5F, 0.5F + 2.0e-5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));  // too far
    CHECK_FALSE(hit({0.5F + 2.0e-5F, 0.5F, 1.0F}, down, TRI_A, TRI_B, TRI_C, PickSides::Front, t));
    CHECK(t == SENTINEL);
}

TEST_CASE("pick_geometry: doubling the direction halves t exactly (TR5)") {
    float t1 = SENTINEL;
    float t2 = SENTINEL;
    const Vec3 origin{0.25F, 0.25F, 2.0F};
    REQUIRE(hit(origin, {0.0F, 0.0F, -1.0F}, TRI_A, TRI_B, TRI_C, PickSides::Front, t1));
    REQUIRE(hit(origin, {0.0F, 0.0F, -2.0F}, TRI_A, TRI_B, TRI_C, PickSides::Front, t2));
    CHECK(t1 == 2.0F);
    CHECK(t2 == 1.0F);
}

TEST_CASE("pick_geometry: rayMeshHit filters by source mesh and answers the nearest hit (TR6)") {
    // Mesh 0: a far triangle (z 0) in submesh 0, a nearer one (z 1) in submesh 1. Mesh 1: the nearest, z 3.
    const PickMeshGeometry g =
        buildGeometry({Tri{.mesh = 0, .z = 0.0F}, Tri{.mesh = 0, .z = 1.0F}, Tri{.mesh = 1, .z = 3.0F}});
    float t = SENTINEL;
    REQUIRE(meshHit(g, 0, std::nullopt, false, t));
    CHECK(t == 4.0F);
    t = SENTINEL;
    REQUIRE(meshHit(g, 1, std::nullopt, false, t));
    CHECK(t == 2.0F);
    t = SENTINEL;
    CHECK_FALSE(meshHit(g, 2, std::nullopt, false, t));
    CHECK(t == SENTINEL);
}

TEST_CASE("pick_geometry: sides come from the submesh's material, the override and the mirror (TR7)") {
    // A triangle seen clockwise from +z: a back face for the ray.
    const auto backFacing = [](std::uint32_t material, std::vector<std::uint8_t> flags) {
        return buildGeometry({Tri{.mesh = 0, .z = 0.0F, .ccw = false, .material = material}}, std::move(flags));
    };
    float t = SENTINEL;
    CHECK_FALSE(meshHit(backFacing(0, {0}), 0, std::nullopt, false, t));
    CHECK(t == SENTINEL);
    CHECK(meshHit(backFacing(0, {1}), 0, std::nullopt, false, t));

    // The override replaces the own flag in both directions.
    t = SENTINEL;
    CHECK(meshHit(backFacing(0, {0}), 0, true, false, t));
    t = SENTINEL;
    CHECK_FALSE(meshHit(backFacing(0, {1}), 0, false, false, t));
    CHECK(t == SENTINEL);

    // No material and an index past the flags are the renderer's single-sided default.
    CHECK_FALSE(meshHit(backFacing(PICK_NO_MATERIAL, {1}), 0, std::nullopt, false, t));
    CHECK_FALSE(meshHit(backFacing(5, {1}), 0, std::nullopt, false, t));

    // Mirrored: a single-sided submesh shows its local back face and hides its front face.
    CHECK(meshHit(backFacing(0, {0}), 0, std::nullopt, true, t));
    const PickMeshGeometry front = buildGeometry({Tri{.mesh = 0, .z = 0.0F, .ccw = true, .material = 0}}, {0});
    t = SENTINEL;
    CHECK_FALSE(meshHit(front, 0, std::nullopt, true, t));
    CHECK(t == SENTINEL);
    // A double-sided submesh hits both ways whether or not it is mirrored.
    const PickMeshGeometry both = buildGeometry({Tri{.mesh = 0, .z = 0.0F, .ccw = true, .material = 0}}, {1});
    CHECK(meshHit(both, 0, std::nullopt, true, t));
    CHECK(meshHit(backFacing(0, {1}), 0, std::nullopt, true, t));
}

TEST_CASE("pick_geometry: hostile geometry is a miss and never a read (TR8)") {
    const PickMeshGeometry base = buildGeometry({Tri{.mesh = 0, .z = 0.0F}});
    float t = SENTINEL;
    REQUIRE(meshHit(base, 0, std::nullopt, false, t));

    // Each hostile geometry is the base plus one bad submesh of mesh 1; the base triangle (mesh 0) still hits.
    const auto withBad = [&base](PickSubmesh bad, const std::vector<std::uint32_t>& extraIndices,
                                 std::optional<PickSection> extraSection) {
        PickMeshGeometry g = base;
        for (const std::uint32_t index : extraIndices) {
            g.indices.push_back(index);
        }
        if (extraSection) {
            g.sections.push_back(*extraSection);
        }
        g.submeshes.push_back(bad);
        return g;
    };
    const auto hostile = [&](const PickMeshGeometry& g) {
        float local = SENTINEL;
        const bool bad = meshHit(g, 1, std::nullopt, false, local);
        float good = SENTINEL;
        const bool ok = meshHit(g, 0, std::nullopt, false, good);
        return !bad && local == SENTINEL && ok && good == 5.0F;
    };
    // An index at or past the section's vertex count.
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 0, .firstIndex = 3, .indexCount = 3}, {0, 1, 7}, {})));
    // A section that does not exist.
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 5, .firstIndex = 0, .indexCount = 3}, {}, {})));
    // The two index-range arms below compute against the base's three indices.
    REQUIRE(base.indices.size() == 3U);
    // A count longer than the whole index array: `count <= size` refuses it, and a subtraction-only check would
    // underflow `size - count` and accept it.
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 0, .firstIndex = 0xFFFFFFFEU, .indexCount = 6}, {}, {})));
    // firstIndex + indexCount wraps a 32-bit add to 1, which fits the 3-index array, so only
    // `first <= size - count` refuses it; an addition-form check done in 32 bits accepts it and reads
    // indices[0xFFFFFFFE].
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 0, .firstIndex = 0xFFFFFFFEU, .indexCount = 3}, {}, {})));
    // A range past the end of the index array without wrapping.
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 0, .firstIndex = 1, .indexCount = 30}, {}, {})));
    // A section whose range does not fit positions: too long, and wrapping.
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 1, .firstIndex = 0, .indexCount = 3}, {},
                          PickSection{.firstVertex = 0, .vertexCount = 10})));
    CHECK(hostile(withBad({.sourceMeshIndex = 1, .section = 1, .firstIndex = 0, .indexCount = 3}, {},
                          PickSection{.firstVertex = 0xFFFFFFFFU, .vertexCount = 3})));

    // A trailing remainder of an index count that is not a multiple of three is ignored; the triangle before
    // it still hits, and an out-of-range triangle next to an in-range one is skipped on its own.
    PickMeshGeometry four = base;
    four.indices.push_back(2);
    four.submeshes.front().indexCount = 4;
    t = SENTINEL;
    CHECK(meshHit(four, 0, std::nullopt, false, t));
    PickMeshGeometry mixed = base;
    mixed.indices = {0, 1, 9, 0, 1, 2};
    mixed.submeshes.front().indexCount = 6;
    t = SENTINEL;
    CHECK(meshHit(mixed, 0, std::nullopt, false, t));

    // An empty geometry hits nothing.
    t = SENTINEL;
    CHECK_FALSE(meshHit(PickMeshGeometry{}, 0, std::nullopt, false, t));
    CHECK(t == SENTINEL);
}

TEST_CASE("pick_geometry: the copy of a two-section mesh tiles positions and keeps indices section-relative (TR9)") {
    const std::vector<Vec3> posA = {{0.0F, 0.0F, 0.0F}, {1.0F, 0.0F, 0.0F}, {0.0F, 1.0F, 0.0F}};
    const std::vector<std::uint32_t> idxA = {0, 1, 2};
    const std::vector<Vec3> posB = {{2.0F, 0.0F, 0.0F}, {3.0F, 0.0F, 0.0F}, {3.0F, 1.0F, 0.0F}, {2.0F, 1.0F, 0.5F}};
    const std::vector<Vec3> norB(4, Vec3{0.0F, 0.0F, 1.0F});
    const std::vector<Vec2> uvB = {{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}};
    const std::vector<std::uint32_t> idxB = {0, 1, 2, 0, 2, 3};

    std::vector<MeshCookPrimitive> prims(2);
    prims[0].sourceMeshIndex = 0;
    prims[0].materialIndex = 3;
    prims[0].positions = posA;
    prims[0].indices = idxA;
    prims[1].sourceMeshIndex = 1;
    prims[1].positions = posB;
    prims[1].normals = norB;
    prims[1].uv0 = uvB;
    prims[1].indices = idxB;

    const MeshCookResult cooked = cook(prims);
    const CookedMeshParseResult parsed = parse(cooked);
    REQUIRE(parsed.status == CookedMeshStatus::Ok);
    REQUIRE(parsed.mesh.sections.size() == 2);
    REQUIRE(parsed.mesh.submeshes.size() == 2);

    const PickMeshGeometry g = pickGeometryFromCookedMesh(parsed.mesh);
    REQUIRE(g.sections.size() == 2);
    REQUIRE(g.submeshes.size() == 2);
    CHECK(g.sections[0].firstVertex == 0);
    CHECK(g.sections[1].firstVertex == g.sections[0].vertexCount);
    CHECK(g.positions.size() == g.sections[0].vertexCount + g.sections[1].vertexCount);
    CHECK(g.indices.size() == parsed.mesh.indexCount);

    for (std::size_t k = 0; k < g.submeshes.size(); ++k) {
        CAPTURE(k);
        const auto& cookedSub = parsed.mesh.submeshes[k];
        const PickSubmesh& sub = g.submeshes[k];
        CHECK(sub.sourceMeshIndex == cookedSub.sourceMeshIndex);
        CHECK(sub.section == cookedSub.sectionIndex);
        CHECK(sub.firstIndex == cookedSub.firstIndex);
        CHECK(sub.indexCount == cookedSub.indexCount);
        CHECK(sub.materialIndex == cookedSub.materialIndex);

        const std::vector<Vec3>& wantPositions = cookedSub.sourceMeshIndex == 0 ? posA : posB;
        const std::vector<std::uint32_t>& wantIndices = cookedSub.sourceMeshIndex == 0 ? idxA : idxB;
        const PickSection& section = g.sections[sub.section];
        REQUIRE(section.vertexCount == wantPositions.size());
        for (std::uint32_t v = 0; v < section.vertexCount; ++v) {
            CHECK(g.positions[section.firstVertex + v] == wantPositions[v]);
        }
        REQUIRE(sub.indexCount == wantIndices.size());
        for (std::uint32_t i = 0; i < sub.indexCount; ++i) {
            CHECK(g.indices[sub.firstIndex + i] == wantIndices[i]);  // never rebased into the concatenation
        }
    }
    CHECK(g.submeshes[0].materialIndex == (g.submeshes[0].sourceMeshIndex == 0 ? 3U : PICK_NO_MATERIAL));
}

TEST_CASE("pick_geometry: a 65,537-vertex primitive copies its 32-bit indices (TR10)") {
    std::vector<Vec3> positions;
    positions.reserve(65537);
    for (std::uint32_t i = 0; i < 65537; ++i) {
        positions.push_back(Vec3{static_cast<float>(i) * 0.001F, static_cast<float>(i % 7), 0.0F});
    }
    const std::vector<std::uint32_t> indices = {0, 1, 65536, 65536, 65535, 1, 2, 65536, 3};
    std::vector<MeshCookPrimitive> prims(1);
    prims[0].positions = positions;
    prims[0].indices = indices;

    const MeshCookResult cooked = cook(prims);
    const CookedMeshParseResult parsed = parse(cooked);
    REQUIRE(parsed.status == CookedMeshStatus::Ok);
    REQUIRE(parsed.mesh.indexType == CookedIndexType::Uint32);

    const PickMeshGeometry g = pickGeometryFromCookedMesh(parsed.mesh);
    CHECK(g.indices == indices);
    REQUIRE(g.positions.size() == positions.size());
    CHECK(g.positions.back() == positions.back());
}

TEST_CASE("pick_geometry: a skinned mesh's positions are read at the section's stride (TR11)") {
    const std::vector<Vec3> positions = {
        {0.5F, 1.5F, 2.5F}, {-1.25F, 3.0F, 0.125F}, {7.0F, -8.0F, 9.0F}, {0.0625F, 0.03125F, -0.015625F}};
    const std::vector<Vec3> normals(4, Vec3{0.0F, 1.0F, 0.0F});
    const std::vector<Vec2> uv = {{0.0F, 0.0F}, {1.0F, 0.0F}, {1.0F, 1.0F}, {0.0F, 1.0F}};
    const std::vector<std::array<std::uint16_t, 4>> joints(4, std::array<std::uint16_t, 4>{1, 2, 3, 4});
    const std::vector<Vec4> weights(4, Vec4{0.25F, 0.25F, 0.25F, 0.25F});
    const std::vector<std::uint32_t> indices = {0, 1, 2, 0, 2, 3};
    std::vector<MeshCookPrimitive> prims(1);
    prims[0].positions = positions;
    prims[0].normals = normals;
    prims[0].uv0 = uv;
    prims[0].joints = joints;
    prims[0].weights = weights;
    prims[0].indices = indices;

    const MeshCookResult cooked = cook(prims);
    const CookedMeshParseResult parsed = parse(cooked);
    REQUIRE(parsed.status == CookedMeshStatus::Ok);
    REQUIRE(parsed.mesh.sections.size() == 1);
    CHECK(parsed.mesh.sections[0].vertexStride > 12);

    const PickMeshGeometry g = pickGeometryFromCookedMesh(parsed.mesh);
    REQUIRE(g.positions.size() == positions.size());
    for (std::size_t i = 0; i < positions.size(); ++i) {
        CAPTURE(i);
        CHECK(g.positions[i] == positions[i]);
    }
}

TEST_CASE("pick_geometry: the three primitive sets match the renderer's generator, clamped and built once (TR12)") {
    using engine::render::makePrimitiveGeometry;
    using engine::render::PrimitiveId;
    constexpr std::array<std::size_t, 3> VERTEX_COUNTS = {24, 289, 4};
    constexpr std::array<std::size_t, 3> TRIANGLE_COUNTS = {12, 512, 2};
    for (std::uint32_t p = 0; p < 3; ++p) {
        CAPTURE(p);
        const PickMeshGeometry& g = primitivePickGeometry(p);
        const engine::render::PrimitiveGeometry want = makePrimitiveGeometry(static_cast<PrimitiveId>(p));
        REQUIRE(g.positions.size() == VERTEX_COUNTS[p]);
        CHECK(g.indices.size() == TRIANGLE_COUNTS[p] * 3);
        REQUIRE(g.positions.size() == want.vertices.size());
        for (std::size_t i = 0; i < want.vertices.size(); ++i) {
            CHECK(g.positions[i] == want.vertices[i].position);
        }
        REQUIRE(g.indices.size() == want.indices.size());
        for (std::size_t i = 0; i < want.indices.size(); ++i) {
            CHECK(g.indices[i] == std::uint32_t{want.indices[i]});
        }
        REQUIRE(g.submeshes.size() == 1);
        CHECK(g.submeshes[0].sourceMeshIndex == 0);
        CHECK(g.submeshes[0].materialIndex == PICK_NO_MATERIAL);
        CHECK(&primitivePickGeometry(p) == &g);
    }
    const PickMeshGeometry& cube = primitivePickGeometry(0);
    CHECK(&primitivePickGeometry(3) == &cube);
    CHECK(&primitivePickGeometry(99) == &cube);
    CHECK(&primitivePickGeometry(0xFFFFFFFFU) == &cube);
}

TEST_CASE("pick_geometry: the lookup keeps sorted meshes and sidedness per guid (TR13)") {
    const auto geometryOf = [](std::size_t positions, std::size_t indices) {
        PickMeshGeometry g;
        g.positions.assign(positions, Vec3{});
        g.indices.assign(indices, 0U);
        return g;
    };
    PickGeometryLookup lookup;
    constexpr std::array<std::uint64_t, 9> ORDER = {7, 3, 9, 1, 5, 8, 2, 6, 4};
    for (const std::uint64_t n : ORDER) {
        lookup.setMesh(Guid{n * 1000, n}, geometryOf(n, 3));
    }
    CHECK(lookup.meshCount() == 9);
    for (std::uint64_t n = 1; n <= 9; ++n) {
        CAPTURE(n);
        const PickMeshGeometry* found = lookup.findMesh(Guid{n * 1000, n});
        REQUIRE(found != nullptr);
        CHECK(found->positions.size() == n);
    }
    CHECK(lookup.findMesh(Guid{77, 77}) == nullptr);

    // A nil guid is refused by both setters.
    lookup.setMesh(Guid{}, geometryOf(2, 3));
    lookup.setMaterialSides(Guid{}, true);
    CHECK(lookup.meshCount() == 9);
    CHECK(lookup.findMesh(Guid{}) == nullptr);
    CHECK_FALSE(lookup.materialDoubleSided(Guid{}).has_value());

    // setMesh on a present guid replaces it wholesale.
    lookup.setMesh(Guid{5000, 5}, geometryOf(40, 6));
    CHECK(lookup.meshCount() == 9);
    REQUIRE(lookup.findMesh(Guid{5000, 5}) != nullptr);
    CHECK(lookup.findMesh(Guid{5000, 5})->positions.size() == 40);

    // Sidedness: absent, set, replaced.
    CHECK_FALSE(lookup.materialDoubleSided(Guid{5000, 5}).has_value());
    lookup.setMaterialSides(Guid{5000, 5}, true);
    lookup.setMaterialSides(Guid{6000, 6}, false);
    REQUIRE(lookup.materialDoubleSided(Guid{5000, 5}).has_value());
    CHECK(*lookup.materialDoubleSided(Guid{5000, 5}));
    REQUIRE(lookup.materialDoubleSided(Guid{6000, 6}).has_value());
    CHECK_FALSE(*lookup.materialDoubleSided(Guid{6000, 6}));
    lookup.setMaterialSides(Guid{5000, 5}, false);
    CHECK_FALSE(*lookup.materialDoubleSided(Guid{5000, 5}));

    // remove drops that guid's mesh AND sidedness and nothing else.
    lookup.remove(Guid{5000, 5});
    CHECK(lookup.findMesh(Guid{5000, 5}) == nullptr);
    CHECK_FALSE(lookup.materialDoubleSided(Guid{5000, 5}).has_value());
    CHECK(lookup.meshCount() == 8);
    CHECK(lookup.findMesh(Guid{4000, 4}) != nullptr);
    CHECK(lookup.materialDoubleSided(Guid{6000, 6}).has_value());
    lookup.remove(Guid{12345, 6789});  // absent: a no-op
    CHECK(lookup.meshCount() == 8);

    lookup.clear();
    CHECK(lookup.meshCount() == 0);
    CHECK(lookup.findMesh(Guid{4000, 4}) == nullptr);
    CHECK_FALSE(lookup.materialDoubleSided(Guid{6000, 6}).has_value());
    CHECK(lookup.retainedBytes() == 0);

    // The byte count is the bulk only: 12 per position and 4 per index, never capacity or tables.
    PickMeshGeometry gate = geometryOf(258, 522);
    gate.positions.reserve(4000);
    gate.submeshes.assign(50, PickSubmesh{});
    gate.sections.assign(50, PickSection{});
    gate.materialDoubleSided.assign(50, 1);
    CHECK(gate.retainedBytes() == 5184);
    lookup.setMesh(Guid{1, 1}, std::move(gate));
    lookup.setMesh(Guid{2, 2}, geometryOf(10, 3));
    CHECK(lookup.retainedBytes() == 5184 + (10 * 12) + (3 * 4));
    CHECK(lookup.meshCount() == 2);
}

TEST_CASE("pick_geometry: hasMesh answers by source mesh value and an empty set is zero bytes (TR14)") {
    PickMeshGeometry g;
    g.submeshes.push_back(PickSubmesh{.sourceMeshIndex = 5});
    g.submeshes.push_back(PickSubmesh{.sourceMeshIndex = 2});
    CHECK(g.hasMesh(5));
    CHECK(g.hasMesh(2));
    CHECK_FALSE(g.hasMesh(0));
    CHECK_FALSE(g.hasMesh(1));
    CHECK_FALSE(g.hasMesh(3));
    CHECK_FALSE(PickMeshGeometry{}.hasMesh(0));
    CHECK(PickMeshGeometry{}.retainedBytes() == 0);
}

// ---- the click-cost bench (TR15) ----------------------------------------------------------------------------------
// SKIPPED BY DEFAULT (doctest's own decorator, run only under --no-skip): it measures, it asserts no time, and it
// reads two environment variables, which no case CI runs may do. AERO_PICK_BENCH_MODEL is an absolute model path;
// AERO_PICK_BENCH_REPEATS is how many times the 33 x 33 click grid is run (default 15).
namespace {

[[nodiscard]] bool benchImportSucceeded(engine::editor::ImportStatus status) noexcept {
    return status == engine::editor::ImportStatus::Ok || status == engine::editor::ImportStatus::Truncated;
}

constexpr int BENCH_GRID = 33;
constexpr float BENCH_NDC_EXTENT = 0.9F;
constexpr float BENCH_ASPECT = 16.0F / 9.0F;
constexpr engine::Vec2 BENCH_VIEWPORT_POINTS{1280.0F, 720.0F};

[[nodiscard]] long benchRepeats() {
    const char* const text = std::getenv("AERO_PICK_BENCH_REPEATS");
    if (text == nullptr) {
        return 15;
    }
    const long value = std::strtol(text, nullptr, 10);
    return value > 0 ? value : 15;
}

}  // namespace

TEST_CASE("pick_geometry: the click-cost bench over the model AERO_PICK_BENCH_MODEL names (TR15)" * doctest::skip()) {
    const char* const modelEnv = std::getenv("AERO_PICK_BENCH_MODEL");
    REQUIRE(modelEnv != nullptr);
    const std::filesystem::path modelPath{modelEnv};
    const std::string leaf = modelPath.filename().string();
    const std::filesystem::path folder = modelPath.parent_path();

    // The import the way SceneAssetLoader::loadModel does it: Structure, the external buffers, then Full.
    const engine::editor::FileBytesResult modelBytes =
        engine::editor::readFileBytes(modelPath.string(), engine::editor::MAX_MODEL_FILE_BYTES);
    REQUIRE(modelBytes.bytes.has_value());
    const std::span<const std::byte> bytes =
        std::as_bytes(std::span<const char>{modelBytes.bytes->data(), modelBytes.bytes->size()});
    std::vector<engine::editor::ExternalBuffer> externals;
    if (engine::editor::modelImporterNeedsExternalBuffers(leaf)) {
        const engine::editor::ImportResult structure = engine::editor::importModel(
            leaf, "", bytes, engine::editor::ImportSettings{}, engine::editor::ImportDepth::Structure, {});
        REQUIRE(benchImportSucceeded(structure.status));
        for (const std::string& uri : structure.externalUris) {
            engine::editor::FileBytesResult buffer =
                engine::editor::readFileBytes((folder / uri).string(), engine::editor::MAX_EXTERNAL_BYTES_PER_MODEL);
            REQUIRE(buffer.bytes.has_value());
            externals.push_back(engine::editor::ExternalBuffer{uri, std::move(*buffer.bytes)});
        }
    }
    const engine::editor::ImportResult imported = engine::editor::importModel(
        leaf, "", bytes, engine::editor::ImportSettings{}, engine::editor::ImportDepth::Full, externals);
    REQUIRE(benchImportSucceeded(imported.status));

    const Guid modelGuid{7001, 7001};
    const MeshCookResult cooked = engine::editor::cookImportedModel(imported.model, modelGuid);
    REQUIRE_FALSE(cooked.bytes.empty());
    const CookedMeshParseResult parsed = parseCookedMesh(cooked.bytes);
    REQUIRE(parsed.status == CookedMeshStatus::Ok);
    PickMeshGeometry geometry = pickGeometryFromCookedMesh(parsed.mesh);
    // The worst case: every material double-sided, so no triangle is refused by its side.
    geometry.materialDoubleSided.assign(std::max<std::size_t>(imported.model.materials.size(), 1U), 1);
    MESSAGE("model " << leaf << ": " << geometry.positions.size() << " vertices, " << geometry.indices.size() / 3U
                     << " triangles, " << geometry.retainedBytes() << " retained bytes, " << geometry.submeshes.size()
                     << " submeshes");

    // One entity per source mesh at the origin, its box folded the way the loader folds it.
    engine::editor::MeshBoundsLookup bounds;
    std::vector<std::pair<std::uint32_t, engine::editor::Aabb>> boxes;
    for (const engine::assets::CookedSubmesh& submesh : parsed.mesh.submeshes) {
        auto it = std::find_if(boxes.begin(), boxes.end(),
                               [&](const std::pair<std::uint32_t, engine::editor::Aabb>& box) noexcept {
                                   return box.first == submesh.sourceMeshIndex;
                               });
        if (it == boxes.end()) {
            boxes.emplace_back(submesh.sourceMeshIndex, engine::editor::Aabb::empty());
            it = boxes.end() - 1;
        }
        it->second.expand(submesh.bounds.min);
        it->second.expand(submesh.bounds.max);
    }
    engine::World world;
    engine::editor::Aabb whole = engine::editor::Aabb::empty();
    for (const std::pair<std::uint32_t, engine::editor::Aabb>& box : boxes) {
        bounds.set(engine::editor::MeshBoundsKey{.mesh = modelGuid, .meshIndex = box.first}, box.second);
        whole.expand(box.second.min);
        whole.expand(box.second.max);
        const engine::Entity entity = world.create();
        world.add<engine::Transform>(entity, engine::Transform{});
        engine::MeshRenderer renderer;
        renderer.mesh = modelGuid;
        renderer.meshIndex = box.first;
        world.add<engine::MeshRenderer>(entity, renderer);
    }
    PickGeometryLookup lookup;
    lookup.setMesh(modelGuid, std::move(geometry));
    REQUIRE(whole.valid());

    engine::editor::EditorCamera camera;
    camera.focusOn(whole, BENCH_ASPECT);

    const long repeats = benchRepeats();
    std::vector<double> perClickMicros;  // each repeat's mean over the grid
    double slowestMicros = 0.0;
    int hits = 0;
    for (long repeat = 0; repeat < repeats; ++repeat) {
        double total = 0.0;
        for (int row = 0; row < BENCH_GRID; ++row) {
            for (int column = 0; column < BENCH_GRID; ++column) {
                const engine::Vec2 ndc{-BENCH_NDC_EXTENT + (2.0F * BENCH_NDC_EXTENT * static_cast<float>(column) /
                                                            static_cast<float>(BENCH_GRID - 1)),
                                       -BENCH_NDC_EXTENT + (2.0F * BENCH_NDC_EXTENT * static_cast<float>(row) /
                                                            static_cast<float>(BENCH_GRID - 1))};
                const engine::editor::PickRequest request{.ndc = ndc,
                                                          .aspect = BENCH_ASPECT,
                                                          .viewportSizePoints = BENCH_VIEWPORT_POINTS,
                                                          .meshBounds = &bounds,
                                                          .meshGeometry = &lookup};
                const auto start = std::chrono::steady_clock::now();
                const engine::editor::PickResult result = engine::editor::pickEntity(world, camera, request);
                const auto stop = std::chrono::steady_clock::now();
                const double micros = std::chrono::duration<double, std::micro>(stop - start).count();
                total += micros;
                slowestMicros = std::max(slowestMicros, micros);
                hits += result.hit() ? 1 : 0;
            }
        }
        perClickMicros.push_back(total / static_cast<double>(BENCH_GRID * BENCH_GRID));
    }
    std::sort(perClickMicros.begin(), perClickMicros.end());
    const double median = perClickMicros[perClickMicros.size() / 2U];
    MESSAGE("clicks: " << BENCH_GRID * BENCH_GRID << " x " << repeats << ", hits " << hits << ", median per click "
                       << median << " us, slowest click " << slowestMicros << " us");
    CHECK(hits > 0);
}
