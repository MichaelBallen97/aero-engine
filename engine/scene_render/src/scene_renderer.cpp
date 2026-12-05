// engine/scene_render/src/scene_renderer.cpp — task 1.4.1: the World -> render bridge. The ONE TU in
// the tree that includes both scene component headers and render's vocabulary. buildRenderView is
// pure (no logging, no latches — see scene_renderer.hpp); SceneRenderer::render is the impure half
// that turns its diagnostic counts into once-per-lifetime latched WARNs around the pure build + draw.

#include <aero/core/log.hpp>
#include <aero/core/profiler.hpp>
#include <aero/scene/camera.hpp>
#include <aero/scene/environment.hpp>  // task E.2.1 -- a .cpp include: the public header names no component
#include <aero/scene/light.hpp>
#include <aero/scene/mesh_renderer.hpp>
#include <aero/scene/spot_light.hpp>  // task E.2.2
#include <aero/scene/transform.hpp>
#include <aero/scene/world.hpp>
#include <aero/scene_render/scene_renderer.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace engine::scene_render {

namespace {

// >= PrimitiveId::Count (an out-of-range MeshRenderer::primitive) -> Cube (D3/AC-12).
[[nodiscard]] render::PrimitiveId clampPrimitive(std::uint32_t primitive) {
    return primitive < static_cast<std::uint32_t>(render::PrimitiveId::Count)
               ? static_cast<render::PrimitiveId>(primitive)
               : render::PrimitiveId::Cube;
}

// Embeds a Mat3 (a rotation+scale block) into the upper-left 3x3 of a Mat4, translation column
// {0,0,0,1} — MeshInstance::normalMatrix carries a Mat3's worth of data in a Mat4 slot (D8's cbuffer
// convenience: the shader reads it via a (float3x3) cast, needing no separate Mat3 push-uniform path).
[[nodiscard]] Mat4 embed(const Mat3& m) {
    Mat4 result;  // identity default
    result.columns[0] = {m.columns[0].x, m.columns[0].y, m.columns[0].z, 0.0F};
    result.columns[1] = {m.columns[1].x, m.columns[1].y, m.columns[1].z, 0.0F};
    result.columns[2] = {m.columns[2].x, m.columns[2].y, m.columns[2].z, 0.0F};
    return result;
}

// Vec4 has no .xyz() member (CORRECTION 2, plan) — the free function xyz(Vec4) does the narrowing.
[[nodiscard]] Vec3 translationOf(const Mat4& m) { return xyz(m.columns[3]); }

// AERO_LOG_WARN once per SceneRenderer lifetime — never per frame (D5/D6's "latched" WARNs).
void warnOnce(bool& latch, const char* message) {
    if (!latch) {
        AERO_LOG_WARN("{}", message);
        latch = true;
    }
}

// task 3.1.5 — which material an emitted instance draws with. The D7 order, and THE ORDER IS THE
// SPECIFICATION:
//   1. an entity-level override that RESOLVES wins -- on every submesh of a model, and (task E.5.1) on
//      the one instance a primitive emits;
//   2. an override that does NOT resolve is COUNTED and falls through — it does not silently become
//      the fallback without a trace, and it does not blank the draw;
//   3. otherwise `fallbackMaterial`: for a submesh, its own bound handle, which may legitimately be
//      INVALID (the source assigned no material); for a primitive, NO_SOURCE_MATERIAL, always INVALID
//      -- a primitive has no source. INVALID resolves to ForwardRenderer::defaultMaterial() at draw
//      time, 3.4.1's contract, which is exactly what a primitive drew before E.5.1 whatever its
//      `material` said.
// The count fires ONCE PER EMITTED INSTANCE, not once per entity: it answers "how many draws could not
// use the material they were asked for", which is the number a diagnostic reader wants — an
// entity-level count would understate a seven-submesh model by a factor of seven. A primitive emits
// exactly one instance, so it counts at most one; an entity that emits nothing (arm 2) never gets here.
//
// task E.1.4: the last parameter is the COUNTER rather than the RenderView, so buildSelectionMaskSet
// -- which has no RenderView -- reaches the identical three-arm decision instead of carrying a copy
// that could drift. Nothing else about it moves, and SQ12 plus the untouched
// scene_render_bindings_test.cpp battery are what make that a claim rather than an assertion.
// task E.5.1: the second parameter was the SUBMESH, of which only `.material` was ever read; it became
// the FALLBACK HANDLE so the primitive arms of both builders reach this one decision rather than a copy
// of it. BR23-BR29 and SQ13-SQ14 are what make "exactly as the imported arm" a claim rather than an
// assertion.
[[nodiscard]] render::MaterialHandle resolveMaterial(const MeshRenderer& meshRenderer,
                                                     render::MaterialHandle fallbackMaterial,
                                                     const AssetBindingTable* bindings,
                                                     std::uint32_t& unresolvedMaterials) {
    if (meshRenderer.material.valid()) {
        const render::MaterialHandle overrideHandle =
            bindings != nullptr ? bindings->findMaterial(meshRenderer.material) : render::MaterialHandle{};
        if (overrideHandle.valid()) {
            return overrideHandle;
        }
        ++unresolvedMaterials;
    }
    return fallbackMaterial;
}

// task E.5.1 -- a primitive's D7 third arm (resolveMaterial above). A primitive has no source-assigned
// material, so its fallback is always the INVALID handle, which resolves to
// ForwardRenderer::defaultMaterial() at draw time. NAMED rather than spelled render::MaterialHandle{} at
// the two call sites so a reader sees WHY it is invalid, and so the two sites cannot spell it
// differently.
constexpr render::MaterialHandle NO_SOURCE_MATERIAL{};

// task F.1.2: what every visit of one buildSelectionMaskSet call reads and none writes.
struct MaskContext {
    World& world;
    Mat4 viewProj;
    const AssetBindingTable* bindings;
};

// The instances the three arms emit for ONE entity alone, appended to `bucket`; returns how many. Moved, not
// rewritten, from the loop body buildSelectionMaskSet used to carry (E.1.4): the arms are buildRenderView's own.
// It never touches withoutGeometry -- the caller decides the marker, from the selected entity's whole reach.
[[nodiscard]] std::uint32_t emitOwnInstances(const MaskContext& context, Entity entity,
                                             std::vector<render::MeshInstance>& bucket, SelectionMaskSet& set) {
    World& world = context.world;
    // THE Transform CLAUSE IS NOT DEFENSIVE: buildRenderView walks each<Transform, MeshRenderer>,
    // so an entity without one is NOT DRAWN by the forward pass at all: it contributes no instance
    // here, and the caller's walk of the selected entity's whole reach decides the marker.
    if (!world.has<Transform>(entity) || !world.has<MeshRenderer>(entity)) {
        return 0U;
    }
    const MeshRenderer& meshRenderer = *world.get<MeshRenderer>(entity);
    const Mat4 model = worldMatrix(world, entity);
    const Mat4 normalMatrix = embed(transpose(inverse(toMat3(model))));

    // --- arm 1: no reference -> ONE primitive instance, buildRenderView's own arm.
    if (!meshRenderer.mesh.valid()) {
        render::MeshInstance instance;
        instance.primitive = clampPrimitive(meshRenderer.primitive);
        instance.model = model;
        instance.normalMatrix = normalMatrix;
        instance.color = meshRenderer.color;
        // COMPOSED PER INSTANCE as viewProj * model, never accumulated and never read back off
        // another instance -- SQ8 recomputes it independently and would be vacuous otherwise.
        instance.mvp = context.viewProj * model;
        // task E.5.1: the SAME resolution buildRenderView's arm 1 performs, and it is not optional --
        // renderSelectionMask takes this instance's CULL MODE from its resolved material (E.1.4's D5),
        // so a doubleSided material resolved there and not here would draw a plane's underside and
        // leave it unoutlined. SQ13 is the witness that the two arms agree.
        instance.material =
            resolveMaterial(meshRenderer, NO_SOURCE_MATERIAL, context.bindings, set.unresolvedMaterials);
        bucket.push_back(instance);
        return 1U;
    }

    // --- arm 2: a reference with nothing to resolve it -> no instance.
    const MeshBinding* binding = context.bindings != nullptr ? context.bindings->findMesh(meshRenderer.mesh) : nullptr;
    if (binding == nullptr) {
        ++set.unresolvedMeshes;
        return 0U;
    }

    // --- arm 3: resolved -> ONE INSTANCE PER MATCHING SUBMESH. Instances are NOT capped: one
    // entity with seven submeshes emits seven, because the forward pass has no instance cap
    // either and inventing one here would make the mask disagree with the picture for exactly the
    // models most likely to be selected.
    std::uint32_t emitted = 0;
    for (const MeshBindingSubmesh& sub : binding->submeshes) {
        if (sub.sourceMeshIndex != meshRenderer.meshIndex) {
            continue;
        }
        render::MeshInstance instance;
        instance.primitive = clampPrimitive(meshRenderer.primitive);  // IGNORED while `mesh` is valid
        instance.mesh = binding->mesh;
        instance.submesh = sub.submesh;
        instance.model = model;
        instance.normalMatrix = normalMatrix;
        instance.color = meshRenderer.color;
        instance.material = resolveMaterial(meshRenderer, sub.material, context.bindings, set.unresolvedMaterials);
        instance.mvp = context.viewProj * model;
        bucket.push_back(instance);
        ++emitted;
    }
    if (emitted == 0) {
        // A STALE meshIndex: the same observable as arm 2, a different cause, and the editor's
        // ledger is where the cause is nameable.
        ++set.unresolvedMeshes;
    }
    return emitted;
}

// One entity's own instances, at most once per call: the first visit emits and records whether it did, any later
// visit -- by any walk -- emits nothing and reads that answer.
[[nodiscard]] bool visitOnce(const MaskContext& context, Entity entity, std::vector<render::MeshInstance>& bucket,
                             SelectionMaskScratch& scratch, SelectionMaskSet& set) {
    if (scratch.visits.size() <= entity.index) {
        scratch.visits.resize(static_cast<std::size_t>(entity.index) + 1U);
    }
    const SelectionMaskVisit mark = scratch.visits[entity.index];
    if (mark.epoch == scratch.epoch) {
        return mark.outlined;
    }
    const bool outlined = emitOwnInstances(context, entity, bucket, set) > 0U;
    scratch.visits[entity.index] = SelectionMaskVisit{.epoch = scratch.epoch, .outlined = outlined};
    return outlined;
}

// Children in attach order, pushed reversed so the first child pops first: a pre-order in attach order.
void pushChildren(const World& world, Entity parent, std::vector<Entity>& stack) {
    const std::size_t first = stack.size();
    world.eachChild(parent, [&stack](Entity child) { stack.push_back(child); });
    std::reverse(stack.begin() + static_cast<std::ptrdiff_t>(first), stack.end());
}

// The reach of one selected entity (D3): its whole subtree when it has no parent; otherwise itself alone when it has
// geometry of its own, else its subtree. Returns whether anything in the reach is outlined -- by this walk, or by an
// earlier walk in the same call.
[[nodiscard]] bool walkReach(const MaskContext& context, Entity root, std::vector<render::MeshInstance>& bucket,
                             SelectionMaskScratch& scratch, SelectionMaskSet& set) {
    const World& world = context.world;
    const bool topLevel = !world.parent(root).valid();
    bool outlined = visitOnce(context, root, bucket, scratch, set);
    if (outlined && !topLevel) {
        return true;  // an inner entity with geometry of its own outlines itself alone
    }
    scratch.walk.clear();
    pushChildren(world, root, scratch.walk);
    while (!scratch.walk.empty()) {
        const Entity entity = scratch.walk.back();
        scratch.walk.pop_back();
        // Never `outlined = outlined || visitOnce(...)`: once one entity outlined, that form skips every later
        // visit and its emission.
        const bool own = visitOnce(context, entity, bucket, scratch, set);
        outlined = outlined || own;
        pushChildren(world, entity, scratch.walk);
    }
    return outlined;
}

}  // namespace

