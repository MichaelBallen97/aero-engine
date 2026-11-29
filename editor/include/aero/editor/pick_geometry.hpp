#pragma once
// Aero Engine -- engine::editor pick geometry (task F.1.1): the triangles a click tests, the ray-vs-triangle
// test, the per-mesh narrow phase, the copy out of a cooked mesh, the three primitive sets and the lookup
// that holds one set per loaded model.
//
// PUBLIC and PURE: no ImGui, no entt, no render or scene_render type in this header, no disk, no logging
// (picking.hpp's placement-held rule). The cooked mesh is forward-declared, so a header that includes this
// one (picking.hpp) stays light; pick_geometry.cpp is the one TU that names the assets and render headers.
//
// Front is counter-clockwise as the eye sees it: the forward pass culls the back face with a
// counter-clockwise front, and the primitives are outward-CCW. A mirrored entity (negative model
// determinant) shows its LOCAL back faces, so the test is done in local space with the determinant's sign
// already known and no world-space vertex is ever formed.

#include <aero/core/guid.hpp>
#include <aero/core/math.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace engine::assets {
struct CookedMesh;
}  // namespace engine::assets

namespace engine::editor {

// == assets::COOKED_INVALID_MATERIAL (a static_assert in pick_geometry.cpp holds the two together).
inline constexpr std::uint32_t PICK_NO_MATERIAL = 0xFFFFFFFFU;
// Each barycentric coordinate may fall this far outside [0, 1] and still hit: two triangles sharing an edge
// each round their own coordinates, and a ray exactly on the edge could be refused by both. Not watertight
// at extreme size-to-distance ratios.
inline constexpr float PICK_BARYCENTRIC_EPSILON = 1.0e-5F;

// Which LOCAL winding a ray may hit.
enum class PickSides : std::uint8_t { Front = 0, Back, Both };

// Double sided wins; otherwise a mirrored entity's visible faces are its local back faces.
[[nodiscard]] constexpr PickSides pickSidesFor(bool doubleSided, bool mirrored) noexcept {
    return doubleSided ? PickSides::Both : (mirrored ? PickSides::Back : PickSides::Front);
}

// A range of PickMeshGeometry::positions.
struct PickSection {
    std::uint32_t firstVertex = 0;
    std::uint32_t vertexCount = 0;
};

// One cooked submesh, its fields verbatim.
struct PickSubmesh {
    std::uint32_t sourceMeshIndex = 0;
    std::uint32_t section = 0;     // into PickMeshGeometry::sections
    std::uint32_t firstIndex = 0;  // into PickMeshGeometry::indices, index units
    std::uint32_t indexCount = 0;
    std::uint32_t materialIndex = PICK_NO_MATERIAL;
};

// One MODEL: every section's positions concatenated in section order, one index array, widened and
// SECTION-RELATIVE exactly as stored (docs/09 9.5).
struct PickMeshGeometry {
    std::vector<Vec3> positions;
    std::vector<PickSection> sections;
    std::vector<std::uint32_t> indices;
    std::vector<PickSubmesh> submeshes;             // cooked submesh order
    std::vector<std::uint8_t> materialDoubleSided;  // per SOURCE material, 0/1: what the renderer draws it with

    // Any submesh carrying that sourceMeshIndex (the value, not the position in the vector).
    [[nodiscard]] bool hasMesh(std::uint32_t meshIndex) const noexcept;
    // positions * sizeof(Vec3) + indices * 4: the bulk that scales with the model, never the tables or capacity.
    [[nodiscard]] std::size_t retainedBytes() const noexcept;
};

// Moeller-Trumbore in the space of its arguments. `direction` is NOT normalised, so `outT` is in the
// direction's units. `outT` is untouched on every miss. Never hits a degenerate triangle or a non-finite input.
[[nodiscard]] bool rayTriangleHit(Vec3 origin, Vec3 direction, Vec3 a, Vec3 b, Vec3 c, PickSides sides,
                                  float& outT) noexcept;

// The nearest hit over every submesh whose sourceMeshIndex == meshIndex. `overrideDoubleSided`, when set,
// replaces each submesh's own sidedness (a MeshRenderer material override). Total on hostile geometry: every
// range is bounds-checked, so a crafted one is a miss and never a read past a vector.
[[nodiscard]] bool rayMeshHit(Vec3 origin, Vec3 direction, const PickMeshGeometry& geometry, std::uint32_t meshIndex,
                              std::optional<bool> overrideDoubleSided, bool mirrored, float& outT) noexcept;

// Copies a parsed mesh's positions and indices. The mesh's bytes only have to live for the call.
[[nodiscard]] PickMeshGeometry pickGeometryFromCookedMesh(const assets::CookedMesh& mesh);

// The renderer's three built-in primitives (0 cube, 1 sphere, 2 plane; anything else the cube), built once.
[[nodiscard]] const PickMeshGeometry& primitivePickGeometry(std::uint32_t primitive);

// Sorted vectors, never a hash container. A nil guid is refused by both setters.
class PickGeometryLookup {
public:
    void setMesh(Guid model, PickMeshGeometry geometry);     // replaces wholesale
    void setMaterialSides(Guid material, bool doubleSided);  // replaces
    void remove(Guid guid) noexcept;                         // both kinds, that guid only
    void clear() noexcept;
    // Valid until the next mutation of the lookup.
    [[nodiscard]] const PickMeshGeometry* findMesh(Guid model) const noexcept;
    [[nodiscard]] std::optional<bool> materialDoubleSided(Guid material) const noexcept;
    [[nodiscard]] std::size_t meshCount() const noexcept;
    [[nodiscard]] std::size_t retainedBytes() const noexcept;  // the sum over meshes

private:
    std::vector<std::pair<Guid, PickMeshGeometry>> meshes;
    std::vector<std::pair<Guid, bool>> materials;
};

}  // namespace engine::editor
