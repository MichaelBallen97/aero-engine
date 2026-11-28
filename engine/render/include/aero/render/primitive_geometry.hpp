#pragma once
// Aero Engine — procedural built-in primitive geometry (task 1.4.1), public since task F.1.1: the
// editor's pick tests the triangles the renderer draws, so ForwardRenderer::create() (which calls
// these once per primitive to build its GPU catalog) and the pick both read one generator. Uint16
// indices throughout (every primitive's vertex count fits
// comfortably). Task 3.4.1 grew every vertex to the full 48-byte MeshVertex — position, normal,
// tangent (w = glTF handedness, always +1 here) and uv, all ANALYTIC; the three parameterizations
// are written out in primitives.cpp's header comment, and their invariants (|T . N| ~ 0, |T| ~ 1,
// w = +1, UVs inside [0,1]) are pinned by a tier-0 case so a broken tangent is a red test rather
// than a subtly wrong normal map.

#include <aero/render/mesh.hpp>

#include <cstdint>
#include <vector>

namespace engine::render {

struct PrimitiveGeometry {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint16_t> indices;
};

// A unit cube in [-0.5, 0.5]^3 (matching samples/phase-0-cube/cube_mesh.hpp's construction): 24
// vertices (4 per face — per-face normals need unshared corners), 36 indices, outward-CCW winding.
[[nodiscard]] PrimitiveGeometry makeCube();

// A UV sphere of radius 0.5 (matching the cube's [-0.5, 0.5] scale), centered at the origin:
// RINGS=16 x SECTORS=16 (17x17 = 289 vertices, 16*16*6 = 1536 indices — both fit Uint16), normal =
// normalized position (a unit sphere's own outward normal).
[[nodiscard]] PrimitiveGeometry makeSphere();

// A 1x1 quad in the XZ plane centered at the origin, normal +Y, 4 vertices / 6 indices, CCW viewed
// from +Y (the plane's "front"). Its axis pair is (u=+X, v=-Z) since task 3.4.1, so the tangent is
// +X; u x v == +Y still holds.
[[nodiscard]] PrimitiveGeometry makePlane();

// The one dispatch from a catalog id to its generator; a `switch` with no `default:`, so a new id is a
// compile warning here. PrimitiveId::Count answers an EMPTY geometry; the renderer's catalog loop
// never asks for it.
[[nodiscard]] PrimitiveGeometry makePrimitiveGeometry(PrimitiveId id);

}  // namespace engine::render