// Declared beside buildSelectionMaskSet and defined HERE, immediately above its one engine-side
// caller, so a reader meets the resolution before the walk that uses it. D6's rule, unchanged since
// 1.4.1: lowest entity index wins.
Entity activeDirectionalLight(World& world) {
    Entity winner{};
    world.each<DirectionalLight>([&winner](Entity le, DirectionalLight&) {
        if (!winner.valid() || le.index < winner.index) {
            winner = le;
        }
    });
    return winner;
}

// task E.2.4: the walk buildRenderView used to run INLINE, extracted verbatim so the editor's
// material preview reads the bridge's OWN answer. Nothing was "improved" in the move.
ResolvedDirectionalLight resolveDirectionalLight(World& world) {
    ResolvedDirectionalLight resolved;
    // The winner comes from activeDirectionalLight, which is the ONLY tie-break (E.2.3's D8). This
    // walk keeps its own ++count because that diagnostic counts every directional light in the scene
    // rather than describing the winner, and it must still run for EVERY light.
    resolved.entity = activeDirectionalLight(world);
    world.each<DirectionalLight>([&](Entity le, DirectionalLight& dl) {
        ++resolved.count;
        if (le != resolved.entity) {
            return;
        }
        // task 3.6.2: DESIGNATED, not positional. The old form was a three-value brace-init, and
        // appending four fields to DirectionalLightData would have left it compiling while the four
        // new ones silently took their DEFAULTS -- a shadow toggle that never reflects the light,
        // with every test green. Naming every field makes a future append a compile error here
        // instead of a silent one.
        resolved.data = {.direction = normalize(transformDirection(worldMatrix(world, le), {0.0F, 0.0F, -1.0F})),
                         .color = dl.color,
                         .intensity = dl.intensity,
                         .castsShadows = dl.castsShadows,
                         .shadowBias = dl.shadowBias,
                         .shadowNormalBias = dl.shadowNormalBias,
                         .shadowDistance = dl.shadowDistance};
    });
    return resolved;
}

