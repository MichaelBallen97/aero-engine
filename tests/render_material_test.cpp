// tests/render_material_test.cpp — task 3.4.1: the render-side material system (PB*).
//
// Tier 0 (no GPU, every lane): the primitive generators' tangent/UV invariants, the cooked ->
// rhi format mapping's totality, the upload-size formula cross-checked against docs/09 section 10's
// own level arithmetic, the default material's params, the per-slot built-in defaults (which KIND,
// which texel, which colour space), and both CPU-side packers — the material block's cutoff rule and
// the light block, eyePosition included.
// Tier 1 (a real Device, NO window — RenderTarget supplies the formats, gated by AERO_SKIP_OR_FAIL):
// the cooked-texture bridge per block family, the committed golden uploaded verbatim, the two
// D3-refusal goldens, and the registry's lifecycle / stale-handle / sampler-dedup behaviour.
//
// material_pack.hpp is PRIVATE to engine/render (src/, never installed), so it is reached by a
// relative include — the tests/editor/blender_service_test.cpp precedent. The SYMBOLS
// come from aero_render, which aero_tests already links; no link-line and no include-directory change.
//
// <ostream> is included preventively: MSVC alone needs the complete type to stringify a string_view
// inside a doctest CHECK (the four-time trap in .claude/rules/ci-portability.md). Enum comparisons
// use double parentheses, because engine::rhi::toString is found by ADL from doctest's stringifier.
//
// Every case-local table pins a LITERAL row count, never TABLE.size() against itself: a guard derived
// from the table it guards cannot see a row deleted (3.3.2's anti-vacuity lesson). The tables are
// `constexpr std::array` with CTAD and no explicit size, so a deleted row SHRINKS the array and the
// literal count reddens.

#include <aero/assets/cooked_texture.hpp>
#include <aero/assets/texture_cook.hpp>
#include <aero/platform/platform.hpp>
#include <aero/render/primitive_geometry.hpp>
#include <aero/render/render.hpp>
#include <aero/rhi/rhi.hpp>

#include "../engine/render/src/material_pack.hpp"
#include "cooked_texture_golden.hpp"  // the frozen byte goldens, shared with the cooked-texture suite
#include "rhi_test_support.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <vector>

using engine::Vec2;
using engine::Vec3;
using engine::Vec4;
using engine::assets::CookedTextureFormat;
using engine::render::MeshVertex;
using engine::rhi::TextureFormat;

namespace {

// task E.2.2 -- the float's bit pattern, for the arms that say ZERO BITS rather than `== 0.0F`:
// `==` alone cannot tell +0.0 from -0.0, and "the tail is zeroed" is a claim about bits.
[[nodiscard]] std::uint32_t bitsOfFloat(float value) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

// The generator invariants a broken tangent frame must trip (task 3.4.1, R6). Tolerances are loose
// enough for float trig at 17 sphere rings and tight enough that a WRONG axis (the S21 seed: sphere
// tangents forced to +X, whose dot with the normal reaches 1) cannot slip through.
constexpr float ORTHOGONALITY_TOLERANCE = 1e-4F;
constexpr float UNIT_TOLERANCE = 1e-4F;

void checkVertexInvariants(const MeshVertex& vertex, std::string_view primitive) {
    INFO("primitive: ", primitive);
    const Vec3 tangent{vertex.tangent.x, vertex.tangent.y, vertex.tangent.z};
    CHECK(std::abs(engine::dot(engine::normalize(vertex.normal), tangent)) <= ORTHOGONALITY_TOLERANCE);
    CHECK(std::abs(engine::length(tangent) - 1.0F) <= UNIT_TOLERANCE);
    CHECK(vertex.tangent.w == 1.0F);
    CHECK(vertex.uv.x >= 0.0F);
    CHECK(vertex.uv.x <= 1.0F);
    CHECK(vertex.uv.y >= 0.0F);
    CHECK(vertex.uv.y <= 1.0F);
}

}  // namespace

TEST_CASE("render material: the 48-byte vertex layout is what the pipeline describes (PB3)") {
    // The offsets ForwardRenderer::create hands to rhi::VertexAttribute, restated as literals: a
    // silent member reorder in mesh.hpp would move them and the pipeline would read garbage.
    CHECK(sizeof(MeshVertex) == 48);
    CHECK(offsetof(MeshVertex, position) == 0);
    CHECK(offsetof(MeshVertex, normal) == 12);
    CHECK(offsetof(MeshVertex, tangent) == 24);
    CHECK(offsetof(MeshVertex, uv) == 40);
}

TEST_CASE("render material: cube/sphere/plane generate a legal tangent frame and bounded UVs (PB3)") {
    const engine::render::PrimitiveGeometry cube = engine::render::makeCube();
    const engine::render::PrimitiveGeometry sphere = engine::render::makeSphere();
    const engine::render::PrimitiveGeometry plane = engine::render::makePlane();

    // Literal counts, never .size() against itself: an emptied generator must redden here.
    CHECK(cube.vertices.size() == 24);
    CHECK(sphere.vertices.size() == 289);
    CHECK(plane.vertices.size() == 4);

    for (const MeshVertex& vertex : cube.vertices) {
        checkVertexInvariants(vertex, "cube");
    }
    for (const MeshVertex& vertex : sphere.vertices) {
        checkVertexInvariants(vertex, "sphere");
    }
    for (const MeshVertex& vertex : plane.vertices) {
        checkVertexInvariants(vertex, "plane");
    }
}

TEST_CASE("render material: the cube's per-face UV corners follow the generator's own convention (PB3)") {
    const engine::render::PrimitiveGeometry cube = engine::render::makeCube();
    REQUIRE(cube.vertices.size() == 24);

    // appendQuad emits (-u-v, +u-v, +u+v, -u+v) and assigns (0,1), (1,1), (1,0), (0,0): texture u runs
    // along +u and texture v runs DOWN along -v, so the image's (0,0) is the -u+v corner. This is
    // orientation WITHIN the generator's convention, which is tier-0 checkable; whether the checker
    // then reads upright ON SCREEN is the validation page's row (the S22 seed's only witness).
    constexpr std::array<Vec2, 4> EXPECTED_CORNER_UVS{Vec2{0.0F, 1.0F}, Vec2{1.0F, 1.0F}, Vec2{1.0F, 0.0F},
                                                      Vec2{0.0F, 0.0F}};
    CHECK(EXPECTED_CORNER_UVS.size() == 4);

    for (std::size_t face = 0; face < 6; ++face) {
        INFO("face: ", face);
        for (std::size_t corner = 0; corner < EXPECTED_CORNER_UVS.size(); ++corner) {
            CHECK(cube.vertices[(face * 4) + corner].uv == EXPECTED_CORNER_UVS[corner]);
        }
    }

    // The +X face is faces[0] (normal +X, u = -Z, v = +Y): its tangent must be the face's own u axis,
    // and its (0,0) texel must sit on the -u+v corner, i.e. at (+0.5, +0.5, +0.5).
    CHECK(cube.vertices[3].uv == Vec2{0.0F, 0.0F});
    CHECK(cube.vertices[3].position == Vec3{0.5F, 0.5F, 0.5F});
    CHECK(cube.vertices[3].tangent == Vec4{0.0F, 0.0F, -1.0F, 1.0F});
}

TEST_CASE("render material: the plane's tangent is +X and its normal invariant survives the axis reorder (PB3)") {
    const engine::render::PrimitiveGeometry plane = engine::render::makePlane();
    REQUIRE(plane.vertices.size() == 4);
    for (const MeshVertex& vertex : plane.vertices) {
        CHECK(vertex.normal == Vec3{0.0F, 1.0F, 0.0F});
        CHECK(vertex.tangent == Vec4{1.0F, 0.0F, 0.0F, 1.0F});
    }
    // u x v == normal still holds for (u=+X, v=-Z): the quad spans x in [-0.5, 0.5], z in [-0.5, 0.5]
    // and its (0,0) texel is the -u+v corner, (-0.5, 0, -0.5).
    CHECK(plane.vertices[3].uv == Vec2{0.0F, 0.0F});
    CHECK(plane.vertices[3].position == Vec3{-0.5F, 0.0F, -0.5F});
}

TEST_CASE("render material: the sphere's UVs span the full [0,1] range in both axes (PB3)") {
    const engine::render::PrimitiveGeometry sphere = engine::render::makeSphere();
    REQUIRE(sphere.vertices.size() == 289);
    // North pole row: v == 0 and u sweeps 0 -> 1 across the 17 columns (the last is the duplicated
    // seam). A generator that forgot the seam column, or one that indexed rings and sectors the wrong
    // way round, cannot satisfy both ends.
    CHECK(sphere.vertices[0].uv == Vec2{0.0F, 0.0F});
    CHECK(sphere.vertices[16].uv == Vec2{1.0F, 0.0F});
    CHECK(sphere.vertices[288].uv == Vec2{1.0F, 1.0F});
    CHECK(sphere.vertices[272].uv == Vec2{0.0F, 1.0F});
}

