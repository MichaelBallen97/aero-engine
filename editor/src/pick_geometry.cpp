// editor/src/pick_geometry.cpp -- task F.1.1: the triangle test, the per-mesh narrow phase, the copy out of a
// parsed cooked mesh, the three primitive sets and the lookup. Pure: no ImGui, no entt, no disk, no logging.
#include <aero/assets/cooked_mesh.hpp>
#include <aero/editor/pick_geometry.hpp>
#include <aero/render/primitive_geometry.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace engine::editor {

static_assert(PICK_NO_MATERIAL == assets::COOKED_INVALID_MATERIAL);

namespace {

// Copied, not shared (picking.cpp's F14 posture): there is no isFinite in the public math surface.
[[nodiscard]] bool allFinite(Vec3 v) noexcept { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

// A range [first, first + count) fits a container of `size`: subtraction, never an addition that can wrap.
[[nodiscard]] bool rangeFits(std::uint64_t first, std::uint64_t count, std::uint64_t size) noexcept {
    return count <= size && first <= size - count;
}

// The offset of the Position record inside a section's vertex, iff it is present, Float3 and inside the stride.
[[nodiscard]] std::optional<std::uint32_t> positionOffsetOf(const assets::CookedMesh& mesh,
                                                            const assets::CookedSection& section) noexcept {
    if (!rangeFits(section.firstAttribute, section.attributeCount, mesh.attributes.size())) {
        return std::nullopt;
    }
    for (std::uint32_t a = 0; a < section.attributeCount; ++a) {
        const assets::CookedVertexAttribute& attribute = mesh.attributes[std::size_t{section.firstAttribute} + a];
        if (attribute.semantic != assets::CookedVertexSemantic::Position) {
            continue;
        }
        if (attribute.format != assets::CookedVertexFormat::Float3 ||
            std::uint64_t{attribute.offset} + 12U > section.vertexStride) {
            return std::nullopt;
        }
        return attribute.offset;
    }
    return std::nullopt;
}

[[nodiscard]] PickMeshGeometry buildPrimitive(std::uint32_t primitive) {
    const render::PrimitiveId id = primitive == 1   ? render::PrimitiveId::Sphere
                                   : primitive == 2 ? render::PrimitiveId::Plane
                                                    : render::PrimitiveId::Cube;
    const render::PrimitiveGeometry source = render::makePrimitiveGeometry(id);
    PickMeshGeometry out;
    out.positions.reserve(source.vertices.size());
    for (const render::MeshVertex& vertex : source.vertices) {
        out.positions.push_back(vertex.position);
    }
    out.indices.reserve(source.indices.size());
    for (const std::uint16_t index : source.indices) {
        out.indices.push_back(std::uint32_t{index});
    }
    out.sections.push_back(
        PickSection{.firstVertex = 0, .vertexCount = static_cast<std::uint32_t>(out.positions.size())});
    out.submeshes.push_back(PickSubmesh{.sourceMeshIndex = 0,
                                        .section = 0,
                                        .firstIndex = 0,
                                        .indexCount = static_cast<std::uint32_t>(out.indices.size()),
                                        .materialIndex = PICK_NO_MATERIAL});
    return out;
}

}  // namespace

bool PickMeshGeometry::hasMesh(std::uint32_t meshIndex) const noexcept {
    return std::any_of(submeshes.begin(), submeshes.end(),
                       [meshIndex](const PickSubmesh& s) { return s.sourceMeshIndex == meshIndex; });
}

std::size_t PickMeshGeometry::retainedBytes() const noexcept {
    return (positions.size() * sizeof(Vec3)) + (indices.size() * sizeof(std::uint32_t));
}

bool rayTriangleHit(Vec3 origin, Vec3 direction, Vec3 a, Vec3 b, Vec3 c, PickSides sides, float& outT) noexcept {
    // Degenerate first. An infinite vertex passes the area test (inf > 0), so finiteness is its own statement.
    if (!allFinite(origin) || !allFinite(direction) || !allFinite(a) || !allFinite(b) || !allFinite(c)) {
        return false;
    }
    const Vec3 e1 = b - a;
    const Vec3 e2 = c - a;
    if (!(lengthSquared(cross(e1, e2)) > 0.0F)) {  // exact zero area; also refuses a NaN area
        return false;
    }
    const Vec3 p = cross(direction, e2);
    const float det = dot(e1, p);  // == -dot(direction, cross(e1, e2)): > 0 iff the CCW side faces the ray
    if (!(det != 0.0F)) {          // parallel to the plane, or NaN
        return false;
    }
    if ((sides == PickSides::Front && !(det > 0.0F)) || (sides == PickSides::Back && !(det < 0.0F))) {
        return false;
    }
    const float inv = 1.0F / det;
    const Vec3 s = origin - a;
    const float u = dot(s, p) * inv;
    if (!(u >= -PICK_BARYCENTRIC_EPSILON && u <= 1.0F + PICK_BARYCENTRIC_EPSILON)) {
        return false;
    }
    const Vec3 q = cross(s, e1);
    const float v = dot(direction, q) * inv;
    if (!(v >= -PICK_BARYCENTRIC_EPSILON && u + v <= 1.0F + PICK_BARYCENTRIC_EPSILON)) {
        return false;
    }
    const float t = dot(e2, q) * inv;
    if (!std::isfinite(t) || !(t > 0.0F)) {
        return false;
    }
    outT = t;
    return true;
}

bool rayMeshHit(Vec3 origin, Vec3 direction, const PickMeshGeometry& geometry, std::uint32_t meshIndex,
                std::optional<bool> overrideDoubleSided, bool mirrored, float& outT) noexcept {
    bool found = false;
    float best = 0.0F;
    for (const PickSubmesh& submesh : geometry.submeshes) {
        if (submesh.sourceMeshIndex != meshIndex || submesh.section >= geometry.sections.size()) {
            continue;
        }
        const PickSection& section = geometry.sections[submesh.section];
        if (!rangeFits(section.firstVertex, section.vertexCount, geometry.positions.size()) ||
            !rangeFits(submesh.firstIndex, submesh.indexCount, geometry.indices.size())) {
            continue;
        }
        const bool own = submesh.materialIndex < geometry.materialDoubleSided.size() &&
                         geometry.materialDoubleSided[submesh.materialIndex] != 0;
        const PickSides sides = pickSidesFor(overrideDoubleSided.value_or(own), mirrored);
        const std::size_t triangles = std::size_t{submesh.indexCount} / 3U;
        for (std::size_t k = 0; k < triangles; ++k) {
            const std::size_t at = std::size_t{submesh.firstIndex} + (k * 3U);
            const std::uint32_t i0 = geometry.indices[at];
            const std::uint32_t i1 = geometry.indices[at + 1];
            const std::uint32_t i2 = geometry.indices[at + 2];
            if (i0 >= section.vertexCount || i1 >= section.vertexCount || i2 >= section.vertexCount) {
                continue;
            }
            const std::size_t base = section.firstVertex;
            float t = 0.0F;
            if (rayTriangleHit(origin, direction, geometry.positions[base + i0], geometry.positions[base + i1],
                               geometry.positions[base + i2], sides, t) &&
                (!found || t < best)) {
                found = true;
                best = t;
            }
        }
    }
    if (found) {
        outT = best;
    }
    return found;
}

PickMeshGeometry pickGeometryFromCookedMesh(const assets::CookedMesh& mesh) {
    PickMeshGeometry out;
    out.sections.reserve(mesh.sections.size());
    for (std::uint32_t s = 0; s < mesh.sections.size(); ++s) {
        const assets::CookedSection& section = mesh.sections[s];
        const auto firstVertex = static_cast<std::uint32_t>(out.positions.size());
        // Anything that is not a readable Float3 Position records an EMPTY range, so every index into the
        // section is out of range and nothing in it is ever hit. Unreachable for a parsed mesh.
        const std::optional<std::uint32_t> offset = positionOffsetOf(mesh, section);
        const std::span<const std::byte> bytes = assets::sectionVertexBytes(mesh, s);
        const std::uint32_t positionOffset = offset.value_or(0U);
        if (!offset.has_value() || bytes.size() < std::uint64_t{section.vertexCount} * section.vertexStride) {
            out.sections.push_back(PickSection{.firstVertex = firstVertex, .vertexCount = 0});
            continue;
        }
        for (std::uint32_t v = 0; v < section.vertexCount; ++v) {
            const std::size_t at = (std::size_t{v} * section.vertexStride) + positionOffset;
            out.positions.push_back(
                Vec3{assets::getF32(bytes, at), assets::getF32(bytes, at + 4), assets::getF32(bytes, at + 8)});
        }
        out.sections.push_back(PickSection{.firstVertex = firstVertex, .vertexCount = section.vertexCount});
    }

    const std::span<const std::byte> indexRegion = assets::indexBytes(mesh);  // EMPTY when it does not fit
    const std::size_t width = assets::cookedIndexTypeBytes(mesh.indexType);
    const std::size_t count = width == 0 ? 0 : indexRegion.size() / width;
    out.indices.reserve(count);
    for (std::size_t k = 0; k < count; ++k) {
        out.indices.push_back(mesh.indexType == assets::CookedIndexType::Uint16
                                  ? std::uint32_t{assets::getU16(indexRegion, k * 2)}
                                  : assets::getU32(indexRegion, k * 4));
    }

    out.submeshes.reserve(mesh.submeshes.size());
    for (const assets::CookedSubmesh& submesh : mesh.submeshes) {
        out.submeshes.push_back(PickSubmesh{.sourceMeshIndex = submesh.sourceMeshIndex,
                                            .section = submesh.sectionIndex,
                                            .firstIndex = submesh.firstIndex,
                                            .indexCount = submesh.indexCount,
                                            .materialIndex = submesh.materialIndex});
    }
    return out;
}

const PickMeshGeometry& primitivePickGeometry(std::uint32_t primitive) {
    static const std::array<PickMeshGeometry, 3> sets = {buildPrimitive(0), buildPrimitive(1), buildPrimitive(2)};
    return sets[primitive == 1 || primitive == 2 ? primitive : 0U];
}

void PickGeometryLookup::setMesh(Guid model, PickMeshGeometry geometry) {
    if (!model.valid()) {
        return;
    }
    const auto at =
        std::lower_bound(meshes.begin(), meshes.end(), model,
                         [](const std::pair<Guid, PickMeshGeometry>& entry, Guid key) { return entry.first < key; });
    if (at != meshes.end() && at->first == model) {
        at->second = std::move(geometry);
        return;
    }
    meshes.insert(at, std::pair<Guid, PickMeshGeometry>(model, std::move(geometry)));
}

void PickGeometryLookup::setMaterialSides(Guid material, bool doubleSided) {
    if (!material.valid()) {
        return;
    }
    const auto at = std::lower_bound(materials.begin(), materials.end(), material,
                                     [](const std::pair<Guid, bool>& entry, Guid key) { return entry.first < key; });
    if (at != materials.end() && at->first == material) {
        at->second = doubleSided;
        return;
    }
    materials.insert(at, std::pair<Guid, bool>(material, doubleSided));
}

void PickGeometryLookup::remove(Guid guid) noexcept {
    const auto meshAt =
        std::lower_bound(meshes.begin(), meshes.end(), guid,
                         [](const std::pair<Guid, PickMeshGeometry>& entry, Guid key) { return entry.first < key; });
    if (meshAt != meshes.end() && meshAt->first == guid) {
        meshes.erase(meshAt);
    }
    const auto materialAt =
        std::lower_bound(materials.begin(), materials.end(), guid,
                         [](const std::pair<Guid, bool>& entry, Guid key) { return entry.first < key; });
    if (materialAt != materials.end() && materialAt->first == guid) {
        materials.erase(materialAt);
    }
}

void PickGeometryLookup::clear() noexcept {
    meshes.clear();
    materials.clear();
}

const PickMeshGeometry* PickGeometryLookup::findMesh(Guid model) const noexcept {
    if (!model.valid()) {
        return nullptr;
    }
    const auto at =
        std::lower_bound(meshes.begin(), meshes.end(), model,
                         [](const std::pair<Guid, PickMeshGeometry>& entry, Guid key) { return entry.first < key; });
    return (at != meshes.end() && at->first == model) ? &at->second : nullptr;
}

std::optional<bool> PickGeometryLookup::materialDoubleSided(Guid material) const noexcept {
    if (!material.valid()) {
        return std::nullopt;
    }
    const auto at = std::lower_bound(materials.begin(), materials.end(), material,
                                     [](const std::pair<Guid, bool>& entry, Guid key) { return entry.first < key; });
    if (at != materials.end() && at->first == material) {
        return at->second;
    }
    return std::nullopt;
}

std::size_t PickGeometryLookup::meshCount() const noexcept { return meshes.size(); }

std::size_t PickGeometryLookup::retainedBytes() const noexcept {
    std::size_t total = 0;
    for (const auto& entry : meshes) {
        total += entry.second.retainedBytes();
    }
    return total;
}

}  // namespace engine::editor