// task E.2.4: the environment walk (task E.2.1), extracted the same way and for the same reason.
// NONE resolves to the defaults RenderView::environment already holds and is NOT a diagnostic,
// because a world without one is the ordinary state of every scene authored before that task.
ResolvedEnvironment resolveEnvironment(World& world) {
    ResolvedEnvironment resolved;
    world.each<Environment>([&](Entity ee, Environment& env) {
        ++resolved.count;
        if (!resolved.entity.valid() || ee.index < resolved.entity.index) {
            resolved.entity = ee;
            // DESIGNATED, not positional (3.6.2's rule): an appended field must be a compile error
            // here, never a silent default. The two SELECTORS are CLAMPED -- the clampPrimitive rule,
            // so a hand-edited 7 renders mode 0 rather than reinterpreting a byte.
            resolved.data = {.backgroundMode = render::clampBackgroundMode(env.backgroundMode),
                             .skyColor = env.skyColor,
                             .horizonColor = env.horizonColor,
                             .groundColor = env.groundColor,
                             .solidColor = env.solidColor,
                             .ambientMode = render::clampAmbientMode(env.ambientMode),
                             .ambientColor = env.ambientColor,
                             .ambientIntensity = env.ambientIntensity};
        }
    });
    return resolved;
}

ResolvedCameraView resolveCameraView(const World& world, Entity cameraEntity, const Camera& camera,
                                     rhi::Extent2D viewport) {
    const float aspect =
        viewport.height != 0 ? static_cast<float>(viewport.width) / static_cast<float>(viewport.height) : 1.0F;
    const Mat4 camWorld = worldMatrix(world, cameraEntity);
    const CameraCheck check = checkCamera(camera, camWorld, aspect);
    if (check.fault != CameraFault::None) {
        return {.camera = {}, .fault = check.fault};
    }
    return {.camera = {.view = check.view, .proj = check.proj, .eyePosition = translationOf(camWorld)},
            .fault = CameraFault::None};
}