TEST_CASE("render material: makePrimitiveGeometry dispatches each id to its own generator (PB16)") {
    // Compared with == on every float, because the dispatch must return the generator's bytes
    // untouched. The cube and the sphere share a box, so only a vertex-by-vertex comparison can see
    // two arms swapped.
    const auto expectSame = [](const engine::render::PrimitiveGeometry& got,
                               const engine::render::PrimitiveGeometry& want, std::string_view name) {
        INFO("primitive: ", name);
        REQUIRE(got.vertices.size() == want.vertices.size());
        REQUIRE(got.indices.size() == want.indices.size());
        for (std::size_t i = 0; i < got.vertices.size(); ++i) {
            CHECK(got.vertices[i].position == want.vertices[i].position);
            CHECK(got.vertices[i].normal == want.vertices[i].normal);
            CHECK(got.vertices[i].tangent == want.vertices[i].tangent);
            CHECK(got.vertices[i].uv == want.vertices[i].uv);
        }
        for (std::size_t i = 0; i < got.indices.size(); ++i) {
            CHECK(got.indices[i] == want.indices[i]);
        }
    };
    const engine::render::PrimitiveGeometry cube =
        engine::render::makePrimitiveGeometry(engine::render::PrimitiveId::Cube);
    REQUIRE(cube.vertices.size() == 24);  // anti-vacuity: the dispatch really produced geometry
    expectSame(cube, engine::render::makeCube(), "cube");
    expectSame(engine::render::makePrimitiveGeometry(engine::render::PrimitiveId::Sphere), engine::render::makeSphere(),
               "sphere");
    expectSame(engine::render::makePrimitiveGeometry(engine::render::PrimitiveId::Plane), engine::render::makePlane(),
               "plane");

    // Count is not a primitive: an empty geometry, and the renderer's catalog loop never asks for it.
    const engine::render::PrimitiveGeometry none =
        engine::render::makePrimitiveGeometry(engine::render::PrimitiveId::Count);
    CHECK(none.vertices.empty());
    CHECK(none.indices.empty());
}

// ================================================================================================
// Tier 0 — the cooked-texture format mapping, the upload-size arithmetic, the material defaults.
// ================================================================================================

namespace {

struct FormatMappingRow {
    CookedTextureFormat cooked;
    TextureFormat rhi;
};

struct LevelSizeRow {
    TextureFormat format;
    std::uint32_t width;
    std::uint32_t height;
    std::uint64_t expectedBytes;
};

struct DefaultTexelRow {
    std::size_t slotIndex;
    engine::render::MaterialDefaultTextureKind kind;
    std::array<std::uint8_t, 4> texel;
    TextureFormat format;
};

struct Extent {
    std::uint32_t width;
    std::uint32_t height;
};

struct CutoffRow {
    engine::render::MaterialAlpha alpha;
    float fileCutoff;
    float pushedCutoff;
};

}  // namespace

TEST_CASE("render material: the cooked -> rhi format mapping is total and injective (PB1)") {
    // The mapping RE-STATED as a literal table, deliberately: reading it back out of the same switch
    // under test would agree with any source-side swap. Eight rows for the eight cooked formats.
    constexpr std::array MAPPING_ROWS{
        FormatMappingRow{CookedTextureFormat::Rgba8Unorm, TextureFormat::RGBA8Unorm},
        FormatMappingRow{CookedTextureFormat::Rgba8Srgb, TextureFormat::RGBA8UnormSrgb},
        FormatMappingRow{CookedTextureFormat::Bc1RgbUnorm, TextureFormat::BC1RGBAUnorm},
        FormatMappingRow{CookedTextureFormat::Bc1RgbSrgb, TextureFormat::BC1RGBAUnormSrgb},
        FormatMappingRow{CookedTextureFormat::Bc3Unorm, TextureFormat::BC3RGBAUnorm},
        FormatMappingRow{CookedTextureFormat::Bc3Srgb, TextureFormat::BC3RGBAUnormSrgb},
        FormatMappingRow{CookedTextureFormat::Bc4Unorm, TextureFormat::BC4RUnorm},
        FormatMappingRow{CookedTextureFormat::Bc5Unorm, TextureFormat::BC5RGUnorm},
    };
    CHECK(MAPPING_ROWS.size() == 8);

    for (const FormatMappingRow& row : MAPPING_ROWS) {
        // Double parentheses: engine::rhi::toString(TextureFormat) is found by ADL from doctest's
        // stringifier and would be a hard compile error on every lane without them.
        CHECK((engine::render::cookedTextureToRhiFormat(row.cooked) == row.rhi));
        // Colour space must survive the crossing in BOTH directions — an sRGB cooked format maps to
        // an sRGB rhi format and never the reverse, which is the half a swapped pair of arms breaks.
        CHECK(engine::assets::isSrgbCookedFormat(row.cooked) == engine::rhi::isSrgbFormat(row.rhi));
        // ...and so must the block geometry, which is what makes levelBytes' length and
        // textureLevelByteSize's expectation agree by construction rather than by luck.
        CHECK(engine::assets::cookedTextureBlockBytes(row.cooked) == engine::rhi::texelBlockSize(row.rhi));
        CHECK(engine::assets::cookedTextureBlockWidth(row.cooked) == engine::rhi::texelBlockWidth(row.rhi));
        CHECK(engine::assets::cookedTextureBlockHeight(row.cooked) == engine::rhi::texelBlockHeight(row.rhi));
    }

    // Injective: eight cooked formats, eight DISTINCT rhi formats. A swap that maps two cooked values
    // onto one rhi value passes every per-row check above (both would still be BCn, both still sRGB)
    // and fails only here.
    for (std::size_t i = 0; i < MAPPING_ROWS.size(); ++i) {
        for (std::size_t j = i + 1; j < MAPPING_ROWS.size(); ++j) {
            CHECK((MAPPING_ROWS[i].rhi != MAPPING_ROWS[j].rhi));
        }
    }
}

TEST_CASE("render material: textureLevelByteSize matches docs/09 section 10's level arithmetic (PB2)") {
    // Hand-computed against blockBytes * ceil(w/blockW) * ceil(h/blockH). The mip-tail rows (2x2, 1x1)
    // are the whole point: a 2x2 BC1 level is ONE 8-byte block, not four texels' worth of anything.
    // The 5x3 BC5 row reads 32 because ceil(5/4) * ceil(3/4) == 2 blocks of 16 — which the committed
    // 5x3 BC5 golden's own level-0 length confirms independently.
    constexpr std::array LEVEL_SIZE_ROWS{
        LevelSizeRow{TextureFormat::BC1RGBAUnorm, 4, 4, 8},      LevelSizeRow{TextureFormat::BC1RGBAUnorm, 5, 3, 16},
        LevelSizeRow{TextureFormat::BC1RGBAUnorm, 2, 2, 8},      LevelSizeRow{TextureFormat::BC1RGBAUnorm, 1, 1, 8},
        LevelSizeRow{TextureFormat::BC1RGBAUnormSrgb, 8, 8, 32}, LevelSizeRow{TextureFormat::BC3RGBAUnorm, 8, 8, 64},
        LevelSizeRow{TextureFormat::BC3RGBAUnormSrgb, 2, 2, 16}, LevelSizeRow{TextureFormat::BC4RUnorm, 7, 5, 32},
        LevelSizeRow{TextureFormat::BC5RGUnorm, 5, 3, 32},       LevelSizeRow{TextureFormat::RGBA8Unorm, 5, 3, 60},
        LevelSizeRow{TextureFormat::D32Float, 4, 4, 0},          LevelSizeRow{TextureFormat::Invalid, 4, 4, 0},
    };
    CHECK(LEVEL_SIZE_ROWS.size() == 12);

    for (const LevelSizeRow& row : LEVEL_SIZE_ROWS) {
        INFO("format: ", engine::rhi::toString(row.format), " ", row.width, "x", row.height);
        CHECK(engine::rhi::textureLevelByteSize(row.format, row.width, row.height) == row.expectedBytes);
    }

    // The independent half: for every cooked format, the rhi formula must agree with the cooked
    // container's OWN block arithmetic over a range of extents including both mip tails and two
    // partial-block shapes. Two implementations of one rule, cross-checked (INV-M4).
    constexpr std::array COOKED_FORMATS{CookedTextureFormat::Rgba8Unorm,  CookedTextureFormat::Rgba8Srgb,
                                        CookedTextureFormat::Bc1RgbUnorm, CookedTextureFormat::Bc1RgbSrgb,
                                        CookedTextureFormat::Bc3Unorm,    CookedTextureFormat::Bc3Srgb,
                                        CookedTextureFormat::Bc4Unorm,    CookedTextureFormat::Bc5Unorm};
    constexpr std::array EXTENTS{Extent{1, 1}, Extent{2, 2}, Extent{3, 7},  Extent{4, 4},
                                 Extent{5, 3}, Extent{8, 8}, Extent{16, 9}, Extent{32, 32}};
    CHECK(COOKED_FORMATS.size() == 8);
    CHECK(EXTENTS.size() == 8);

    for (const CookedTextureFormat cooked : COOKED_FORMATS) {
        const TextureFormat rhiFormat = engine::render::cookedTextureToRhiFormat(cooked);
        const std::uint64_t blockW = engine::assets::cookedTextureBlockWidth(cooked);
        const std::uint64_t blockH = engine::assets::cookedTextureBlockHeight(cooked);
        for (const Extent& extent : EXTENTS) {
            const std::uint64_t blocksX = (extent.width + blockW - 1) / blockW;
            const std::uint64_t blocksY = (extent.height + blockH - 1) / blockH;
            const std::uint64_t cookedBytes = blocksX * blocksY * engine::assets::cookedTextureBlockBytes(cooked);
            CHECK(engine::rhi::textureLevelByteSize(rhiFormat, extent.width, extent.height) == cookedBytes);
        }
    }
}

TEST_CASE("render material: the default material's params, and packMaterial's cutoff rule (PB4)") {
    // Two different defaults for two different questions, both pinned as literals here. The FILE
    // FORMAT keeps glTF's metallic 1 (docs/09 section 11); the RENDER-SIDE fallback is metallic 0,
    // because a metal with no environment renders near-black under analytic lights and v1 has no IBL.
    CHECK(engine::render::MaterialParams{}.metallicFactor == 1.0F);   // the struct default: glTF's
    CHECK(engine::render::MaterialParams{}.roughnessFactor == 1.0F);  //
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.metallicFactor == 0.0F);
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.roughnessFactor == 1.0F);
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.baseColorFactor == Vec4::one());
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.emissiveFactor == Vec3{});
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.normalScale == 1.0F);
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.occlusionStrength == 1.0F);
    CHECK((engine::render::DEFAULT_MATERIAL_PARAMS.alpha == engine::render::MaterialAlpha::Opaque));
    CHECK(engine::render::DEFAULT_MATERIAL_PARAMS.doubleSided == false);

    // The cutoff-packing arm (AC-39). The shader carries ONE `if (alpha < uAlphaCutoff) discard;`
    // and no variant, so "Opaque never discards" is a property of what the CPU pushes, not of the
    // HLSL — and it is the CPU side that must be falsifiable. Mask pushes the material's own cutoff;
    // Opaque and Blend push 0.0, which no texel's alpha can fall below.
    constexpr std::array CUTOFF_ROWS{
        CutoffRow{engine::render::MaterialAlpha::Opaque, 0.75F, 0.0F},
        CutoffRow{engine::render::MaterialAlpha::Mask, 0.75F, 0.75F},
        CutoffRow{engine::render::MaterialAlpha::Blend, 0.75F, 0.0F},
        CutoffRow{engine::render::MaterialAlpha::Mask, 0.0F, 0.0F},
    };
    CHECK(CUTOFF_ROWS.size() == 4);

    for (const CutoffRow& row : CUTOFF_ROWS) {
        INFO("alpha mode index: ", static_cast<int>(row.alpha), " file cutoff: ", row.fileCutoff);
        const engine::render::MaterialParams params{.alpha = row.alpha, .alphaCutoff = row.fileCutoff};
        CHECK(engine::render::detail::packMaterial(params).alphaCutoff == row.pushedCutoff);
    }

    // Everything else rides through untouched — a packer that dropped or transposed a field would
    // push a plausible-looking block, so each member is checked against a DISTINCT value.
    const engine::render::MaterialParams full{.baseColorFactor = Vec4{0.1F, 0.2F, 0.3F, 0.4F},
                                              .emissiveFactor = Vec3{0.5F, 0.6F, 0.7F},
                                              .metallicFactor = 0.125F,
                                              .roughnessFactor = 0.25F,
                                              .normalScale = 0.375F,
                                              .occlusionStrength = 0.5F};
    const engine::render::detail::GpuMaterialParams packed = engine::render::detail::packMaterial(full);
    CHECK(packed.baseColorFactor == Vec4{0.1F, 0.2F, 0.3F, 0.4F});
    CHECK(packed.emissiveFactor == Vec3{0.5F, 0.6F, 0.7F});
    CHECK(packed.metallicFactor == 0.125F);
    CHECK(packed.roughnessFactor == 0.25F);
    CHECK(packed.normalScale == 0.375F);
    CHECK(packed.occlusionStrength == 0.5F);
    // The block the shader's b1 cbuffer declares: 48 bytes, three 16-byte registers, no straddle.
    CHECK(sizeof(engine::render::detail::GpuMaterialParams) == 48);
}

TEST_CASE("render material: the five slots index in D7's binding order (PB4)") {
    engine::render::MaterialTextureSlots slots;
    slots.baseColor.texture = engine::rhi::TextureHandle{10, 1};
    slots.metallicRoughness.texture = engine::rhi::TextureHandle{11, 1};
    slots.normal.texture = engine::rhi::TextureHandle{12, 1};
    slots.occlusion.texture = engine::rhi::TextureHandle{13, 1};
    slots.emissive.texture = engine::rhi::TextureHandle{14, 1};

    CHECK(engine::render::MATERIAL_TEXTURE_SLOT_COUNT == 5);
    for (std::size_t i = 0; i < engine::render::MATERIAL_TEXTURE_SLOT_COUNT; ++i) {
        INFO("slot: ", i);
        CHECK(engine::render::materialSlotAt(slots, i).texture.index == 10 + static_cast<std::uint32_t>(i));
    }
}

TEST_CASE("render material: which built-in default each slot falls back to, and what it holds (PB10)") {
    // ForwardRenderer::create uploads exactly what defaultTextureTexelForKind returns, and
    // bindMaterialTextures picks slot k's fallback with defaultTextureKindForSlot — so BOTH halves of
    // "slot k gets the white sRGB texel" are pinned here, and no hand-written per-slot table survives
    // in the renderer to disagree with this one. That second half matters: binding the flat normal as
    // a base colour draws a fully lit surface with 80 80 FF as its albedo, which is loud on screen and
    // invisible to every automated case unless the mapping itself is asserted. The expectations are
    // literals — reading them back out of the functions under test would prove nothing.
    using engine::render::MaterialDefaultTextureKind;
    constexpr std::array DEFAULT_TEXEL_ROWS{
        // slot, kind, texel, format
        DefaultTexelRow{0,
                        MaterialDefaultTextureKind::WhiteSrgb,
                        {0xFF, 0xFF, 0xFF, 0xFF},
                        TextureFormat::RGBA8UnormSrgb},  // baseColor
        DefaultTexelRow{1,
                        MaterialDefaultTextureKind::WhiteLinear,
                        {0xFF, 0xFF, 0xFF, 0xFF},
                        TextureFormat::RGBA8Unorm},  // metallicRoughness
        DefaultTexelRow{2,
                        MaterialDefaultTextureKind::FlatNormal,
                        {0x80, 0x80, 0xFF, 0xFF},
                        TextureFormat::RGBA8Unorm},  // normal (flat +Z)
        DefaultTexelRow{3,
                        MaterialDefaultTextureKind::WhiteLinear,
                        {0xFF, 0xFF, 0xFF, 0xFF},
                        TextureFormat::RGBA8Unorm},  // occlusion
        DefaultTexelRow{4,
                        MaterialDefaultTextureKind::WhiteSrgb,
                        {0xFF, 0xFF, 0xFF, 0xFF},
                        TextureFormat::RGBA8UnormSrgb},  // emissive
    };
    CHECK(DEFAULT_TEXEL_ROWS.size() == 5);
    CHECK(engine::render::MATERIAL_DEFAULT_TEXTURE_KIND_COUNT == 3);

    for (const DefaultTexelRow& row : DEFAULT_TEXEL_ROWS) {
        INFO("slot: ", row.slotIndex);
        // The mapping the renderer's fallback array is indexed by — a swapped pair here is what
        // renders normals decoded from white and albedo read off the flat-normal texel.
        CHECK((engine::render::defaultTextureKindForSlot(row.slotIndex) == row.kind));
        // The bytes that kind stands for...
        const engine::render::MaterialDefaultTexture byKind = engine::render::defaultTextureTexelForKind(row.kind);
        CHECK(byKind.texel == row.texel);
        CHECK((byKind.format == row.format));
        // ...and the composition a caller outside the renderer sees, which must be the same answer.
        const engine::render::MaterialDefaultTexture entry = engine::render::defaultTextureTexel(row.slotIndex);
        CHECK(entry.texel == row.texel);
        CHECK((entry.format == row.format));
    }

    // Three DISTINCT kinds, so the five slots really do alias onto three physical textures and no two
    // rows above could be satisfied by one degenerate answer.
    CHECK((engine::render::defaultTextureTexelForKind(MaterialDefaultTextureKind::WhiteSrgb).format !=
           engine::render::defaultTextureTexelForKind(MaterialDefaultTextureKind::WhiteLinear).format));
    CHECK(engine::render::defaultTextureTexelForKind(MaterialDefaultTextureKind::FlatNormal).texel !=
          engine::render::defaultTextureTexelForKind(MaterialDefaultTextureKind::WhiteLinear).texel);
}