namespace {

// buildRenderView's body. `faultOut` is None unless the lowest-index Camera was refused (task F.1.5); the public
// overload drops it and SceneRenderer::render turns it into one latched WARN.
render::RenderView buildRenderViewImpl(World& world, RenderViewScratch& scratch, rhi::Extent2D viewport,
                                       const render::CameraView* cameraOverride, const AssetBindingTable* bindings,
                                       CameraFault& faultOut) {
    AERO_PROFILE_ZONE;
    faultOut = CameraFault::None;
    scratch.instances.clear();
    scratch.points.clear();
    scratch.spots.clear();  // task E.2.2
    render::RenderView view;

    // --- renderable instances: each<Transform, MeshRenderer> (AC-6/AC-8 — no Transform => excluded) ---
    // The scene walk ALWAYS runs first, unchanged, so view.cameraCount stays filled on every path
    // below (task 2.3.1 AC-2/AC-3: it stays informational even when an override replaces the camera —
    // a future Phase 4 Game view will want it).
    world.each<Transform, MeshRenderer>([&](Entity e, Transform& /*transform*/, MeshRenderer& meshRenderer) {
        const Mat4 model = worldMatrix(world, e);
        // Hoisted above the branch, which is a PURE motion: both were computed unconditionally in the
        // pre-3.1.5 body too, and neither reads meshRenderer.
        const Mat4 normalMatrix = embed(transpose(inverse(toMat3(model))));  // correct normals under non-uniform scale

        // --- arm 1: no MESH reference -> ONE primitive instance. For a NIL `material` this is still the
        // pre-3.1.5 path byte for byte, which is INV-D3's first half: resolveMaterial returns
        // NO_SOURCE_MATERIAL without reading the table or touching the counter, and that is the value the
        // default-initialised field held before. task E.5.1: a VALID `material` now resolves HERE through
        // the same D7 order arm 3 uses -- wins when bound, COUNTED when not -- where before it was written
        // to the component, loaded by the ledger and then discarded at this line.
        if (!meshRenderer.mesh.valid()) {
            render::MeshInstance instance;
            instance.primitive = clampPrimitive(meshRenderer.primitive);
            instance.model = model;
            instance.normalMatrix = normalMatrix;
            instance.color = meshRenderer.color;
            instance.material = resolveMaterial(meshRenderer, NO_SOURCE_MATERIAL, bindings, view.unresolvedMaterials);
            scratch.instances.push_back(instance);  // mvp filled below, once the camera is known
            return;
        }

        // --- arm 2: a reference with nothing to resolve it. ZERO instances, one count. `bindings ==
        // nullptr` is the sample/runtime/test case and is NOT an error; a missing entry is the
        // ordinary in-flight state between a drop and the ledger's upload.
        const MeshBinding* binding = bindings != nullptr ? bindings->findMesh(meshRenderer.mesh) : nullptr;
        if (binding == nullptr) {
            ++view.unresolvedMeshes;
            return;
        }

        // --- arm 3: resolved. ONE INSTANCE PER MATCHING SUBMESH. The filter is by sourceMeshIndex,
        // which is the D2 join key: one cooked container holds every mesh of the model, so an entity
        // referencing mesh 3 draws exactly the submeshes mesh 3 produced. Zero matches is a STALE
        // meshIndex and counts as unresolved — same observable as arm 2, different cause, and the
        // editor's ledger is where the cause is nameable.
        std::uint32_t emitted = 0;
        for (const MeshBindingSubmesh& sub : binding->submeshes) {
            if (sub.sourceMeshIndex != meshRenderer.meshIndex) {
                continue;
            }
            render::MeshInstance instance;
            instance.primitive = clampPrimitive(meshRenderer.primitive);  // IGNORED while `mesh` is valid; set
                                                                          // anyway so the struct never carries
                                                                          // a stale value
            instance.mesh = binding->mesh;
            instance.submesh = sub.submesh;
            instance.model = model;
            instance.normalMatrix = normalMatrix;
            instance.color = meshRenderer.color;
            instance.material = resolveMaterial(meshRenderer, sub.material, bindings, view.unresolvedMaterials);
            scratch.instances.push_back(instance);  // mvp filled below, once the camera is known
            ++emitted;
        }
        if (emitted == 0) {
            ++view.unresolvedMeshes;
        }
    });

    // --- camera: lowest entity index wins (D5) ---
    Entity camEntity{};
    const Camera* cam = nullptr;
    world.each<Camera>([&](Entity e, Camera& c) {
        ++view.cameraCount;
        if (!camEntity.valid() || e.index < camEntity.index) {
            camEntity = e;
            cam = &c;
        }
    });

    // Task 2.3.1: a three-arm decision, in this exact order. The instance loop above and the light
    // walk below are UNTOUCHED by any of the three arms (INV-4) — S7's sabotage is hoisting the light
    // walk above this resolution, which would change the empty-world diagnostics below.
    if (cameraOverride != nullptr) {
        // The override REPLACES the World's camera entirely (D3): all three CameraView fields, by
        // whole-struct assignment. `viewport` is deliberately NOT consulted here — the caller already
        // resolved the aspect into cameraOverride->proj.
        view.camera = *cameraOverride;
        view.hasCamera = true;
    } else if (!camEntity.valid()) {
        // 0 cameras (D5), no override: nothing to draw; the frame's own clear still shows. This is
        // BYTE-FOR-BYTE the pre-2.3.1 path, including the early return that skips the light walk below
        // (INV-4) — directionalCount stays 0 and pointsTruncated stays false on this arm.
        view.hasCamera = false;
        view.instances = scratch.instances;
        view.points = scratch.points;
        view.spots = scratch.spots;  // task E.2.2: EMPTY -- the walk below has not run (INV-4)
        return view;
    } else {
        // task F.1.5: ONE resolution, shared with the editor's camera preview. A Camera checkCamera refuses
        // returns exactly as the 0-camera arm does -- no camera, the instance spans set, the light walk
        // skipped (INV-4) -- and the next Camera is not tried.
        const ResolvedCameraView resolved = resolveCameraView(world, camEntity, *cam, viewport);
        if (resolved.fault != CameraFault::None) {
            faultOut = resolved.fault;
            view.hasCamera = false;
            view.instances = scratch.instances;
            view.points = scratch.points;
            view.spots = scratch.spots;
            return view;
        }
        view.camera = resolved.camera;
        view.hasCamera = true;
    }

    const Mat4 viewProj = view.camera.proj * view.camera.view;
    for (render::MeshInstance& instance : scratch.instances) {
        instance.mvp = viewProj * instance.model;
    }

    // --- lights (D6): one directional (lowest index), <= MAX_POINT_LIGHTS point lights ---
    // task E.2.4: BOTH resolutions are now FUNCTIONS (resolveDirectionalLight / resolveEnvironment
    // above), and this walk calls them rather than repeating them -- so the editor's material preview
    // reads the bridge's own answer BY CONSTRUCTION. They sit HERE, below the 0-camera early return,
    // so that arm still leaves directionalCount and environmentCount at 0 (2.3.1's INV-4, unchanged),
    // and in this ORDER, so a future reader sees the same sequence of World walks the pre-E.2.4 body
    // performed.
    const ResolvedDirectionalLight sun = resolveDirectionalLight(world);
    view.directional = sun.data;
    view.directionalCount = sun.count;
    const ResolvedEnvironment environment = resolveEnvironment(world);
    view.environment = environment.data;
    view.environmentCount = environment.count;
    world.each<PointLight>([&](Entity le, PointLight& pl) {
        if (scratch.points.size() >= render::MAX_POINT_LIGHTS) {
            view.pointsTruncated = true;
            return;
        }
        scratch.points.push_back({translationOf(worldMatrix(world, le)), pl.color, pl.intensity, pl.range});
    });
    // --- spot lights (task E.2.2): <= MAX_SPOT_LIGHTS in iteration order -- the point walk's rule
    // verbatim, with its OWN budget and flag. Position from the world translation (PointLight's
    // rule) and direction from the entity's -Z world axis (DirectionalLight's rule above): ONE rule
    // for every directional thing, and a Transform-less entity resolves to the origin, -Z. A
    // zero-scale entity asserts inside normalize in Debug and yields NaN in Release, exactly as the
    // directional light does -- inherited, out of contract, recorded in docs/10.
    world.each<SpotLight>([&](Entity le, SpotLight& sl) {
        if (scratch.spots.size() >= render::MAX_SPOT_LIGHTS) {
            view.spotsTruncated = true;
            return;
        }
        const Mat4 lightWorld = worldMatrix(world, le);
        // DESIGNATED, not positional (3.6.2's rule): an appended field is a compile error here,
        // never a silent default. The angles travel as RADIANS; packLights resolves the cone.
        scratch.spots.push_back({.position = translationOf(lightWorld),
                                 .direction = normalize(transformDirection(lightWorld, {0.0F, 0.0F, -1.0F})),
                                 .color = sl.color,
                                 .intensity = sl.intensity,
                                 .range = sl.range,
                                 .innerConeRadians = sl.innerConeRadians,
                                 .outerConeRadians = sl.outerConeRadians});
    });

    view.instances = scratch.instances;
    view.points = scratch.points;
    view.spots = scratch.spots;  // task E.2.2
    return view;
}

}  // namespace