TEST_CASE("render material: packLights mirrors the whole view into the 928-byte Lights block (PB13)") {
    // The light block is the second thing a file-local packer hid, and its 3.4.1 addition is the one
    // that matters: eyePosition is the GGX view vector's ORIGIN. Zero it and the image is still lit,
    // the frame still submits, every registry and bridge case still passes — only the specular
    // highlights are wrong, which is R5's "renders plausible garbage" class in its purest form. So the
    // block is pinned field by field, against values chosen to be MUTUALLY DISTINCT: the eye is the
    // only vector with a negative component, the ambient the only one below 1, and no light shares a
    // component with another, so a transposed, aliased or dropped field cannot land on the value the
    // assertion expects.
    constexpr std::array POINT_LIGHTS{
        engine::render::PointLightData{
            .position = Vec3{11.0F, 12.0F, 13.0F}, .color = Vec3{0.1F, 0.2F, 0.3F}, .intensity = 4.5F, .range = 20.0F},
        engine::render::PointLightData{
            .position = Vec3{21.0F, 22.0F, 23.0F}, .color = Vec3{0.4F, 0.5F, 0.6F}, .intensity = 5.5F, .range = 30.0F},
        engine::render::PointLightData{.position = Vec3{31.0F, 32.0F, 33.0F},
                                       .color = Vec3{0.55F, 0.65F, 0.75F},
                                       .intensity = 6.5F,
                                       .range = 40.0F},
    };
    CHECK(POINT_LIGHTS.size() == 3);

    const Vec3 eye{7.5F, -2.25F, 3.75F};
    const Vec3 ambient{0.125F, 0.25F, 0.5F};
    engine::render::RenderView view;
    view.camera = {engine::lookAt(eye, Vec3{}, Vec3{0.0F, 1.0F, 0.0F}),
                   engine::perspective(engine::radians(60.0F), 1.0F, 0.1F, 100.0F), eye};
    view.environment = {
        .ambientMode = engine::render::AmbientMode::Flat, .ambientColor = ambient, .ambientIntensity = 1.0F};
    view.directional = {.direction = Vec3{-0.5F, -0.75F, 0.25F}, .color = Vec3{0.9F, 0.8F, 0.7F}, .intensity = 2.5F};
    view.points = POINT_LIGHTS;

    // task E.2.2: two spot lights beside the three points, with values MUTUALLY DISTINCT from every
    // scalar above -- no colour, position, intensity or range is shared with a point light, with the
    // eye or with the other spot, and `direction` is the only vector besides the eye with a negative
    // component. SpotLightData orders position/direction/color/intensity/range and the GPU record
    // orders position/range/color/intensity/direction, so a packer carrying them across in struct
    // order rather than in HLSL order reddens.
    constexpr std::array SPOT_LIGHTS{
        engine::render::SpotLightData{.position = Vec3{41.0F, 42.0F, 43.0F},
                                      .direction = Vec3{-0.6F, 0.0F, -0.8F},
                                      .color = Vec3{0.15F, 0.35F, 0.45F},
                                      .intensity = 7.5F,
                                      .range = 50.0F,
                                      .innerConeRadians = 0.2F,
                                      .outerConeRadians = 0.4F},
        engine::render::SpotLightData{.position = Vec3{51.0F, 52.0F, 53.0F},
                                      .direction = Vec3{0.0F, -0.28F, -0.96F},
                                      .color = Vec3{0.05F, 0.85F, 0.95F},
                                      .intensity = 8.5F,
                                      .range = 60.0F,
                                      .innerConeRadians = 0.3F,
                                      .outerConeRadians = 0.7F},
    };
    view.spots = SPOT_LIGHTS;

    // The size the HLSL cbuffer declares, as a literal beside the static_assert rather than instead of
    // it: 16 (ambientMid + count) + 32 (dir) + 8*32 (points) + 16 (eye + pad) + 64 (float4x4) +
    // 16 (float4) + 16 (ambient half-delta + SPOT COUNT) + 8*64 (spots).
    // task E.2.2: the block is 928 bytes and the spot array is the LAST 512 of them.
    CHECK(sizeof(engine::render::detail::GpuLightBlock) == 928);  // 416 + 8*64 (the spot array)
    CHECK(offsetof(engine::render::detail::GpuLightBlock, ambientHalfDelta) == 400U);
    CHECK(offsetof(engine::render::detail::GpuLightBlock, spotCount) == 412U);
    CHECK(offsetof(engine::render::detail::GpuLightBlock, spots) == 416U);

    const engine::render::detail::GpuLightBlock block = engine::render::detail::packLights(view);
    CHECK(block.eyePosition == eye);  // THE field; zeroing it reddens here and nowhere else
    // task E.2.1: the block carries resolveAmbient(view.environment), not a raw field. THIS view is
    // Flat, so the delta is EXACTLY zero -- which is what keeps every pre-E.2.1 pixel expectation in
    // this tree true without editing one of them. The literal comparison is the one that says so:
    // Flat at colour X, intensity 1, lands X in the block BIT for BIT.
    CHECK(block.ambientMid == ambient);
    CHECK(block.ambientMid == engine::render::resolveAmbient(view.environment).mid);
    CHECK(block.ambientHalfDelta == engine::Vec3{});
    CHECK(block.pointCount == 3);
    CHECK(block.dir.direction == Vec3{-0.5F, -0.75F, 0.25F});
    CHECK(block.dir.intensity == 2.5F);
    CHECK(block.dir.color == Vec3{0.9F, 0.8F, 0.7F});
    CHECK(block.dir.pad0 == 0.0F);

    // PointLightData orders its members position/color/intensity/range and the GPU block orders them
    // position/range/color/intensity — the two scalars are deliberately given different values, so a
    // packer that carried them across in struct order rather than in HLSL order reddens.
    for (std::size_t i = 0; i < POINT_LIGHTS.size(); ++i) {
        INFO("point light: ", i);
        CHECK(block.points[i].position == POINT_LIGHTS[i].position);
        CHECK(block.points[i].color == POINT_LIGHTS[i].color);
        CHECK(block.points[i].intensity == POINT_LIGHTS[i].intensity);
        CHECK(block.points[i].range == POINT_LIGHTS[i].range);
    }

    // Everything past pointCount is ZEROED, not left holding whatever the stack had: the shader loops
    // to uPointCount, but the bytes travel whole and a garbage tail is a garbage upload.
    CHECK(block.points[3].position == Vec3{});
    CHECK(block.points[3].color == Vec3{});
    CHECK(block.points[3].intensity == 0.0F);
    CHECK(block.points[3].range == 0.0F);
    CHECK(block.pad0 == 0.0F);

    // task E.2.2 -- the two spot records, field by field, in the HLSL's order.
    CHECK(block.spotCount == 2);
    for (std::size_t i = 0; i < SPOT_LIGHTS.size(); ++i) {
        INFO("spot light: ", i);
        CHECK(block.spots[i].position == SPOT_LIGHTS[i].position);
        CHECK(block.spots[i].color == SPOT_LIGHTS[i].color);
        CHECK(block.spots[i].intensity == SPOT_LIGHTS[i].intensity);
        CHECK(block.spots[i].range == SPOT_LIGHTS[i].range);
        CHECK(block.spots[i].direction == SPOT_LIGHTS[i].direction);
    }

    // task 3.6.2 — the appended tail on a view with NO ShadowView, which is what every pre-3.6.2
    // caller produces. An identity matrix and w == 0 is what the shader reads as "shade unshadowed",
    // so a packer that dropped the `valid` guard would put a stale or garbage matrix here.
    CHECK(block.lightViewProj == engine::Mat4::identity());
    CHECK(block.shadowParams == Vec4{});

    // task E.2.1 -- ...and a HEMISPHERE view writes a NON-ZERO delta. Without this arm, a packLights
    // that left ambientHalfDelta zero would be GREEN, because every other view in this case is Flat.
    engine::render::RenderView hemiView = view;
    hemiView.environment = {.skyColor = Vec3{0.5F, 0.25F, 0.125F},
                            .groundColor = Vec3{0.0625F, 0.03125F, 0.015625F},
                            .ambientMode = engine::render::AmbientMode::Hemisphere,
                            .ambientIntensity = 1.0F};
    const engine::render::detail::GpuLightBlock hemiBlock = engine::render::detail::packLights(hemiView);
    // Dyadic literals, so the halving and the differences are EXACT and the assertion can be `==`.
    CHECK(hemiBlock.ambientMid == Vec3{0.28125F, 0.140625F, 0.0703125F});
    CHECK(hemiBlock.ambientHalfDelta == Vec3{0.21875F, 0.109375F, 0.0546875F});
    CHECK_FALSE(hemiBlock.ambientHalfDelta == Vec3{});  // the anti-vacuity arm

    // The clamp: MAX_POINT_LIGHTS is the array's size, so a view carrying more (assembled by hand, as
    // the sample does — buildRenderView is not the only producer) must truncate rather than overrun.
    std::array<engine::render::PointLightData, 10> tooMany{};
    for (std::size_t i = 0; i < tooMany.size(); ++i) {
        tooMany[i].position = Vec3{static_cast<float>(i), 0.0F, 0.0F};
        tooMany[i].intensity = static_cast<float>(i);
    }
    view.points = tooMany;
    const engine::render::detail::GpuLightBlock clamped = engine::render::detail::packLights(view);
    CHECK(clamped.pointCount == engine::render::MAX_POINT_LIGHTS);
    CHECK(clamped.pointCount == 8);
    CHECK(clamped.points[7].intensity == 7.0F);  // the first 8 in order, not the last 8
    CHECK(clamped.eyePosition == eye);
    // task E.2.2 -- the budgets are INDEPENDENT at the packer too: the ten-point view still carries
    // the two spots, untruncated.
    CHECK(clamped.spotCount == 2);
}

TEST_CASE("render material: the spot record carries the resolved cone, and its tail is zero bits (PB14)") {
    // task E.2.2. THE ANGLES NEVER REACH THE GPU: packLights calls resolveSpotCone and the block
    // carries {scale, offset}. A packer that copied the two radians across instead would produce a
    // cone term of ~0.26 on the axis rather than 1 -- a plausible, dimmer, WRONG picture, which is
    // exactly the class this file's own opening rule is about.
    CHECK(sizeof(engine::render::detail::GpuSpotLight) == 64U);
    CHECK(offsetof(engine::render::detail::GpuSpotLight, direction) == 32U);
    CHECK(offsetof(engine::render::detail::GpuSpotLight, angleScale) == 44U);
    CHECK(offsetof(engine::render::detail::GpuSpotLight, angleOffset) == 48U);

    constexpr std::array SPOT_LIGHTS{
        engine::render::SpotLightData{.position = Vec3{41.0F, 42.0F, 43.0F},
                                      .direction = Vec3{-0.6F, 0.0F, -0.8F},
                                      .color = Vec3{0.15F, 0.35F, 0.45F},
                                      .intensity = 7.5F,
                                      .range = 50.0F,
                                      .innerConeRadians = 0.2F,
                                      .outerConeRadians = 0.4F},
        engine::render::SpotLightData{.position = Vec3{51.0F, 52.0F, 53.0F},
                                      .direction = Vec3{0.0F, -0.28F, -0.96F},
                                      .color = Vec3{0.05F, 0.85F, 0.95F},
                                      .intensity = 8.5F,
                                      .range = 60.0F,
                                      .innerConeRadians = 0.3F,
                                      .outerConeRadians = 0.7F},
    };
    engine::render::RenderView view;
    view.spots = SPOT_LIGHTS;
    const engine::render::detail::GpuLightBlock block = engine::render::detail::packLights(view);
    CHECK(block.spotCount == 2);

    // BIT FOR BIT: the packer calls the same function on the same floats, so this is `==`, not a
    // tolerance.
    const engine::render::SpotCone cone0 = engine::render::resolveSpotCone(0.2F, 0.4F);
    const engine::render::SpotCone cone1 = engine::render::resolveSpotCone(0.3F, 0.7F);
    CHECK(block.spots[0].angleScale == cone0.angleScale);
    CHECK(block.spots[0].angleOffset == cone0.angleOffset);
    CHECK(block.spots[1].angleScale == cone1.angleScale);
    CHECK(block.spots[1].angleOffset == cone1.angleOffset);
    // THE ANTI-VACUITY ARM: the angles were RESOLVED, not copied. Without these four the case above
    // would stay green under a packer that wrote src.innerConeRadians into angleScale, because the
    // oracle would then be compared against the same wrong number only if it too were wrong -- it is
    // not, but the arm is what makes the claim testable WITHOUT a GPU.
    CHECK(block.spots[0].angleScale != 0.2F);
    CHECK(block.spots[0].angleOffset != 0.4F);
    CHECK(block.spots[1].angleScale != 0.3F);
    CHECK(block.spots[1].angleOffset != 0.7F);

    // Everything past spotCount is ZEROED, not left holding whatever the stack had -- the bytes
    // travel whole and a garbage tail is a garbage upload. `GpuLightBlock block{}` at the top of
    // packLights is the one line this rests on.
    CHECK(block.spots[2].position == Vec3{});
    CHECK(block.spots[2].color == Vec3{});
    CHECK(block.spots[2].direction == Vec3{});
    CHECK(block.spots[2].intensity == 0.0F);
    CHECK(block.spots[2].range == 0.0F);
    CHECK(block.spots[2].angleScale == 0.0F);
    CHECK(block.spots[2].angleOffset == 0.0F);
    // The three pads, on a WRITTEN record and on an untouched one, as BITS: `== 0.0F` alone cannot
    // tell +0.0 from -0.0, and "zeroed" is a claim about bits.
    CHECK(bitsOfFloat(block.spots[0].pad0) == 0U);
    CHECK(bitsOfFloat(block.spots[0].pad1) == 0U);
    CHECK(bitsOfFloat(block.spots[0].pad2) == 0U);
    CHECK(bitsOfFloat(block.spots[2].pad0) == 0U);
    CHECK(bitsOfFloat(block.spots[2].pad1) == 0U);
    CHECK(bitsOfFloat(block.spots[2].pad2) == 0U);

    // The clamp: MAX_SPOT_LIGHTS is the array's size, so a view carrying more must truncate rather
    // than overrun -- the point rule, on its own budget.
    std::array<engine::render::SpotLightData, 10> tooMany{};
    for (std::size_t i = 0; i < tooMany.size(); ++i) {
        tooMany[i].position = Vec3{static_cast<float>(i), 0.0F, 0.0F};
        tooMany[i].intensity = static_cast<float>(i);
    }
    engine::render::RenderView manyView;
    manyView.spots = tooMany;
    const engine::render::detail::GpuLightBlock clamped = engine::render::detail::packLights(manyView);
    CHECK(clamped.spotCount == engine::render::MAX_SPOT_LIGHTS);
    CHECK(clamped.spotCount == 8);
    CHECK(clamped.spots[7].intensity == 7.0F);  // the first 8 in order, not the last 8

    // ...and a view with NO spots assigned at all -- which is every pre-E.2.2 caller -- writes a
    // zero count and a zero array, so the growth is invisible to it.
    const engine::render::RenderView empty;
    const engine::render::detail::GpuLightBlock emptyBlock = engine::render::detail::packLights(empty);
    CHECK(emptyBlock.spotCount == 0);
    CHECK(emptyBlock.spots[0].intensity == 0.0F);
}