render::RenderView buildRenderView(World& world, RenderViewScratch& scratch, rhi::Extent2D viewport,
                                   const render::CameraView* cameraOverride, const AssetBindingTable* bindings) {
    CameraFault dropped = CameraFault::None;
    return buildRenderViewImpl(world, scratch, viewport, cameraOverride, bindings, dropped);
}

SelectionMaskSet buildSelectionMaskSet(World& world, std::span<const Entity> selected, Entity primary,
                                       const render::CameraView& camera, SelectionMaskScratch& scratch,
                                       const AssetBindingTable* bindings, std::size_t entityCap) {
    AERO_PROFILE_ZONE;
    scratch.secondary.clear();
    scratch.primary.clear();
    scratch.withoutGeometry.clear();
    SelectionMaskSet set;
    const MaskContext context{.world = world,
                              .viewProj = camera.proj * camera.view,  // ONE composition, reused per instance
                              .bindings = bindings};

    // A value-initialised mark (epoch 0) reads "not visited" because 0 is never a live epoch. On the wrap every
    // mark is reset first, or a mark written 2^32 calls ago would read as visited by this one.
    if (++scratch.epoch == 0U) {
        std::fill(scratch.visits.begin(), scratch.visits.end(), SelectionMaskVisit{});
        scratch.epoch = 1U;
    }

    // Pass A: the primary first, so everything it reaches lands in `primary` whatever the selection order. It
    // counts live entities exactly as pass B does, so a primary at position `entityCap` is skipped by both, never
    // walked by one.
    bool primaryOutlined = false;
    if (world.alive(primary)) {
        std::size_t liveBefore = 0;
        for (const Entity entity : selected) {
            if (!world.alive(entity)) {
                continue;
            }
            if (entity == primary) {
                if (liveBefore < entityCap) {
                    primaryOutlined = walkReach(context, primary, scratch.primary, scratch, set);
                }
                break;
            }
            ++liveBefore;
        }
    }

    // Pass B: selection order.
    std::size_t processed = 0;
    for (const Entity entity : selected) {
        // THE DEAD-HANDLE TEST COMES FIRST, and the order is not cosmetic. 2.3.2's A7 rule verbatim:
        // dead and null handles are skipped SILENTLY and do NOT advance the counter -- a stale handle
        // must not consume another entity's budget. buildSelectionOverlay tests its cap first only
        // because it BREAKS; here the cap arm counts and continues, so a run of dead handles at the
        // front would exhaust the budget and a dead handle past position 256 would be counted as
        // over-cap.
        if (!world.alive(entity)) {
            continue;
        }
        if (processed >= entityCap) {
            // Not walked and no marker of its own, yet still outlined when a walked reach covers it; COUNTED so
            // it is not silent.
            ++set.skippedOverCap;
            continue;
        }
        ++processed;
        // Pass A walked the primary's reach first and pass B reads its answer (`primaryOutlined`) when it
        // reaches the primary. A primary handle NOT in `selected` contributes
        // nothing and is not an error -- Selection guarantees the pairing, and this takes a span plus
        // a handle rather than a const Selection& so a tier-0 case can drive it from a plain array.
        const bool outlined =
            (entity == primary) ? primaryOutlined : walkReach(context, entity, scratch.secondary, scratch, set);
        if (!outlined) {
            scratch.withoutGeometry.push_back(entity);  // D11: THE marker list, decided once per selected entity
        }
    }

    set.secondary = scratch.secondary;
    set.primary = scratch.primary;
    set.withoutGeometry = scratch.withoutGeometry;
    return set;
}