TEST_CASE("render material: a spot record BEGINS with a point record, byte for byte (PB15)") {
    // task E.2.2. The shader's distance helper reads the same two rows for both light kinds, so the
    // first 32 bytes of a GpuSpotLight ARE a GpuPointLight -- asserted as BYTES rather than field by
    // field, because a padding or ordering difference between the two records is exactly what a
    // field-by-field comparison would not see.
    constexpr std::array POINT_LIGHTS{engine::render::PointLightData{
        .position = Vec3{1.25F, 2.5F, 3.75F}, .color = Vec3{0.125F, 0.25F, 0.5F}, .intensity = 6.0F, .range = 30.0F}};
    constexpr std::array SPOT_LIGHTS{engine::render::SpotLightData{.position = Vec3{1.25F, 2.5F, 3.75F},
                                                                   .direction = Vec3{0.0F, 0.0F, -1.0F},
                                                                   .color = Vec3{0.125F, 0.25F, 0.5F},
                                                                   .intensity = 6.0F,
                                                                   .range = 30.0F}};
    engine::render::RenderView view;
    view.points = POINT_LIGHTS;
    view.spots = SPOT_LIGHTS;
    const engine::render::detail::GpuLightBlock block = engine::render::detail::packLights(view);
    REQUIRE(block.pointCount == 1);
    REQUIRE(block.spotCount == 1);

    // Through const std::byte*, not through the two record types: the comparison is DELIBERATELY of
    // object representations, and clang-tidy's bugprone-suspicious-memory-comparison rejects a
    // memcmp over a float-carrying type -- correctly, in general, and not here, where "byte for
    // byte" IS the claim. std::byte has a unique object representation, so the intent is spelled
    // rather than suppressed.
    const auto* pointBytes = reinterpret_cast<const std::byte*>(&block.points[0]);
    const auto* spotBytes = reinterpret_cast<const std::byte*>(&block.spots[0]);
    CHECK(std::memcmp(pointBytes, spotBytes, sizeof(engine::render::detail::GpuPointLight)) == 0);
    // ANTI-VACUITY, AND IT STAYS INSIDE ONE RECORD. A memcmp over a length that had silently become
    // zero would make the arm above pass, so the length is pinned by value; and the claim is a PREFIX
    // claim, so the two records must genuinely diverge after it -- the direction row and the cone
    // pair follow. Reading 64 bytes from &points[0] would walk past that record into points[1],
    // which is pointer arithmetic past the end of the pointed-to object even where it happens to
    // land inside the array's storage.
    CHECK(sizeof(engine::render::detail::GpuPointLight) == 32U);
    CHECK(block.spots[0].direction != Vec3{});
    CHECK(block.spots[0].angleScale != 0.0F);
    CHECK(block.spots[0].angleOffset != 0.0F);
}

// ================================================================================================
// Tier 1 — a real Device, no window. The bridge's first cooked-texture-to-GPU crossing in this
// project's history, and the registry's lifecycle.
// ================================================================================================

namespace {

// A deterministic 8x8 RGBA8 source: a red/blue ramp across, green down, fully opaque. 64 distinct
// texels, so no encoder takes its degenerate flat-block arm by accident, and 8x8 is block-aligned in
// every format here so the top level uploads under the alignment rule while the chain's 2x2 and 1x1
// tail exercises the single-partial-block upload on a real GPU.
[[nodiscard]] std::vector<std::byte> makeSourceTexels() {
    std::vector<std::byte> texels(static_cast<std::size_t>(8U) * 8U * 4U);
    for (std::uint32_t y = 0; y < 8; ++y) {
        for (std::uint32_t x = 0; x < 8; ++x) {
            const std::size_t base = ((static_cast<std::size_t>(y) * 8U) + x) * 4U;
            texels[base + 0] = static_cast<std::byte>(255U - (x * 32U));
            texels[base + 1] = static_cast<std::byte>(y * 32U);
            texels[base + 2] = static_cast<std::byte>(x * 32U);
            texels[base + 3] = static_cast<std::byte>(255U);
        }
    }
    return texels;
}

struct CookedFamilyRow {
    CookedTextureFormat format;
    std::uint32_t expectedLevels;
};

}  // namespace

TEST_CASE("render material: every cooked format uploads through the bridge, mip tail included (PB5)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }

    // Artifacts COOKED IN MEMORY rather than read from a committed golden: only one of the four
    // frozen goldens (the 4x4 BC1) has a block-aligned top level, so "one committed golden per block
    // family" is not executable — the other two BC goldens are the refusal fixtures below. Cooking
    // here is sound because 3.3.3's manifest makes the cook deterministic, and it commits no fixture.
    constexpr std::array COOKED_FAMILY_ROWS{
        CookedFamilyRow{CookedTextureFormat::Bc1RgbUnorm, 4}, CookedFamilyRow{CookedTextureFormat::Bc1RgbSrgb, 4},
        CookedFamilyRow{CookedTextureFormat::Bc3Unorm, 4},    CookedFamilyRow{CookedTextureFormat::Bc3Srgb, 4},
        CookedFamilyRow{CookedTextureFormat::Bc4Unorm, 4},    CookedFamilyRow{CookedTextureFormat::Bc5Unorm, 4},
        CookedFamilyRow{CookedTextureFormat::Rgba8Unorm, 4},  CookedFamilyRow{CookedTextureFormat::Rgba8Srgb, 4},
    };
    CHECK(COOKED_FAMILY_ROWS.size() == 8);

    const std::vector<std::byte> source = makeSourceTexels();
    for (const CookedFamilyRow& row : COOKED_FAMILY_ROWS) {
        INFO("cooked format: ", engine::assets::toString(row.format));
        const engine::assets::TextureCookResult cooked = engine::assets::cookTexture(
            {.sourceGuid = {}, .width = 8, .height = 8, .rgba8 = source, .format = row.format, .generateMips = true});
        REQUIRE(cooked.status == engine::assets::TextureCookStatus::Ok);

        const engine::assets::CookedTextureParse parse = engine::assets::parseCookedTexture(cooked.bytes);
        REQUIRE(parse.status == engine::assets::CookedTextureStatus::Ok);
        CHECK(parse.view.levelCount() == row.expectedLevels);
        // The tail really is one partial block: at level 3 the extent is 1x1 and the level's own byte
        // length equals one block, which is exactly what uploadTexture validates against.
        CHECK(parse.view.levelWidth(3) == 1);
        CHECK(parse.view.levelBytes(3).size() == engine::assets::cookedTextureBlockBytes(row.format));

        const engine::rhi::TextureHandle texture = engine::render::createTextureFromCookedTexture(*device, parse.view);
        CHECK(texture.valid());
        if (texture.valid()) {
            device->destroyTexture(texture);
        }
    }
}

TEST_CASE("render material: the committed 4x4 BC1 golden uploads verbatim (PB6)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }

    // Golden A's bytes as committed — the one literal committed-artifact upload in this suite, and
    // the only place a file this project froze in 3.3.2 reaches a GPU unchanged.
    const engine::assets::CookedTextureParse parse =
        engine::assets::parseCookedTexture(std::as_bytes(std::span{aero_test::COOKED_TEXTURE_GOLDEN_BC1_4X4}));
    REQUIRE(parse.status == engine::assets::CookedTextureStatus::Ok);
    CHECK(parse.view.width() == 4);
    CHECK(parse.view.height() == 4);
    CHECK(parse.view.levelCount() == 3);
    CHECK((parse.view.format() == CookedTextureFormat::Bc1RgbSrgb));

    const engine::rhi::TextureHandle texture = engine::render::createTextureFromCookedTexture(*device, parse.view);
    CHECK(texture.valid());
    if (texture.valid()) {
        device->destroyTexture(texture);
    }
}

TEST_CASE("render material: a cooked artifact with an unaligned top level is refused, not uploaded (PB7)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }

    // Golden C (5x3 BC5) and Golden D (2x2 BC3) are PERFECTLY VALID cooked artifacts that this device
    // will not create a texture for: the block-alignment rule is D3D12's, adopted uniformly on every
    // backend rather than shipping a texture that uploads on macOS and fails on Windows. They are the
    // refusal fixtures precisely because they exist.
    const engine::assets::CookedTextureParse bc5 =
        engine::assets::parseCookedTexture(std::as_bytes(std::span{aero_test::COOKED_TEXTURE_GOLDEN_BC5_5X3}));
    REQUIRE(bc5.status == engine::assets::CookedTextureStatus::Ok);
    CHECK(bc5.view.width() == 5);
    CHECK(bc5.view.height() == 3);
    CHECK_FALSE(engine::render::createTextureFromCookedTexture(*device, bc5.view).valid());

    const engine::assets::CookedTextureParse bc3 =
        engine::assets::parseCookedTexture(std::as_bytes(std::span{aero_test::COOKED_TEXTURE_GOLDEN_BC3_SRGB_2X2}));
    REQUIRE(bc3.status == engine::assets::CookedTextureStatus::Ok);
    CHECK(bc3.view.width() == 2);
    CHECK(bc3.view.height() == 2);
    CHECK_FALSE(engine::render::createTextureFromCookedTexture(*device, bc3.view).valid());

    // The 1x1 RGBA8 golden is the CONTRAST that keeps the two refusals honest: a 1x1-block format is
    // trivially aligned, so a bridge that refused everything would redden here.
    const engine::assets::CookedTextureParse rgba8 =
        engine::assets::parseCookedTexture(std::as_bytes(std::span{aero_test::COOKED_TEXTURE_GOLDEN_RGBA8_1X1}));
    REQUIRE(rgba8.status == engine::assets::CookedTextureStatus::Ok);
    const engine::rhi::TextureHandle texture = engine::render::createTextureFromCookedTexture(*device, rgba8.view);
    CHECK(texture.valid());
    if (texture.valid()) {
        device->destroyTexture(texture);
    }
}

#if AERO_SHADER_TOOLS_ENABLED

    #include <aero/core/vfs.hpp>

    #include <memory>
    #include <utility>

namespace {

// A ForwardRenderer needs a colour and a depth format, which a RenderTarget supplies without a window
// (render_target_test.cpp's own pattern). Returns nullopt only when the caller has already gated on a
// live Device, so a nullopt here is a genuine failure rather than an environment skip.
[[nodiscard]] std::optional<engine::render::ForwardRenderer> makeForwardRenderer(
    engine::rhi::Device& device, const engine::render::RenderTarget& target) {
    engine::VirtualFileSystem vfs;
    vfs.mount(std::make_unique<engine::DirectoryBackend>(AERO_SHADERS_DIR));
    return engine::render::ForwardRenderer::create(
        device, vfs, {.colorFormat = target.colorFormat(), .depthFormat = target.depthFormat()});
}

// Cook an 8x8 source in memory and push it through the bridge — the whole chain this task built,
// used here only so the draw has a REAL texture in every slot rather than the built-in defaults.
// Invalid on any failure; the caller REQUIREs validity, so a silent fallback cannot hide.
[[nodiscard]] engine::rhi::TextureHandle makeCookedTexture(engine::rhi::Device& device, CookedTextureFormat format) {
    const std::vector<std::byte> source = makeSourceTexels();
    const engine::assets::TextureCookResult cooked = engine::assets::cookTexture(
        {.sourceGuid = {}, .width = 8, .height = 8, .rgba8 = source, .format = format, .generateMips = true});
    if (cooked.status != engine::assets::TextureCookStatus::Ok) {
        return {};
    }
    const engine::assets::CookedTextureParse parse = engine::assets::parseCookedTexture(cooked.bytes);
    if (parse.status != engine::assets::CookedTextureStatus::Ok) {
        return {};
    }
    return engine::render::createTextureFromCookedTexture(device, parse.view);
}

// One instance at the origin with an identity model matrix, so normalMatrix is identity too (the
// embed(transpose(inverse(toMat3(model)))) scene_render computes, for this trivial case).
[[nodiscard]] engine::render::MeshInstance makeInstance(engine::render::PrimitiveId primitive,
                                                        const engine::Mat4& viewProj,
                                                        engine::render::MaterialHandle material) {
    engine::render::MeshInstance instance;
    instance.primitive = primitive;
    instance.model = engine::Mat4::identity();
    instance.normalMatrix = engine::Mat4::identity();
    instance.mvp = viewProj;
    instance.material = material;
    return instance;
}

// A camera looking at the origin from a fixed eye. eyePosition is the field 1.4.1 carried unused and
// the GGX view vector finally reads, so it is set to the SAME point the view matrix was built from —
// a mismatch there is invisible in every tier-0 case and wrong in every specular highlight.
[[nodiscard]] engine::render::CameraView makeCamera() {
    const Vec3 eye{0.0F, 1.5F, 3.0F};
    return {engine::lookAt(eye, Vec3{}, Vec3{0.0F, 1.0F, 0.0F}),
            engine::perspective(engine::radians(60.0F), 1.0F, 0.1F, 100.0F), eye};
}

}  // namespace

TEST_CASE("render material: registry create/update/destroy, and stale handles are logged no-ops (PB8)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(*device, {64, 64});
    REQUIRE(target.has_value());
    auto forward = makeForwardRenderer(*device, *target);
    REQUIRE(forward.has_value());

    const engine::render::MaterialHandle fallback = forward->defaultMaterial();
    CHECK(fallback.valid());

    const engine::render::MaterialParams params{
        .baseColorFactor = Vec4{0.2F, 0.4F, 0.6F, 1.0F}, .metallicFactor = 0.5F, .roughnessFactor = 0.25F};
    const engine::render::MaterialHandle material = forward->createMaterial(params, {});
    CHECK(material.valid());
    CHECK((material != fallback));

    CHECK(forward->updateMaterial(material, engine::render::MaterialParams{}, {}));

    forward->destroyMaterial(material);
    // Stale from here on: update reports false, and a second destroy is a no-op rather than a
    // double-free (ASan is the backstop for the half a bool cannot express).
    CHECK_FALSE(forward->updateMaterial(material, params, {}));
    forward->destroyMaterial(material);

    // A never-minted handle is equally inert.
    CHECK_FALSE(forward->updateMaterial(engine::render::MaterialHandle{99, 7}, params, {}));
    forward->destroyMaterial(engine::render::MaterialHandle{});

    // Destroying the built-in default is a LOGGED NO-OP: it stays live, which is exactly what an
    // invalid MeshInstance::material needs in order to have something to fall back to.
    forward->destroyMaterial(fallback);
    CHECK((forward->defaultMaterial() == fallback));
    CHECK(forward->updateMaterial(fallback, engine::render::DEFAULT_MATERIAL_PARAMS, {}));

    // A slot reused after a destroy mints a NEW generation, so the old handle stays rejected.
    const engine::render::MaterialHandle reused = forward->createMaterial(params, {});
    CHECK(reused.valid());
    CHECK((reused != material));
    CHECK_FALSE(forward->updateMaterial(material, params, {}));
}

TEST_CASE("render material: identical sampler state dedups; mip mode and maxLod are in the key (PB9)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(*device, {64, 64});
    REQUIRE(target.has_value());
    auto forward = makeForwardRenderer(*device, *target);
    REQUIRE(forward.has_value());

    // create() pre-resolves the default SamplerDesc, so exactly one entry exists before anything here
    // asks for a sampler. A literal, not a re-read of the value under test.
    CHECK(forward->samplerCacheSize() == 1);

    const engine::render::MaterialHandle first = forward->createMaterial({}, {});
    const engine::render::MaterialHandle second = forward->createMaterial({}, {});
    CHECK(first.valid());
    CHECK(second.valid());
    CHECK(forward->samplerCacheSize() == 1);  // ten default descs, still one handle

    // Vary the MIP MODE alone: a dedup key that omitted it would report 1 here, which is the whole
    // point of the case (a wrong mip mode is invisible until a texture is minified on screen).
    engine::render::MaterialTextureSlots nearestMips;
    nearestMips.baseColor.sampler.mipmapMode = engine::rhi::MipmapMode::Nearest;
    CHECK(forward->createMaterial({}, nearestMips).valid());
    CHECK(forward->samplerCacheSize() == 2);
    CHECK(forward->createMaterial({}, nearestMips).valid());
    CHECK(forward->samplerCacheSize() == 2);  // the second ask hits the cache

    // Vary maxLod alone — the "mipFilter: none" idiom is Nearest + maxLod 0, so a key that stopped at
    // the mip mode would alias clamp-to-base onto plain nearest mipping.
    engine::render::MaterialTextureSlots clampToBase;
    clampToBase.baseColor.sampler.mipmapMode = engine::rhi::MipmapMode::Nearest;
    clampToBase.baseColor.sampler.maxLod = 0.0F;
    CHECK(forward->createMaterial({}, clampToBase).valid());
    CHECK(forward->samplerCacheSize() == 3);

    // Vary the wrap mode on a NON-FIRST slot, proving all five slots run through the same resolver.
    engine::render::MaterialTextureSlots clampedEmissive;
    clampedEmissive.emissive.sampler.addressU = engine::rhi::AddressMode::ClampToEdge;
    CHECK(forward->createMaterial({}, clampedEmissive).valid());
    CHECK(forward->samplerCacheSize() == 4);

    // updateMaterial runs the same resolution path — it may GROW the cache and never shrinks it.
    CHECK(forward->updateMaterial(first, {}, clampedEmissive));
    CHECK(forward->samplerCacheSize() == 4);

    // The Blend latch is renderer state, and nothing has drawn yet: it must read false here. Step 7's
    // draw loop is what sets it, and PB12 is what watches it latch exactly once.
    CHECK_FALSE(forward->hasWarnedBlendOpaque());
}