SceneRenderer::SceneRenderer(render::ForwardRenderer&& fwd, render::SkyPass&& skyPassValue) noexcept
    : forward(std::move(fwd)), sky(std::move(skyPassValue)) {}

std::optional<SceneRenderer> SceneRenderer::create(rhi::Device& device, const VirtualFileSystem& shaderVfs,
                                                   rhi::TextureFormat colorFormat, rhi::TextureFormat depthFormat,
                                                   const SceneRendererConfig& /*config*/) {
    AERO_PROFILE_ZONE;
    std::optional<render::ForwardRenderer> fwd =
        render::ForwardRenderer::create(device, shaderVfs, {.colorFormat = colorFormat, .depthFormat = depthFormat});
    if (!fwd.has_value()) {
        // D11/AC-12: a non-depth Renderer (depthFormat == Invalid) fails inside ForwardRenderer::create,
        // which already logged the ERROR — nothing to add here.
        return std::nullopt;
    }
    // task E.2.1: from the SAME two formats as the ForwardRenderer, because the sky records into the
    // SAME pass. Ordered AFTER it deliberately: a sky failure destroys the already-built
    // ForwardRenderer through its own destructor on the way out, with no leak and no second ERROR --
    // SkyPass::create has already logged the cause.
    std::optional<render::SkyPass> skyPassValue =
        render::SkyPass::create(device, shaderVfs, {.colorFormat = colorFormat, .depthFormat = depthFormat});
    if (!skyPassValue.has_value()) {
        return std::nullopt;
    }
    return SceneRenderer{std::move(*fwd), std::move(*skyPassValue)};
}