TEST_CASE("render material: a moved-from ForwardRenderer releases nothing twice (PB8)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(*device, {64, 64});
    REQUIRE(target.has_value());
    auto first = makeForwardRenderer(*device, *target);
    REQUIRE(first.has_value());
    const engine::render::MaterialHandle fallback = first->defaultMaterial();

    // The registry, the sampler cache and the three default textures all joined the members a move has
    // to transfer; ASan is what catches a missed one as a double free at scope exit.
    engine::render::ForwardRenderer movedTo = std::move(*first);
    CHECK((movedTo.defaultMaterial() == fallback));
    CHECK(movedTo.samplerCacheSize() == 1);
    CHECK_FALSE(first->defaultMaterial().valid());
    CHECK(first->samplerCacheSize() == 0);

    auto second = makeForwardRenderer(*device, *target);
    REQUIRE(second.has_value());
    movedTo = std::move(*second);  // move-assign over a LIVE renderer: exactly one release of each
    CHECK(movedTo.defaultMaterial().valid());
    CHECK(movedTo.samplerCacheSize() == 1);
    CHECK_FALSE(second->defaultMaterial().valid());
}

TEST_CASE("render material: a five-slot draw pushes BOTH fragment uniform blocks (PB11)") {
    // D11's VERIFY, the runtime half. The cooked sidecars say the fragment stage declares five
    // samplers and TWO uniform buffers (recorded before any visual judgment); this case is what
    // proves HLSL register b1 reaches pushFragmentUniforms(cmd, 1, ...) on a real device. The two
    // blocks are deliberately SIZE-DISTINGUISHABLE — Lights is 400 bytes and MaterialParams is 48 —
    // so a slot-crossed push is a size mismatch the backend surfaces, not a plausible picture.
    // No pixel assertions: this suite records draws without asserting their output (the task's own
    // posture), so the assertion is that recording and submission complete.
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(*device, {64, 64});
    REQUIRE(target.has_value());
    auto forward = makeForwardRenderer(*device, *target);
    REQUIRE(forward.has_value());

    // One cooked texture per slot, each in the format the sample cooks that slot in, so every block
    // family this task added reaches a BOUND SAMPLER and not merely an upload. Literal count 5.
    constexpr std::array SLOT_FORMATS{CookedTextureFormat::Bc1RgbSrgb, CookedTextureFormat::Bc1RgbUnorm,
                                      CookedTextureFormat::Bc5Unorm, CookedTextureFormat::Bc4Unorm,
                                      CookedTextureFormat::Bc1RgbSrgb};
    CHECK(SLOT_FORMATS.size() == 5);
    std::array<engine::rhi::TextureHandle, 5> textures{};
    for (std::size_t i = 0; i < SLOT_FORMATS.size(); ++i) {
        INFO("slot: ", i);
        textures[i] = makeCookedTexture(*device, SLOT_FORMATS[i]);
        REQUIRE(textures[i].valid());
    }

    engine::render::MaterialTextureSlots slots;
    slots.baseColor.texture = textures[0];
    slots.metallicRoughness.texture = textures[1];
    slots.normal.texture = textures[2];
    slots.occlusion.texture = textures[3];
    slots.emissive.texture = textures[4];
    const engine::render::MaterialParams params{.baseColorFactor = Vec4{0.0F, 1.0F, 0.0F, 1.0F},
                                                .emissiveFactor = Vec3{0.0F, 0.0F, 0.25F},
                                                .metallicFactor = 0.75F,
                                                .roughnessFactor = 0.3F};
    const engine::render::MaterialHandle mapped = forward->createMaterial(params, slots);
    REQUIRE(mapped.valid());

    // A double-sided Mask material, so the SAME recording exercises the cull-none pipeline, the flip
    // back to cull-back, and a non-zero pushed cutoff.
    engine::render::MaterialTextureSlots maskSlots;
    maskSlots.baseColor.texture = textures[0];
    const engine::render::MaterialHandle masked = forward->createMaterial(
        {.alpha = engine::render::MaterialAlpha::Mask, .alphaCutoff = 0.5F, .doubleSided = true}, maskSlots);
    REQUIRE(masked.valid());

    const engine::render::CameraView camera = makeCamera();
    const engine::Mat4 viewProj = camera.proj * camera.view;
    // Three instances in one view: the five-slot material, the double-sided mask (pipeline flips out
    // and back), and a DEFAULT-INVALID handle that must resolve to the built-in default material.
    const std::array<engine::render::MeshInstance, 3> instances{
        makeInstance(engine::render::PrimitiveId::Sphere, viewProj, mapped),
        makeInstance(engine::render::PrimitiveId::Cube, viewProj, masked),
        makeInstance(engine::render::PrimitiveId::Plane, viewProj, engine::render::MaterialHandle{}),
    };

    engine::render::RenderView view;
    view.camera = camera;
    // distinguishable from the material block's green; Flat x 1.0 reproduces the pre-E.2.1 constant
    view.environment = {.ambientMode = engine::render::AmbientMode::Flat,
                        .ambientColor = Vec3{1.0F, 0.0F, 0.0F},
                        .ambientIntensity = 1.0F};
    view.directional = {.direction = Vec3{-0.5F, -1.0F, -0.3F}, .color = Vec3::one(), .intensity = 2.0F};
    view.instances = instances;

    for (int frame = 0; frame < 2; ++frame) {
        INFO("frame: ", frame);
        std::optional<engine::render::Frame> open = target->beginFrame({0.0F, 0.0F, 0.0F, 1.0F});
        REQUIRE(open.has_value());
        forward->draw(*open, view);
        CHECK(target->endFrame(std::move(*open)));
    }

    CHECK_FALSE(forward->hasWarnedBlendOpaque());  // nothing here is Blend

    // Textures are BORROWED: destroying them is the caller's job and the registry never touches them.
    for (const engine::rhi::TextureHandle texture : textures) {
        device->destroyTexture(texture);
    }
}

TEST_CASE("render material: a Blend material draws opaque behind a latch that fires once (PB12)") {
    const engine::platform::Context ctx{{.headless = false}};
    if (!ctx.valid()) {
        AERO_SKIP_OR_FAIL("no real video driver available");
    }
    auto device = engine::rhi::Device::create();
    if (!device.has_value()) {
        AERO_SKIP_OR_FAIL("no GPU device available");
    }
    auto target = engine::render::RenderTarget::create(*device, {64, 64});
    REQUIRE(target.has_value());
    auto forward = makeForwardRenderer(*device, *target);
    REQUIRE(forward.has_value());

    const engine::render::MaterialHandle blend =
        forward->createMaterial({.alpha = engine::render::MaterialAlpha::Blend}, {});
    REQUIRE(blend.valid());
    // Registering one must NOT warn: the latch belongs to the DRAW path, so a material that is
    // created and never drawn stays silent.
    CHECK_FALSE(forward->hasWarnedBlendOpaque());

    const engine::render::CameraView camera = makeCamera();
    const engine::Mat4 viewProj = camera.proj * camera.view;
    const std::array<engine::render::MeshInstance, 2> instances{
        makeInstance(engine::render::PrimitiveId::Cube, viewProj, blend),
        makeInstance(engine::render::PrimitiveId::Sphere, viewProj, engine::render::MaterialHandle{}),
    };
    engine::render::RenderView view;
    view.camera = camera;
    view.directional = {.direction = Vec3{-0.5F, -1.0F, -0.3F}, .color = Vec3::one(), .intensity = 2.0F};
    view.instances = instances;

    std::optional<engine::render::Frame> first = target->beginFrame({0.0F, 0.0F, 0.0F, 1.0F});
    REQUIRE(first.has_value());
    forward->draw(*first, view);
    CHECK(target->endFrame(std::move(*first)));
    // Drawn, not refused — Blend renders OPAQUE in v1 — and the latch is now set.
    CHECK(forward->hasWarnedBlendOpaque());

    // A second frame with the same material: the latch stays set and the WARN cannot fire again.
    // "Once per renderer lifetime" is a property of the `if (!warnedBlendOnce)` guard rather than of
    // anything a bool can count, so this arm pins the guard's other half — the latch is never reset.
    std::optional<engine::render::Frame> second = target->beginFrame({0.0F, 0.0F, 0.0F, 1.0F});
    REQUIRE(second.has_value());
    forward->draw(*second, view);
    CHECK(target->endFrame(std::move(*second)));
    CHECK(forward->hasWarnedBlendOpaque());
}

#endif  // AERO_SHADER_TOOLS_ENABLED