render::ForwardRenderer& SceneRenderer::renderer() noexcept { return forward; }
const render::ForwardRenderer& SceneRenderer::renderer() const noexcept { return forward; }
render::SkyPass& SceneRenderer::skyPass() noexcept { return sky; }
const render::SkyPass& SceneRenderer::skyPass() const noexcept { return sky; }
AssetBindingTable& SceneRenderer::bindings() noexcept { return bindingTable; }
const AssetBindingTable& SceneRenderer::bindings() const noexcept { return bindingTable; }
std::uint32_t SceneRenderer::lastUnresolvedMeshes() const noexcept { return lastUnresolvedMeshesValue; }
std::uint32_t SceneRenderer::lastUnresolvedMaterials() const noexcept { return lastUnresolvedMaterialsValue; }

void SceneRenderer::render(World& world, render::Frame& frame, const render::CameraView* cameraOverride) {
    AERO_PROFILE_ZONE;
    // task 3.6.2 (D5/AC-51): NOT const -- view.shadow is assigned from renderShadowMap below. That
    // is the ONE channel between the two ForwardRenderer calls, and it is why there is no renderer
    // member holding a light matrix.
    CameraFault cameraFault = CameraFault::None;
    render::RenderView view =
        buildRenderViewImpl(world, scratch, frame.extent(), cameraOverride, &bindingTable, cameraFault);
    if (cameraOverride == nullptr) {  // D3: an override suppresses the two CAMERA WARNs, nothing else
        if (view.cameraCount == 0) {
            warnOnce(noCameraWarned, "SceneRenderer: no Camera in world; nothing rendered");
        } else if (view.cameraCount > 1) {
            warnOnce(multiCameraWarned, "SceneRenderer: multiple Cameras; using lowest entity index");
        }
        // task F.1.5: the lowest Camera was refused. Format-first, like warnOnce: a two-string call would log
        // the first string and drop the second.
        if (cameraFault != CameraFault::None && !undrawableCameraWarned) {
            AERO_LOG_WARN("SceneRenderer: the Camera cannot be drawn ({}); nothing rendered",
                          cameraFaultLabel(cameraFault));
            undrawableCameraWarned = true;
        }
    }
    if (view.directionalCount > 1) {
        warnOnce(multiDirWarned, "SceneRenderer: multiple DirectionalLights; using lowest entity index");
    }
    if (view.pointsTruncated) {
        warnOnce(pointTruncWarned, "SceneRenderer: >MAX_POINT_LIGHTS PointLights; extras dropped");
    }
    if (view.spotsTruncated) {
        warnOnce(spotTruncWarned, "SceneRenderer: >MAX_SPOT_LIGHTS SpotLights; extras dropped");
    }
    // task E.2.1: ZERO Environments is NOT a diagnostic -- it is the ordinary state of every scene
    // authored before this task, and it renders with EnvironmentData's own defaults.
    if (view.environmentCount > 1) {
        warnOnce(multiEnvironmentWarned, "SceneRenderer: multiple Environments; using lowest entity index");
    }
    // task 3.1.5 (D7): the two new diagnostics are LATCHED, not WARNed. Unresolved is transient BY
    // DESIGN — every frame between a drop and the ledger's upload legitimately counts nonzero — so a
    // latched WARN would fire once per session on correct behaviour and teach readers to ignore the
    // whole channel. The editor's scene-asset ledger owns the user-facing message; it is the only
    // layer that knows Loading from Failed. These two members exist because a RenderView does not
    // outlive this call.
    lastUnresolvedMeshesValue = view.unresolvedMeshes;
    lastUnresolvedMaterialsValue = view.unresolvedMaterials;
    // task 3.6.2: the depth pass records onto its OWN command buffer and submits it, so it orders
    // BEFORE the frame's -- which is what lets draw() sample the map with no explicit barrier
    // (render_target.hpp's own note states the same guarantee for its colour texture). It is legal
    // inside the caller's open frame because the two passes are on different command buffers and
    // SDL's pass-in-progress guard is per command buffer.
    view.shadow = forward.renderShadowMap(view);
    // task E.2.1: THE SKY, BEFORE OPAQUE, into the caller's OPEN pass. Depth test and depth write are
    // both OFF on its pipeline, so geometry overdraws it and E.1.1's Tested debug lines still
    // depth-test against a CLEARED 1.0 wherever only sky was drawn -- which is what keeps E.1.2's grid
    // visible over the ground half. It no-ops when !view.hasCamera, exactly as draw() does, and it
    // sets no viewport and no scissor, exactly as draw() does not.
    sky.draw(frame, view);
    forward.draw(frame, view);  // no-ops when !view.hasCamera
}

}  // namespace engine::scene_render
