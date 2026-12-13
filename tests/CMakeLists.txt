# tests/ — doctest unit tests (docs/04). Harness created by task 0.1.4.

find_package(doctest CONFIG REQUIRED)

# aero_tests links SDL3::SDL3 EXPLICITLY (not merely transitively via aero::platform) so the
# white-box pump test (platform_event_test.cpp) can #include <SDL3/SDL.h> and push synthetic SDL
# events through the real Context::pollEvent. Tests are OUTSIDE the boundary rule — docs/04 governs
# engine PUBLIC headers, not test TUs. This does not touch the boundary probes below (separate
# targets, each linking only its own engine library).
find_package(SDL3 CONFIG REQUIRED)

# One runner for the whole project: test TUs register TEST_CASEs, test_main.cpp
# only generates main(). This is the repo's first compiled+linked target.
add_executable(aero_tests
    test_main.cpp
    vulkan_stack_pin.cpp  # task 0.5.2 — Linux/LSan-only: pin the Vulkan loader stack mapped (no-op elsewhere)
    sanity_test.cpp
    profiler_test.cpp
    handle_test.cpp
    slot_map_test.cpp
    log_test.cpp
    math_test.cpp
    jobs_test.cpp
    time_test.cpp
    vfs_test.cpp
    guid_test.cpp          # task 3.1.1 — engine::Guid: text codec, ordering, hash, seeded generator
    content_hash_test.cpp  # task 3.1.2 — engine::ContentHash: MurmurHash3 x64_128, text codec, ordering, incremental hasher
    cooked_mesh_test.cpp   # task 3.3.1 — the .aeromesh container v1: layout, parse, hostile input
    mesh_cook_test.cpp     # task 3.3.1 — cookMesh: grouping, layouts, interleave, bounds, caps
    cooked_texture_test.cpp # task 3.3.2 — the KTX2 subset v1: vocabulary, DFD tables, parse, hostile input
    bc_block_test.cpp       # task 3.3.2 — the two encoders against per-block byte goldens
    texture_cook_test.cpp   # task 3.3.2 — cookTexture: levels, polyphase filter, gamma, caps
    cooked_skeleton_test.cpp # task 3.5.1 — the .aeroskel container v1: layout, parse, hostile input
    skeleton_cook_test.cpp   # task 3.5.1 — cookSkeleton: canonical order, refusals, byte-exactness
    cooked_animation_test.cpp # task 3.5.2 — the .aeroanim container v1: layout, parse, hostile input
    animation_cook_test.cpp   # task 3.5.2 — cookAnimation: canonical order, refusals, byte-exactness
    cooked_audio_test.cpp     # task 3.7.1 — the .aerowave container v1: layout, parse, hostile input
    audio_cook_test.cpp       # task 3.7.1 — cookAudio: refusals, byte-exactness, the ffmpeg anchor
    cooked_script_test.cpp    # task 4.3.2 — the .aeroscript container v1: layout, parse, hostile input
    audio_clip_test.cpp       # task 3.7.1 — engine::audio::AudioClip + loadAudioClip through the VFS
    audio_spatial_test.cpp    # task 3.7.2 — the pure rolloff + constant-power pan (SP1-SP14)
    audio_mixer_test.cpp      # task 3.7.2 — the realtime mixer: pool, cursor, ramps, clamp (MX1-MX22)
    audio_system_test.cpp     # task 3.7.2 — AudioSystem: rings, slots, back-pressure, stats (SY1-SY20)
    scene_audio_test.cpp      # task 3.7.2 — the World -> audio bridge: view, reconcile, latches (SA1-SA18)
    script_vm_test.cpp        # task 4.1.1 — the quickjs-ng VM: lifecycle, limits, the trapping matrix
    script_bytecode_format_test.cpp # task 4.3.2 — the bytecode head, the rename, the headroom rule (BY1-BY7)
    script_bytecode_test.cpp  # task 4.3.2 — the bytecode cook and the loader's container branch (BY8-BY37)
    script_module_test.cpp    # task 4.1.2 — ES modules through the VFS: the grammar, the cache, the statuses (ML1-ML51)
    script_binding_test.cpp   # task 4.2.1 — the binding runtime over a fixture table (BN1–BN5, BN7–BN36, BN53-BN55)
    script_declarations_test.cpp # task 4.2.2 -- the declarations against a live VM (DT1-DT7, DT22-DT25)
    script_reload_test.cpp # task 4.3.3 -- script classes, instances and hot reload (HR1-HR32)
    script_source_map_test.cpp # task 4.3.4 -- source maps: the pure core and the VM's mapped errors (SR1-SR30)
    script_attach_test.cpp # task 4.4.1 -- engine.Script and the instances the VM attaches to entities (VM66-VM87)
    script_input_test.cpp # task 4.4.3 -- engine.input: the name tables, the binding and the functions (SI1-SI17)
    script_system_test.cpp # task 4.4.1 -- ScriptSystem: the lifecycle over one World (LC1-LC25, LC27, LC31-LC38, LC40-LC49, LC51-LC53)
    script_world_test.cpp # task 4.4.2 -- the entity table, the world functions and the destroy queue (WA1-WA28)
    script_prefab_test.cpp # task 4.4.4 -- spawn(asset, ...): the forms, the refusals and the cache (PR1-PR28)
    script_math_test.cpp # task 4.4.2 -- the Vec3 and Quat helpers (VX1-VX15)
    platform_test.cpp
    platform_event_test.cpp
    input_pump_test.cpp   # task 4.4.3 -- virtual gamepads and synthetic events through a real Context (GP12-GP22, GP24-GP26, SI18)
    input_test.cpp        # task 0.3.2 — black-box InputState (no SDL)
    gamepad_input_test.cpp # task 4.4.3 -- the gamepad fold and the stick deadzone (GP1-GP11, GP23)
    audio_device_test.cpp # task 0.3.3 — black-box AudioDevice, null backend (no hardware)
    rhi_types_test.cpp    # task 0.4.1 — handle/desc/flag vocabulary (compile-time heavy, no GPU)
    rhi_format_test.cpp   # task 0.4.1 — format classification/size/toString (no GPU)
    rhi_device_test.cpp   # task 0.4.2 — tiers 0-1: lifecycle/resources/uploads/frame-flow/render-pass
    rhi_swapchain_test.cpp # task 0.4.2 — tier 2: real visible window, claim/acquire/present
    shader_loader_test.cpp       # task 0.4.4 — tier-0: parseShaderMetadata + selectArtifact (no GPU)
    rhi_shader_pipeline_test.cpp # task 0.4.4 — tier-1 (gated): load → valid pipeline on real GPU
    render_clear_test.cpp # task 0.5.1 — tier-0 config default + tier-2 clear/resize/move/leak
    render_cube_test.cpp   # task 0.5.2 — tier-0 mesh invariants + tier-2 textured-cube draw pipeline
    scene_format_test.cpp # task 1.2.3 — scene format v1: envelope/version/hierarchy + canonical round-trip
    material_format_test.cpp # task 3.4.1 — material format v1: envelope/defaults/tokens + canonical round-trip
    scene_test.cpp        # task 1.3.1 — engine::World over EnTT: entities, components, queries, registration
    scene_prefab_test.cpp # task 4.4.4 -- engine::Prefab: capture, fromWorld, instantiate (PW1-PW30)
    scene_register_test.cpp # task 4.5.1 -- World::registerComponent<T> from public headers (RG1-RG14, RG16)
    scene_clone_test.cpp  # task 4.7.2 -- World::clone, the identity-exact copy (WC1-WC8)
    transform_test.cpp    # task 1.3.2 — engine::Transform, the World-owned forest, world matrices
    camera_test.cpp       # task 1.3.3 — engine::Camera: defaults/layout/projection/view/registration
    light_test.cpp        # task 1.3.3 — engine::DirectionalLight + PointLight
    environment_test.cpp  # task E.2.1 — engine::Environment: layout, defaults, registration, selectors
    spot_light_test.cpp   # task E.2.2 — engine::SpotLight: layout, defaults, registration tenth, plain data
    scene_script_component_test.cpp # task 4.4.1 — engine::ScriptComponent: layout, nil default, registration eleventh
    animation_player_test.cpp # task 3.5.2 — engine::AnimationPlayer: layout, defaults, the clock's six steps
    scene_render_test.cpp # task 1.4.1 — buildRenderView (tier-0) + gated SceneRenderer GPU draw-smoke
    asset_bindings_test.cpp # task 3.1.5 — AssetBindingTable: sorted-vector set/find/remove, nil refusal
    scene_render_bindings_test.cpp # task 3.1.5 — buildRenderView's three emission arms + the null-table equivalence
    render_target_test.cpp # task 2.2.3 — tier-0 sizing policy + GPU-gated RenderTarget lifecycle
    render_material_test.cpp # task 3.4.1 — tier-0 generator/format invariants + GPU-gated registry & bridge
    render_skinning_test.cpp # task 3.5.1 — tier-0 pose/palette/repack invariants + GPU-gated mesh registry & skinned draw
    render_animation_test.cpp # task 3.5.2 — tier-0 clip sampler: bind, the three interpolation modes, both clamps
    render_culling_test.cpp # task 3.6.1 — tier-0 extraction/Arvo/six-plane invariants + GPU-gated cull counters
    render_shadow_test.cpp # task 3.6.2 — tier-0 fit/sphere/snap literals + GPU-gated depth pass & counters
    render_tonemap_test.cpp # task 3.6.3 — tier-0 transfer chain/packers/UV rule/shader pin + GPU-gated PostProcess
    rhi_upload_test.cpp    # task E.1.1 — tier-1 recordBufferUpload/readbackTexture + the first pixel assertions
    render_debug_draw_test.cpp # task E.1.1 — tier-0 vocabulary/batch/packers/shader pin + GPU-gated DebugDraw
    render_debug_grid_test.cpp # task E.1.2 — tier-0 cadence/continuity/lattice/cap; NO GPU, no gate
    render_environment_test.cpp # task E.2.1 — tier-0 modes/clamps/resolvers/curves/exactness; NO GPU, no gate
    render_sky_test.cpp           # task E.2.1 -- the sky's two packers (tier 0) and the pass's pixels
    render_light_falloff_test.cpp # task E.2.2 -- tier-0 window/cone oracles, totality, the spot view shape; NO GPU, no gate
    render_punctual_test.cpp      # task E.2.2 -- the falloff's HLSL pin (tier 0) and the point/spot PIXELS
    render_light_gizmo_test.cpp   # task E.2.3 -- tier-0 gizmo shapes, totality, the derived cap; NO GPU, no gate
    render_selection_outline_test.cpp # task E.1.4 — tier-0 params/packers/levels/shader pin + GPU-gated mask & outline
    scene_render_selection_test.cpp # task E.1.4 — buildSelectionMaskSet: arms, bucketing, cap, purity
)

# task 4.2.2: script_declarations_test.cpp reads the build's aero-engine.d.ts (the prelude joined with one generated
# block per built-in header) and the hand-written prelude, and compares both with a live VM's `engine` namespace. The
# artifact's path is read off the target, so nothing restates it; the dependency makes `aero_tests` alone rebuild the
# file. UNGATED: both reduced configurations build this TU, and with the tools OFF the file is the prelude alone.
get_target_property(_aero_script_declarations_file aero_script_declarations AERO_DECLARATIONS_FILE)
add_dependencies(aero_tests aero_script_declarations)
# DT1's order oracle: the header file names, comma-separated, in AERO_BUILTIN_COMPONENT_HEADERS order -- the order the
# file's `// source:` lines must follow. Empty with the tools OFF, where the file holds no generated block.
set(_aero_script_declaration_sources "")
if(AERO_REFLECT_TOOLS)
    foreach(_aero_hdr IN LISTS AERO_BUILTIN_COMPONENT_HEADERS)
        get_filename_component(_aero_hdr_name "${_aero_hdr}" NAME)
        list(APPEND _aero_script_declaration_sources "${_aero_hdr_name}")
    endforeach()
    list(JOIN _aero_script_declaration_sources "," _aero_script_declaration_sources)
endif()
target_compile_definitions(aero_tests PRIVATE
    AERO_SCRIPT_DECLARATIONS_FILE="${_aero_script_declarations_file}"
    AERO_SCRIPT_PRELUDE_FILE="${CMAKE_SOURCE_DIR}/engine/script/types/prelude.d.ts"
    AERO_SCRIPT_DECLARATION_SOURCES="${_aero_script_declaration_sources}")

# task 4.2.1 -- the generated built-in table (BN6, BN37-BN49). Tools ON only: with them OFF aero_script binds no
# component, which is the shape the configure's STATUS line announces. Task 4.4.2 -- script_transform_test.cpp
# (XF1-XF9): the helpers live on the generated engine.Transform, so it joins the same gate.
if(AERO_REFLECT_TOOLS)
    target_sources(aero_tests PRIVATE script_component_test.cpp script_transform_test.cpp)
endif()

# AC-9(i) (task 0.2.2): aero::core is linked; glm::glm deliberately IS NOT — that is intentional
# style, not a compile-time guarantee. Do not "fix" it by adding glm::glm here. (glm's ARCHIVE
# still reaches the link line via $<LINK_ONLY:> from aero_core's PRIVATE link — that is correct
# and carries no headers.)
#
# This target ALSO links doctest::doctest, which — via vcpkg's shared per-triplet include/
# directory — exports GLM's headers to every TU here regardless of what aero_core links (verified:
# a probe TU with this target's exact flags plus `#include <glm/vec3.hpp>` compiles clean). So a
# public math header pulling GLM in would NOT necessarily fail to compile here — this target does
# NOT prove the compile-time boundary the way an engine-layer target linking only aero::core does
# (verified with exactly that probe). See docs/02-adrs.md's ADR-005 implementation note and risk
# R12 in docs/08-risks.md; .github/scripts/check-math-boundary.sh (task 0.2.3, run by the `lint`
# job) is the real enforcement for tests/. The sibling aero_math_boundary_probe target below (also
# 0.2.3) covers the public math headers at compile time instead.
# ${CMAKE_DL_LIBS} (libdl on Linux, empty elsewhere): vulkan_stack_pin.cpp calls dlopen/dlerror
# directly to keep the Vulkan driver stack mapped for LSan (task 0.5.2).
#
# aero::scene_internal is linked here (and ONLY here, besides its own target) because scene_test.cpp
# calls registerComponent<T>() through the internal seam — tests sit OUTSIDE the boundary rule (the
# note above, :5-9). The compile-time guard for the scene/EnTT boundary lives in the separate
# aero_scene_boundary_probe target below, which links aero::scene ALONE.
#
# task 2.2.3: aero::rhi_internal joins this line for the SAME reason aero::scene_internal is here
# (above) -- rhi_swapchain_test.cpp exercises the internal native-handle seam
# (rhi::internal::NativeDeviceAccessor::texture, incl. its refusal to hand out a WRITE-ONLY
# swapchain-acquired texture), and tests sit OUTSIDE the boundary rule. It is a header-only
# INTERFACE target carrying ONE include directory and no library, no vcpkg root and no SDL, so it
# cannot weaken any guard. The compile-time guard for rhi/SDL_GPU is aero_rhi_boundary_probe, which
# links aero::rhi ALONE and is UNTOUCHED by this line -- and engine/rhi/CMakeLists.txt:43's "NEVER
# link it into a boundary probe" is about exactly those probe targets, not this runner (§O-1).
# task 3.3.1: aero::assets joins this line for cooked_mesh_test.cpp and mesh_cook_test.cpp. aero::rhi
# is ALREADY here, which is what makes CM47's CookedVertexFormat <-> rhi::VertexFormat correspondence
# assertable in this target at all -- assets deliberately does not link rhi, and never will.
# task 4.1.1: aero::script joins for script_vm_test.cpp, and aero::script_internal (one include directory, no
# library, no vcpkg root) for its white-box allocator cases VM36-VM38 and script_module_test.cpp's tier-0 cases
# ML1-ML12 (module_graph.hpp) -- the same reason aero::rhi_internal is here. The compile-time guard for the
# quickjs boundary is aero_script_boundary_probe, which links aero::script ALONE and is untouched by this line;
# the backend itself stays LINK_ONLY behind aero::script.
target_link_libraries(aero_tests PRIVATE doctest::doctest aero::profiling aero::assets aero::audio aero::core aero::platform aero::reflect aero::render aero::rhi aero::rhi_internal aero::scene aero::scene_audio aero::scene_internal aero::scene_render aero::script aero::script_internal SDL3::SDL3 ${CMAKE_DL_LIBS})

# task 3.3.1, added by the sabotage round: cooked_mesh_test.cpp's CM50 asserts a STRUCTURAL property of
# the parser -- that nothing is reserved before the four header counts have been checked against their
# caps -- which no runtime case in this tree can see (a 274 GB reserve of virtual address space simply
# succeeds on macOS, measured with the reserves deliberately moved above the checks). It is therefore a
# comment-stripped source-text gate, the AERO_EDITOR_SRC_DIR / I73 / MS41 / AI34 shape one layer down.
# UNGATED on purpose: both reduced configurations build this TU and must run this case too.
target_compile_definitions(aero_tests PRIVATE AERO_ASSETS_SRC_DIR="${CMAKE_SOURCE_DIR}/engine/assets/src")

# task 4.1.1: script_vm_test.cpp's VM35 reads the script layer's sources as comment-stripped text to pin that
# four backend setters are never called (the AERO_ASSETS_SRC_DIR / CM50 shape above). UNGATED, like the
# definition above -- both reduced configurations build this TU and must run the case too.
target_compile_definitions(aero_tests PRIVATE AERO_SCRIPT_SRC_DIR="${CMAKE_SOURCE_DIR}/engine/script/src")

# task 4.4.3: SI1 reads aero/platform/event.hpp's enums as text to pin the engine.input name tables to them. A path, not a
# flag, like the definition above, and UNGATED for the same reason.
target_compile_definitions(aero_tests PRIVATE
    AERO_PLATFORM_INCLUDE_DIR="${CMAKE_SOURCE_DIR}/engine/platform/include")

# task 4.5.1: platform_test.cpp's BP1 compares platform::basePath() with the folder Ninja writes aero_tests into, through
# std::filesystem::equivalent, so no spelling is compared. UNGATED: it names a folder, not a feature.
target_compile_definitions(aero_tests PRIVATE AERO_TEST_BINARY_DIR="${CMAKE_CURRENT_BINARY_DIR}")

# task 4.1.2: script_module_test.cpp's ML13/ML14/ML43 mount tests/fixtures/scripts at the res:// root through a
# DirectoryBackend -- Epic 4.1's Definition of Done read off real files. A PATH, NOT A FLAG (the
# AERO_AUDIO_FIXTURES_DIR rule below): a missing fixture is a REQUIRE failure, never a silent skip. UNGATED: both
# reduced configurations build this TU and must run these cases too.
target_compile_definitions(aero_tests PRIVATE AERO_SCRIPT_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/scripts")

# task 3.7.1: audio_cook_test.cpp's AK17/AK18 read tests/fixtures/audio/tone.s16le.pcm -- ffmpeg's OWN
# decode of tone.wav, raw interleaved s16 LE with no container, committed so no lane ever needs ffmpeg.
# It is the cook half of the external anchor (docs/09 section 14): the artifact's sample region must be
# byte-identical to bytes libavcodec produced and nothing of ours did.
# A PATH, NOT A FLAG -- the AERO_PROJECT_FIXTURES_DIR / AERO_MATERIAL_FIXTURES_DIR rule: a missing
# fixture is a REQUIRE failure rather than a silent skip. UNGATED, like AERO_ASSETS_SRC_DIR above:
# both reduced configurations build this TU and must run these cases too.
# audio_clip_test.cpp's AC13 reaches the SAME directory for tone.aerowave -- the loader golden,
# cooked once by the real aero_cooker binary and frozen -- so one definition serves both TUs.
target_compile_definitions(aero_tests PRIVATE AERO_AUDIO_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/audio")

# task 3.5.1, added by the code-review round: the SOURCE tree's shader directory, for
# render_skinning_test.cpp's JP14 -- the comment-stripped source-text pin tying
# scene_skinned.vert.hlsl's own 85 and 255 to render::MAX_SKINNING_JOINTS. Nothing else can: the
# constant is duplicated across a C++ header and an HLSL file that never see each other's tokens, and
# every mismatched variant compiles, links, submits and draws (Vulkan clamps its descriptor range to
# 4096 and shows uniform-ring residue past joint 85; D3D12 and Metal freeze those vertices instead).
# DISTINCT FROM AERO_SHADERS_DIR at :123, which points at the BUILD output (the compiled artifacts a
# loader reads) -- this one points at the SOURCE (the HLSL text). Do not merge or reuse them.
# UNGATED on purpose, like AERO_ASSETS_SRC_DIR above: the HLSL source exists in the source tree
# whether or not AERO_SHADER_TOOLS built it, and both reduced configurations must run this case.
# task 3.6.3: render_tonemap_test.cpp's TM29 is the SECOND consumer, pinning tonemap.frag.hlsl's five
# ACES constants, five OETF constants, curve-arm order and literal alpha, plus fullscreen.vert.hlsl's
# NDC formula, against engine/render/tonemap.hpp. Same reasoning, same absence of any other witness.
target_compile_definitions(aero_tests PRIVATE AERO_SHADERS_SRC_DIR="${CMAKE_SOURCE_DIR}/shaders")

# Task 0.4.4: the shader-loading tests need the compiled artifacts (aero_add_shaders -> aero_shaders,
# in build/<preset>/shaders). aero_shaders exists ONLY when AERO_SHADER_TOOLS is ON (cmake/shaders.cmake),
# and tests/ is add_subdirectory'd AFTER shaders/ (root CMakeLists.txt), so the target is in scope here.
# INVARIANT: AERO_SHADERS_DIR must always equal aero_add_shaders' OUTPUT_DIR (default
# ${CMAKE_BINARY_DIR}/shaders, used unchanged by shaders/CMakeLists.txt) -- move both together.
if(AERO_SHADER_TOOLS)
    add_dependencies(aero_tests aero_shaders)  # artifacts built before ctest runs
    target_compile_definitions(aero_tests PRIVATE
        AERO_SHADER_TOOLS_ENABLED=1
        AERO_SHADERS_DIR="${CMAKE_BINARY_DIR}/shaders")  # MUST match aero_add_shaders' default OUTPUT_DIR (F9)
endif()

# Single ctest entry; doctest prints per-TEST_CASE detail on failure. Per-case
# registration (doctest_discover_tests) can be adopted later without churn.
add_test(NAME aero_tests COMMAND aero_tests)

# ---------------------------------------------------------------------------------------------
# task 2.1.1 — the editor's ImGui host smoke test. Standalone, gated at RUNTIME by AERO_REQUIRE_GPU
# (rhi_test_support.hpp). NOT inside if(AERO_REFLECT_TOOLS)/if(AERO_SHADER_TOOLS): the editor depends
# on neither (AC-9). ImGui-free at source — drives editor_core's engine-typed API; imgui/SDL3 reach it
# only transitively through editor_core's PRIVATE static archive. vulkan_stack_pin.cpp + ${CMAKE_DL_LIBS}
# give the lavapipe LSan pin on the Linux Debug lane (F9), like every GPU-drawing test.
add_executable(aero_editor_imgui_test
    editor/imgui_layer_test.cpp
    # task E.2.4 -- the preview/viewport byte-identity A/B (PX), GPU-gated. It is HERE because this is
    # the ONE editor test target that links aero::scene_render, which side B needs for
    # SceneRenderer::create and the two resolvers (the SL1-SL10 precedent below).
    editor/material_preview_parity_test.cpp
    vulkan_stack_pin.cpp)
# task 3.1.5 (SL1-SL10): aero::scene_render joins the link line so this TU can include
# editor/src/scene_asset_loader.hpp, whose ModelLoadResult names scene_render::MeshBinding. The ARCHIVE
# was already here -- aero::scene_render is PRIVATE on aero_editor_core, which on a STATIC library
# propagates as $<LINK_ONLY:...> -- so what this entry actually adds is engine/scene_render/include on
# the compile line. NOT a boundary probe (R12's one-aero::-entry rule governs those, and this target
# already links five), and the aero_tests precedent at :94 is the same entry for the same reason.
target_link_libraries(aero_editor_imgui_test PRIVATE
    doctest::doctest aero::editor_core aero::rhi aero::platform aero::core aero::scene_render ${CMAKE_DL_LIBS})
target_include_directories(aero_editor_imgui_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})  # tests/ for rhi_test_support.hpp
# task E.3.4: /bigobj, and it is a SIZE limit rather than a portability defect. A COFF object file
# carries at most 65 279 sections; imgui_layer_test.cpp is one 15 901-line TU holding 215 TEST_CASEs,
# and MSVC emits a COMDAT section per inline function and per template instantiation, so Release --
# which instantiates more, not fewer -- crossed the limit at E.3.4 with `fatal error C1128`. The Debug
# lane was still under it, which is why this surfaced on ONE of the six preset/lane combinations and on
# no local build: clang and GCC have no equivalent cap, so nothing outside MSVC can see it coming.
#
# Scoped to this ONE target deliberately. The cap is PER OBJECT FILE, and this is the only TU in the
# tree anywhere near it -- aero_editor_shell_test carries more cases but spreads them over forty-odd
# TUs, and the next largest single file is under a third of this one. A project-wide /bigobj would hide
# the next TU to approach the limit rather than surface it. Widen it when a second target actually
# fails, never pre-emptively.
if(MSVC)
    target_compile_options(aero_editor_imgui_test PRIVATE /bigobj)
endif()
# code-review finding 4 (I30): the panel's own Refresh-button flag cannot be driven through a real
# frame here (this target is ImGui-free at source and cannot synthesize a widget click -- the
# AC-27/FileDialogHost precedent, the same reason PU1 in project_test.cpp reads project_ui.cpp's own
# source text). I30 reads editor_app.cpp's own source text the identical way -- the
# AERO_PROJECT_FIXTURES_DIR/AERO_EDITOR_SRC_DIR precedent, extended to this target for the first time.
# task 3.2.4 (F13/R9): the same CI-safe stand-in tool the shell target already gets, for I72 and I76 --
# see the definition site further down for the value, the TO_CMAKE_PATH normalisation and why the plan's
# "shell target only" wording is deviated from.
file(TO_CMAKE_PATH "${CMAKE_COMMAND}" AERO_IMGUI_TEST_CMAKE_COMMAND_VALUE)
# task 4.3.1: the esbuild the configure fetched (cmake/esbuild.cmake); tests run THIS cached binary, never the copy
# beside aero_editor. TO_CMAKE_PATH for the same Windows-literal reason. Shared with aero_editor_shell_test below.
file(TO_CMAKE_PATH "${AERO_ESBUILD_EXECUTABLE}" AERO_TEST_ESBUILD_VALUE)
# task E.2.1: the editor's PUBLIC header root, beside the src root this target has read since I30.
# I127(b) sweeps BOTH -- "no file under editor/ names SkyPass" is a claim about the whole editor, and
# a sweep over src alone would leave every public header a silent blind spot. A PATH, NOT A FLAG (the
# AERO_PROJECT_FIXTURES_DIR rule): a mistyped root is a REQUIRE failure on a non-empty scanned set
# rather than a vacuous pass.
target_compile_definitions(aero_editor_imgui_test PRIVATE
    AERO_EDITOR_SRC_DIR="${CMAKE_SOURCE_DIR}/editor/src"
    AERO_EDITOR_INCLUDE_DIR="${CMAKE_SOURCE_DIR}/editor/include"
    AERO_TEST_CMAKE_COMMAND="${AERO_IMGUI_TEST_CMAKE_COMMAND_VALUE}"
    AERO_TEST_ESBUILD="${AERO_TEST_ESBUILD_VALUE}"
    # task F.1.1 (I435): the Phase F gate project, a PATH like the two above -- a missing directory is a REQUIRE
    # failure on the copy, never a silent skip.
    AERO_PHASEF_PROJECT_DIR="${CMAKE_SOURCE_DIR}/samples/phase-F-workflow/project")

# task 3.4.2 (AC-32): the five preview cases (I88-I92) must assert a DIFFERENT contract in a build with
# no cooked shaders. MaterialPreview latches Unavailable in its CONSTRUCTOR there, so the preview is
# permanently absent while targeting, editing, validation, Apply/Revert and creation must work
# identically -- and that "identically" is the claim worth testing, so both arms ASSERT and neither
# skips. This is the aero_tests shape at :104-109 applied to this target; it cannot live inside that
# block, because aero_editor_imgui_test is not defined until :121. AERO_EDITOR_SHADERS itself is
# PRIVATE to aero_editor_core (editor/CMakeLists.txt), so no test TU can see it -- this definition is
# how the arm is selected here. No add_dependencies(aero_shaders) is needed: aero_editor_core already
# carries it.
#
# task 3.1.5: AERO_SHADERS_DIR joins it, because the SL* loader cases DO load a shader themselves --
# SceneAssetLoader takes a render::ForwardRenderer per call, and building one needs the cooked
# scene.{vert,frag} the same way scene_render_bindings_test.cpp's own tier-1 block does. INVARIANT: it
# must equal aero_add_shaders' OUTPUT_DIR, exactly as the aero_tests definition at :125 records.
if(AERO_SHADER_TOOLS)
    target_compile_definitions(aero_editor_imgui_test PRIVATE
        AERO_SHADER_TOOLS_ENABLED=1
        AERO_SHADERS_DIR="${CMAKE_BINARY_DIR}/shaders")
endif()

# task 3.1.5 (DP6): the SAME shape, for the OTHER gate. A material drop assigns through
# SetFieldCommand, which rides the reflection seam -- so with -DAERO_REFLECT_TOOLS=OFF there is no
# generated entt::meta and the assignment cannot land, while every refusal arm (DP5/DP7) must behave
# identically. Both arms ASSERT and neither skips, for the reason recorded above at :163-167.
# This target is deliberately NOT inside an if(AERO_REFLECT_TOOLS) block -- the editor is built in
# every configuration -- so the arm has to be selected by a definition, exactly like the shader one.
if(AERO_REFLECT_TOOLS)
    target_compile_definitions(aero_editor_imgui_test PRIVATE AERO_REFLECT_TOOLS_ENABLED=1)
endif()

add_test(NAME aero_editor_imgui_test COMMAND aero_editor_imgui_test)

# ---------------------------------------------------------------------------------------------
# task 2.1.3 — the editor shell's tier-0 tests: panel registry, pacing policy, panel defaults. NO
# GPU, no window, no ImGui context — so it is NOT gated by AERO_REQUIRE_GPU and needs neither
# vulkan_stack_pin.cpp nor ${CMAKE_DL_LIBS} (nothing here loads Vulkan). Like aero_editor_imgui_test
# above, it lives OUTSIDE every AERO_*_TOOLS gate: the editor depends on neither codegen nor shaders.
#
# THIS IS NOT A BOUNDARY PROBE, AND MUST NEVER BE MISTAKEN FOR ONE. The TU never includes an ImGui
# header — that is hygiene (2.1.3 D9), not enforcement: this target links doctest::doctest, which
# puts vcpkg's shared per-triplet include/ root on the compile line, and imgui.h lives FLAT in it,
# so a leaked <imgui.h> in a public editor header WOULD still compile here (risk R12, docs/08 — the
# same limitation documented for GLM and aero_tests at :51-59 above; verified by seeding exactly
# that during 2.1.3 and reverting). The "public editor headers stay ImGui-free" rule is held by
# review and by FILE PLACEMENT (every ImGui entry point lives in editor/src/, not editor/include/).
# 2.1.3's D12 was re-examined against this fact and DELIBERATELY RE-AFFIRMED: no editor-side probe
# target ships, because project rule #3 governs the ENGINE's public API and the editor is on its far
# side by design. Do not "fix" this by adding link libraries here or a probe target elsewhere.
#
# task 2.2.1: this target gains editor/hierarchy_test.cpp, plus aero::scene and aero::scene_internal
# on its link line. aero::scene_internal is here for the SAME reason aero_tests links it (:63-66):
# hierarchy_test.cpp registers a TEST-LOCAL component through
# engine::scene::internal::registerComponent<T> to prove duplicate is generic over the registration
# table (AC-13/E12) -- a component no line of editor code has ever heard of. Tests sit OUTSIDE the
# boundary rule; the compile-time guard for scene/EnTT is aero_scene_boundary_probe, which links
# aero::scene ALONE and is untouched by this line. The target stays TIER-0: aero_scene_internal is a
# header-only INTERFACE target and nothing here builds a GPU, a window or an ImGui context (AC-19).
#
# task 2.2.4: this target gains editor/project_files_test.cpp -- tier-0 still holds, and
# std::filesystem needs no link library (the engine/core precedent), so the link line is unchanged.
#
# task 2.2.5: console_model_test.cpp runs std::thread (the LogSink concurrency and R14 stress arms).
# This target links no threading library today, and the tree's ONLY other find_package(Threads) sits
# inside engine/platform/CMakeLists.txt's elseif(UNIX) branch -- so on macOS and Windows there is no
# Threads::Threads anywhere to propagate. Relying on $<LINK_ONLY:> through two static archives is the
# kind of thing that is green on macOS and red on one CI lane. One explicit link removes the question.
# This target is NOT a boundary probe, so R12's "exactly one aero:: entry" rule does not apply to it.
#
# task 2.3.1 joins this target with editor/editor_camera_test.cpp (the gesture matrix in step 2, then
# the EditorCamera model in step 4) and, in step 3, editor/scene_bounds_test.cpp. The target stays
# TIER-0: no GPU, no window, no ImGui context, so it must pass identically with AERO_REQUIRE_GPU unset
# and set. target_link_libraries below is UNCHANGED (AC-22) -- the new TUs need only
# aero::core/aero::scene/aero::scene_internal, all already on this line.
#
# task 2.3.2 joins this target with editor/picking_test.cpp (step 1: the screen mapping, the basis ray
# and the local-box slab test; step 2: the world pick walk and the click-decision table) and, in
# step 3, editor/selection_overlay_test.cpp. The target stays TIER-0: no GPU, no window, no ImGui
# context, so it must pass identically with AERO_REQUIRE_GPU unset and set. target_link_libraries
# below is UNCHANGED (AC-21) and no add_test is registered (ctest -N stays 94/5, AC-22).
#
# task 2.3.3 joins this target with editor/gizmo_test.cpp (step 2: the tool-state model; step 3: the
# geometry and the write pipeline) and, in step 4, editor/transform_ops_test.cpp. The target stays
# TIER-0: no GPU, no window, no ImGui context, so it must pass identically with AERO_REQUIRE_GPU
# unset and set. NEITHER new TU includes <ImGuizmo.h> -- the pure layer names no ImGuizmo type, which
# is exactly what makes this whole task tier-0 testable. target_link_libraries below is UNCHANGED
# (AC-20) and no add_test is registered (ctest -N stays 94/5).
#
# task 2.4.1 joins this target with editor/command_stack_test.cpp (step 1: the Command interface and the
# stack's five algorithms) and, in step 2, editor/transform_command_test.cpp. The target stays TIER-0: no
# GPU, no window, no ImGui context, so it must pass identically with AERO_REQUIRE_GPU unset and set.
# Neither new TU names an ImGui, ImGuizmo or entt type -- the whole command model is pure, which is what
# makes it tier-0 testable at all. The link line below is UNCHANGED (AC-23) and no new ctest entry is
# registered (ctest -N stays 94/5/18, AC-25).
#
# task 2.4.2 joins this target with editor/scene_snapshot_test.cpp (step 4: the detached-subtree payload
# and its two-phase restore) and, in steps 5-6, editor/structural_commands_test.cpp. Both stay TIER-0: no
# GPU, no window, no ImGui context, so they must pass identically with AERO_REQUIRE_GPU unset and set --
# and, crucially, they need NO REFLECTION (component_ops' addComponent/removeComponent and the whole
# snapshot facility are meta-free), which is what makes AC-8's "structural undo works with
# -DAERO_REFLECT_TOOLS=OFF" a tested fact rather than a claim. No new ctest entry is registered (the
# link line below is unchanged; ctest -N stays 94/5/18).
#
# task 2.5.1 joins this target with editor/scene_session_test.cpp (steps 1-2: the document model, the
# pure guard state machine, THE scene swap and the atomic file I/O; step 5: the whole file-flow
# transition table, driven with a NULL dialog channel) and, in steps 3 and 5, the CONDITIONAL
# editor/scene_io_test.cpp below. scene_session_test.cpp is UNGATED and must build and pass in both
# tools-OFF configurations -- that is AC-6/E21's proof and the reason the two TUs are split. Both stay
# TIER-0: no GPU, no window, no ImGui context, so they must pass identically with AERO_REQUIRE_GPU
# unset and set. The link line below is unchanged and no new ctest entry is registered (ctest -N stays
# 94/5/18, AC-35).
#
# task 2.6.1 joins this target with editor/project_test.cpp -- the project format, its validators,
# the filesystem half, the flow, and the three golden fixtures. UNCONDITIONAL, unlike
# scene_io_test.cpp and scene_golden_test.cpp below: the project flow reads and writes no scene, so
# it needs no serialization at all (spec D4/AC-35). It must be PRESENT in the reflect-OFF build, not
# skipped -- prove it with --list-test-cases. Tier-0: no GPU, no window, no ImGui context. The link
# line is UNCHANGED and no new ctest entry is registered (ctest -N stays 94/5/18, AC-39).
#
# task 2.6.2 joins this target with editor/project_settings_test.cpp -- the settings panel's pure
# model. UNCONDITIONAL, for the same reason project_test.cpp is: project_settings.hpp depends on
# project.hpp and nothing else, so it inherits that header's gate-free property (spec D4/AC-14). It
# must be PRESENT in the reflect-OFF build, not skipped -- prove it with --list-test-cases. Tier-0:
# no GPU, no window, no ImGui context. The link line is UNCHANGED and no new ctest entry is
# registered (ctest -N stays 95/6/19, AC-33).
find_package(Threads REQUIRED)
# task 3.1.1 joins this target with editor/asset_meta_test.cpp (the .meta v1 format + the pure
# planner, cases AM1-AM27/AP1-AP14/AG1-AG5) and, in Step 3, editor/asset_database_test.cpp (the walk,
# cases AD1-AD30 + AG6). UNCONDITIONAL, for the same reason project_test.cpp/project_settings_test.cpp
# are: neither TU depends on reflection, so both inherit that gate-free property (D4/AC-17/INV-P5).
# Both must be PRESENT in the reflect-OFF build, not skipped -- prove it with --list-test-cases.
# Tier-0: no GPU, no window, no ImGui context. The link line is UNCHANGED and no new ctest entry is
# registered (ctest -N stays 95/6/19, AC-46).
#
# task 3.1.2 joins this target with editor/text_file_test.cpp -- text_file.cpp's three PRE-EXISTING
# primitives (readTextFile/writeTextFileAtomic/fileExists) have never had a TU of their own (plan A1);
# this is the honest home for them AND for the two new streaming primitives this task ships
# (hashFileContents/ensureDirectory). UNCONDITIONAL, for the same reason project_test.cpp is:
# text_file.hpp depends on neither reflection nor entt, so it must be PRESENT in the reflect-OFF
# build, not skipped -- prove it with --list-test-cases. Tier-0: no GPU, no window, no ImGui context.
# The link line is UNCHANGED and no new ctest entry is registered.
#
# task 3.1.2, Step 4 joins this target with editor/asset_cache_test.cpp -- the import cache index v1
# format (parseAssetCache/writeAssetCacheText/importChangeLabel/AssetCacheIndex::find, cases
# IC1-IC34/IG1-IG5). UNCONDITIONAL, for the same reason asset_meta_test.cpp is (D4/AC-17/INV-P5):
# asset_cache.hpp depends on nothing but content_hash.hpp/guid.hpp, so it must be PRESENT in the
# reflect-OFF build, not skipped -- prove it with --list-test-cases, which must show a DIFFERENT
# total in the two reduced configurations than it did before this step, not the same one twice.
# Tier-0. The link line is UNCHANGED and no new ctest entry is registered (ctest -N stays 95/6/19).
#
# task 3.1.3 joins this target with editor/asset_view_test.cpp (Step 1: kinds/icons/filter/search/grid
# math, cases AV1-AV42), editor/thumbnail_cache_test.cpp (Step 4: the ledger/budget/LRU/resampler,
# cases TC1-TC38) and editor/asset_actions_test.cpp (Step 9: the orphan-delete planner + action,
# cases AA1-AA22) -- all three UNCONDITIONAL, for the identical reason asset_meta_test.cpp is: none
# depends on reflection or entt, so all three must be PRESENT in both reduced configurations, not
# skipped -- prove it with --list-test-cases. Tier-0. The link line is UNCHANGED and no new ctest
# entry is registered (ctest -N stays 95/6/19, §V1).
#
# task 3.1.4 joins this target with editor/asset_watcher_test.cpp (Step 2: the pure snapshot algebra
# -- find/isSettled/diffSnapshots/applyChanges; Step 3: the AssetWatcher class itself, against a real
# scratch TempDir with an INJECTED clock -- cases AW1-AW46). UNCONDITIONAL, for the identical reason
# asset_meta_test.cpp is (D4/AC-17/INV-P5): asset_watcher.hpp depends only on asset_meta.hpp and
# project_files.hpp, neither of which needs reflection, so it must be PRESENT in both reduced
# configurations, not skipped -- prove it with --list-test-cases, which must show a DIFFERENT total in
# the two reduced configurations than it did before this step, not the same one twice. Tier-0: no GPU,
# no window, no ImGui context, and NO TEST SLEEPS. The link line is UNCHANGED and no new ctest entry
# is registered (ctest -N stays 95/6/19).
#
# task 3.2.1 joins this target with editor/model_import_test.cpp (Step 2 onward: the canonical model,
# the pure URI policy -- classifyUri/normalizeRelativePath/isImportableModelName -- and the glTF
# backend, cases MI1-MI93 plus MI40b) and, from Step 9, editor/model_import_session_test.cpp.
# UNCONDITIONAL, for the identical reason asset_meta_test.cpp is: model_import.hpp depends only on
# aero/core/{guid,math}.hpp, aero/editor/import_settings.hpp and aero/editor/scene_bounds.hpp -- the
# last of those reaches aero::scene, which is a PUBLIC, UNGATED dependency of aero_editor_core (only
# engine/scene_serialize is gated on AERO_REFLECT_TOOLS) -- so it must be PRESENT in both reduced
# configurations, not skipped -- prove it with --list-test-cases. Tier-0: no GPU, no window, no ImGui
# context, no sleeps, and no disk on the critical path -- every importer case is driven from a string
# literal or a committed text fixture reached through AERO_ASSET_FIXTURES_DIR, which is ALREADY
# defined on this target. The link line is UNCHANGED and no new ctest entry is registered (ctest -N
# stays 95/6/19), and NEITHER TU NAMES fastgltf.
#
# task 3.2.2 joins this target with ONE new TU. UNCONDITIONAL, for the identical reason
# model_import_test.cpp is: model_import.hpp depends only on aero/core/{guid,math}.hpp,
# aero/editor/import_settings.hpp and aero/editor/scene_bounds.hpp; the last reaches aero::scene, a
# PUBLIC, UNGATED dependency of aero_editor_core (only engine/scene_serialize is gated on
# AERO_REFLECT_TOOLS). This TU must therefore be PRESENT in BOTH reduced configurations, not skipped --
# prove it with --list-test-cases, which must show the SAME total in the two and FI1 present in both
# (AC-68). Tier-0: no GPU, no window, no ImGui context, no sleeps, and no disk on the critical path --
# every case is driven from an ASCII-FBX STRING LITERAL. The one binary fixture is reached through
# AERO_ASSET_FIXTURES_DIR, ALREADY defined on this target. The link line is UNCHANGED, no new ctest
# entry is registered (ctest -N stays 95/6/19), and THIS TU NAMES NO ufbx TYPE -- it drives importFbx
# through the public importModel() only.
#
# task 3.2.5 joins this target with ONE new TU. UNCONDITIONAL, for the identical reason
# model_import_test.cpp / fbx_import_test.cpp / obj_import_test.cpp are: model_import.hpp depends only
# on aero/core/{guid,math}.hpp, aero/editor/import_settings.hpp and aero/editor/scene_bounds.hpp; the
# last reaches aero::scene, a PUBLIC, UNGATED dependency of aero_editor_core (only
# engine/scene_serialize is gated on AERO_REFLECT_TOOLS). This TU must therefore be PRESENT in BOTH
# reduced configurations, not skipped -- prove it with --list-test-cases, which must show the SAME
# total in the two and AI1 present in both (AC-66). Tier-0: no GPU, no window, no ImGui context, no
# sleeps, and no disk on the critical path -- nearly every case is a raw ASCII string literal, and the
# binary .ply/.stl fixtures are BUILT BYTE-BY-BYTE IN THE TEST, which is what makes the
# "byte-identical twin" assertions possible at all. The three committed fixtures are reached through
# AERO_ASSET_FIXTURES_DIR, ALREADY defined on this target, and the source-text cases read
# AERO_EDITOR_SRC_DIR, ALSO already defined on it (no second definition is added -- that would be a
# drift surface). The link line is UNCHANGED, no new ctest entry is registered (ctest -N stays
# 95/6/19), and THIS TU NAMES NO Assimp TYPE -- it drives the backend only indirectly, through the
# PUBLIC importModel().
# task 3.3.1 joins this target with ONE new TU, editor/mesh_cook_source_test.cpp. UNCONDITIONAL, for
# the identical reason model_import_test.cpp is: mesh_cook_source.hpp depends only on
# aero/editor/model_import.hpp and aero/assets/mesh_cook.hpp, and aero::assets is a PUBLIC, UNGATED
# dependency of aero_editor_core (only engine/scene_serialize is gated on AERO_REFLECT_TOOLS). This TU
# must therefore be PRESENT in BOTH reduced configurations, not skipped -- prove it with
# --list-test-cases, which must show the SAME total in the two and MK1 present in both. Tier-0: no GPU,
# no window, no ImGui context, no sleeps. Its fixtures reach it through AERO_ASSET_FIXTURES_DIR, ALREADY
# defined on this target, and it reads tests/cooked_mesh_golden.hpp through the ${CMAKE_CURRENT_SOURCE_DIR}
# include root ALREADY set below -- ONE GOLDEN, TWO BINARIES. NO LINK-LINE CHANGE: aero::assets arrives
# transitively and PUBLICly through aero::editor_core, and no new ctest entry is registered here.
# task 3.3.2 joins it with ONE more, editor/texture_cook_source_test.cpp, on exactly the same terms:
# UNCONDITIONAL, tier-0, no link-line change, no new ctest entry, and reachable in BOTH reduced
# configurations -- prove it with --list-test-cases, which must show TK1 in both. It reads the two
# committed PNG fixtures through AERO_ASSET_FIXTURES_DIR and texture_cook_source.cpp's own source text
# through AERO_EDITOR_SRC_DIR, both ALREADY defined on this target; neither is redefined.
# task 3.4.2 joins it with editor/material_edit_test.cpp on the same terms: UNCONDITIONAL, tier-0, no
# new ctest entry, and reachable in BOTH reduced configurations -- prove it with --list-test-cases,
# which must show ME1 in both. THE LINK LINE BELOW IS STILL UNCHANGED even though the TU names
# render::MaterialParams and rhi::SamplerDesc: aero::render joined aero_editor_core's PUBLIC group at
# this task (editor/CMakeLists.txt records the four criteria), so engine/render/include arrives here
# transitively through aero::editor_core exactly as aero::assets' include root already does.
# task 3.1.5 joins it with editor/asset_drag_test.cpp, editor/instantiate_plan_test.cpp,
# editor/asset_commands_test.cpp, editor/material_from_import_test.cpp and
# editor/scene_asset_ledger_test.cpp on exactly the same terms: UNCONDITIONAL, tier-0, no link-line
# change, no new ctest entry, and reachable in BOTH reduced configurations -- prove it with
# --list-test-cases, which must show DR1, PL1, IA1, MF1 and LG1 in all three. asset_drag_test.cpp's DR17/DR18 source-text pins read AERO_EDITOR_SRC_DIR and
# instantiate_plan_test.cpp's PL12 reads the three Structure-depth fixtures through
# AERO_ASSET_FIXTURES_DIR -- both ALREADY defined on this target, neither redefined.
# task F.1.1 -- editor/pick_geometry_test.cpp, the pick-geometry pair (TR), joins this target: tier-0, ungated.
add_executable(aero_editor_shell_test editor/shell_test.cpp editor/hierarchy_test.cpp
               editor/project_files_test.cpp editor/console_model_test.cpp
               editor/editor_camera_test.cpp editor/scene_bounds_test.cpp
               editor/picking_test.cpp editor/pick_geometry_test.cpp
               editor/selection_overlay_test.cpp
               editor/gizmo_test.cpp editor/transform_ops_test.cpp
               editor/command_stack_test.cpp editor/transform_command_test.cpp
               editor/scene_snapshot_test.cpp editor/structural_commands_test.cpp
               editor/scene_session_test.cpp editor/project_test.cpp
               editor/project_settings_test.cpp
               editor/asset_meta_test.cpp editor/asset_database_test.cpp
               editor/text_file_test.cpp editor/asset_cache_test.cpp
               editor/asset_view_test.cpp editor/thumbnail_cache_test.cpp
               editor/asset_actions_test.cpp editor/asset_watcher_test.cpp
               editor/model_import_test.cpp editor/model_import_session_test.cpp
               editor/fbx_import_test.cpp editor/obj_import_test.cpp
               editor/blender_tool_test.cpp editor/blender_service_test.cpp
               editor/assimp_import_test.cpp
               editor/mesh_cook_source_test.cpp
               editor/texture_cook_source_test.cpp
               editor/material_edit_test.cpp
               editor/skeleton_cook_source_test.cpp
               editor/animation_cook_source_test.cpp
               editor/asset_drag_test.cpp
               editor/prefab_asset_test.cpp    # task 4.4.4 -- the prefab command, the text bridge and the save (PE1-PE19)
               editor/instantiate_plan_test.cpp
               editor/asset_commands_test.cpp
               editor/material_from_import_test.cpp
               editor/scene_asset_ledger_test.cpp
               editor/audio_decode_test.cpp
               editor/axis_palette_test.cpp    # task E.1.2 — the axis palette's two spellings
               editor/view_axis_gizmo_test.cpp    # task E.1.3 — the pure corner widget
               editor/gizmo_style_test.cpp        # task E.1.5 — the pure ImGuizmo style + size model
               editor/viewport_icons_test.cpp     # task E.2.3 — the icon vocabulary and its atlas
               editor/viewport_gizmos_test.cpp    # task E.2.3 — the icon/gizmo world walk
               editor/material_preview_rig_test.cpp   # task E.2.4 — the pure preview rig (PV)
               editor/editor_prefs_test.cpp           # task E.3.2 — the preference envelope (EP)
               editor/context_router_test.cpp         # task E.3.2 — the pure router (RT)
               editor/asset_picker_model_test.cpp     # task E.3.3 — the pure picker model (MP)
               editor/material_inspector_model_test.cpp    # task E.3.4 — the pure panel model (MR)
               editor/project_state_test.cpp              # task E.4.1 — the per-project state envelope (PJ)
               editor/scene_containment_test.cpp       # task E.4.2 — the pure containment core (CN)
               editor/material_card_test.cpp           # task E.4.5 — the pure material-card model (MB)
               editor/material_card_cache_test.cpp     # task E.4.5 — the card cache over a real scan (CC)
               editor/create_menu_test.cpp             # task E.5.2 — the pure create table (CR)
               editor/editor_theme_test.cpp            # task E.6.1 — the one theme (TH)
               editor/ui_scale_test.cpp                # task E.6.1 — the UI-scale model (US)
               editor/editor_glyphs_test.cpp           # task E.6.1 — glyphs, icons, literal policy (GL)
               editor/shortcut_hint_test.cpp           # task E.6.2 — the one chord spelling (HK)
               editor/toolbar_model_test.cpp           # task E.6.2 — the toolbar model (TB)
               editor/breadcrumb_test.cpp              # task E.6.2 — the breadcrumb (BD)
               editor/status_bar_test.cpp              # task E.6.2 — the status bar (FT)
               editor/panel_chrome_model_test.cpp      # task E.6.3 — the role map and card geometry (PC)
               editor/console_view_test.cpp            # task E.6.3 — the Console model (CS)
               editor/entity_presentation_test.cpp     # task E.6.3 — entity presentation (EK)
               editor/hierarchy_view_test.cpp          # task E.6.3 — the Hierarchy model (HY)
               editor/asset_browser_chrome_test.cpp    # task E.6.3 — the Assets model (AH)
               editor/viewport_hud_test.cpp            # task E.6.3 — the Viewport HUD model (VO)
               editor/editor_window_test.cpp           # task F.2.1 -- the editor window's resolver, minimum and tracker (WS)
               editor/viewport_options_test.cpp        # task F.2.2 -- the viewport options value and its request (VW)
               editor/project_ui_view_test.cpp         # task E.6.4 — the Welcome and New Project model (WL, NP)
               editor/script_types_test.cpp            # task 4.2.2 — the declarations and tsconfig writer (DT8+)
               editor/esbuild_tool_test.cpp            # task 4.3.1 — the pinned esbuild and its pure rules (EB)
               editor/script_transpiler_test.cpp       # task 4.3.1 — the transpile driver over a real esbuild (ST)
               editor/cpp_project_template_test.cpp    # task 4.5.2 — the C++ project template's pure render (CP)
               # task 4.7.1 — the play session's rules and the game's feed (PY, GI)
               editor/play_session_test.cpp
               # task 4.7.2 — ParkedScene and the holder pin (RS)
               editor/parked_scene_test.cpp
               # task 4.7.3 — the play record and its rules (RV)
               editor/play_recovery_test.cpp
               # task 4.7.4 — PlayScripts over a project root (SX)
               editor/play_scripts_test.cpp
               # task F.1.1 -- the Phase F gate project (FW)
               editor/workflow_sample_test.cpp
               # task F.1.3 -- the shared Delete/Duplicate path, the Viewport's key gate, the Edit items' predicate (EA)
               editor/edit_actions_test.cpp
               # task F.3.1 -- the file-drop session, verdict and words (DF)
               editor/file_drop_test.cpp)
# task 4.3.1: aero::script joins so that script_transpiler_test.cpp's ST20-ST22 evaluate the editor's own transpiled
# output in the engine's VM. Tests sit outside the boundary rule (the aero_tests precedent); aero_editor_core links
# aero::script PRIVATE since 4.7.4, and the shell test names it too because its cases call the VM directly.
target_link_libraries(aero_editor_shell_test PRIVATE
    doctest::doctest aero::editor_core aero::scene aero::scene_internal aero::core aero::script Threads::Threads)
add_test(NAME aero_editor_shell_test COMMAND aero_editor_shell_test)

# task 2.6.1: the three committed project fixtures reach the UNGATED project_test.cpp. Not optional
# and not #ifdef-guarded (2.5.2's D8 rule, reused): a missing definition is a COMPILE error and a
# missing fixture file is a REQUIRE failure. Neither can silently skip, which is the same failure
# mode as a regeneration flag. NO AERO_PROJECT_*_OUT_DIR is defined -- the project battery uses
# describeMismatch's context window (which, for a 152-byte manifest, IS the whole file) and never
# dumpActual, so nothing here writes anywhere and `ctest -j` has no collision surface at all.
target_compile_definitions(aero_editor_shell_test PRIVATE
    AERO_PROJECT_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/projects"
    # code review (BLOCKING-1): project_ui.cpp's ImGui::CloseCurrentPopup() is driven on the GPU tier
    # since task E.6.4 (I354/I355, through requestNewProjectAnswer); no tier can synthesize a widget
    # click or read g.HoveredWindow. project_test.cpp's PU1 case reads the file's OWN SOURCE TEXT for
    # the arm-local placement, which no runtime tier can see -- the same textual-grep principle the CI
    # architecture guards use, just run as a doctest case rather than a lint-job script. A path, not a
    # flag: a missing file is a REQUIRE failure, never a silent skip.
    AERO_EDITOR_SRC_DIR="${CMAKE_SOURCE_DIR}/editor/src"
    # task 3.1.1: the two committed asset-meta fixtures reach the UNGATED asset_meta_test.cpp. Same
    # rule as AERO_PROJECT_FIXTURES_DIR above (2.5.2's D8, third application): not optional, not
    # #ifdef-guarded. AG1-AG5 use describeMismatch's context window and never dumpActual, so nothing
    # here writes anywhere and `ctest -j` has no collision surface at all.
    AERO_ASSET_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/assets"
    # task 3.4.2: the seven committed .aeromat fixtures reach the UNGATED material_edit_test.cpp. Same
    # rule as the two above (2.5.2's D8, a fourth application): a PATH, not a flag -- a missing
    # definition is a COMPILE error and a missing fixture file is a REQUIRE failure, so neither can
    # silently skip. canonical.aeromat is writeMaterialText's OWN output for a fully-specified
    # document (the fixpoint anchor ME40 compares against); the four reject-*.aeromat files are the
    # hostile inputs validation row 11 re-checks by hand.
    AERO_MATERIAL_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/materials"
    # task 3.7.1: the five committed audio fixtures reach the UNGATED editor/audio_decode_test.cpp.
    # Same rule as the three definitions above (2.5.2's D8, fourth application): A PATH, NOT A FLAG --
    # a missing definition is a COMPILE error and a missing fixture file is a REQUIRE failure, so
    # neither can silently skip. AD10/AD11 are the DECODER half of the external anchor (dr_wav and
    # dr_flac against libavcodec's own decode, tone.s16le.pcm); the COOK half is aero_tests' AK17,
    # which cannot live here and vice versa -- aero_tests does not link aero::editor_core.
    AERO_AUDIO_FIXTURES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/audio"
    # task E.6.1: TH10 reads editor_theme.hpp's own text to pin its include set. A path, not a flag: a missing
    # file is a REQUIRE failure, never a silent skip.
    AERO_EDITOR_INCLUDE_DIR="${CMAKE_SOURCE_DIR}/editor/include"
    # task E.6.1: GL4 pins the icon roster against lucide/codepoints.json. A path, not a flag.
    AERO_EDITOR_FONTS_DIR="${CMAKE_SOURCE_DIR}/editor/third_party/fonts"
    # task 4.2.2: DT10 compares the editor's two embedded texts with the files they were built from. Paths, not
    # flags: the declarations are the build's own output (the target property, so nothing restates it).
    AERO_SCRIPT_DECLARATIONS_FILE="${_aero_script_declarations_file}"
    AERO_TSCONFIG_TEMPLATE_FILE="${CMAKE_SOURCE_DIR}/editor/templates/tsconfig.json.in"
    # task 4.5.2: CP8 compares the four embedded C++ project templates with their files. A path, not a flag.
    AERO_CPP_PROJECT_TEMPLATE_DIR="${CMAKE_SOURCE_DIR}/editor/templates/cpp-project"
    # task 4.7.4: SX9 and SX10 read and run the committed TypeScript demo project. A path, not a flag: a missing
    # directory is a REQUIRE failure, never a silent skip.
    AERO_PHASE4_TS_SAMPLE_DIR="${CMAKE_SOURCE_DIR}/samples/phase-4-scripting/ts"
    # task F.1.1: FW1-FW6 read the committed Phase F gate project (the project, and the sample around it with its
    # drag-in folder). Paths, not flags: a missing directory is a REQUIRE failure, never a silent skip.
    AERO_PHASEF_PROJECT_DIR="${CMAKE_SOURCE_DIR}/samples/phase-F-workflow/project"
    AERO_PHASEF_SAMPLE_DIR="${CMAKE_SOURCE_DIR}/samples/phase-F-workflow")

# task 3.2.4 (F13): a real subprocess the process layer can spawn on every CI lane, with NO Blender
# installed. `cmake -E true|false|sleep|echo|cat|touch|copy_directory` covers start, non-blocking poll,
# exit 0, non-zero exit, timeout+kill, working directory, stdout AND stderr redirection, and a
# successful "export" that produces a real GLB the importer then consumes end to end.
# TO_CMAKE_PATH normalizes separators so the value is a legal C++ string literal on Windows too --
# the value may legitimately contain spaces ("C:/Program Files/CMake/bin/cmake.exe"), which is exactly
# what AC-12 asserts SDL quotes for us and we must not quote ourselves. A backslash reaching a C++
# string literal is a compile error at best and a wrong path at worst, and it would be WINDOWS-ONLY,
# i.e. invisible to every local run -- the exact shape of the defect CI caught in each of the last
# three tasks (R9).
file(TO_CMAKE_PATH "${CMAKE_COMMAND}" AERO_TEST_CMAKE_COMMAND_VALUE)
target_compile_definitions(aero_editor_shell_test PRIVATE
    AERO_TEST_CMAKE_COMMAND="${AERO_TEST_CMAKE_COMMAND_VALUE}")
# task 4.3.1: the cached esbuild the shell test runs (AERO_TEST_ESBUILD_VALUE is set beside the imgui target's).
target_compile_definitions(aero_editor_shell_test PRIVATE
    AERO_TEST_ESBUILD="${AERO_TEST_ESBUILD_VALUE}"
    AERO_TEST_ESBUILD_VERSION="${AERO_ESBUILD_VERSION}")
# DEVIATION from the plan's own §D-1 text ("aero_editor_shell_test only"), logged: task 3.2.4's step 8
# needs the same stand-in tool on the GPU tier. I72 drives a REAL conversion to ConversionFailed and
# I76 proves the tool-preferences write lands at the CONFIGURED path -- both need a program that
# actually exists on every lane, and `cmake` is the only one this project can name portably. The
# definition is the SAME value, computed once above; nothing else about either target changes.
# MOVED OUT of the if(AERO_REFLECT_TOOLS) block below, where task 2.5.2 put it: project_test.cpp is
# UNGATED and includes tests/scene_golden_support.hpp, so this include root must exist in EVERY
# configuration. The aero_editor_imgui_test precedent is at :106.
target_include_directories(aero_editor_shell_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

# task 2.5.1, step 3: the round-trip cases need the engine's generated component serializers, which
# do not EXIST with the tool off (F9). The TARGET stays ungated -- only this ONE TU is conditional --
# so the reflect-OFF configuration still builds and runs every serialization-free case in
# scene_session_test.cpp above. This TU names no serialization type directly: everything it calls
# lives in aero_editor_core, so the link line and the include directories above are both unchanged,
# and no new ctest entry is registered (ctest -N stays 94/5/18, AC-35).
if(AERO_REFLECT_TOOLS)
    target_sources(aero_editor_shell_test PRIVATE editor/scene_io_test.cpp)
    # task 2.5.2: the EDITOR half of the golden battery -- the same three fixtures driven through
    # 2.5.1's real openSceneFile/saveSceneFile disk path. Same gate as scene_io_test.cpp above and for
    # the same reason (2.5.1 F9): the generated component serializers do not EXIST with the tool off,
    # so this TU is ABSENT from that build rather than skipped -- prove it with --list-test-cases,
    # which must read 280 there and 304 here, not 304 in both.
    #
    # Like scene_io_test.cpp this TU names no engine serialization type directly: every symbol it
    # calls lives in aero_editor_core. So the LINK LINE above is unchanged; the only additions are the
    # two fixture-locating definitions and the tests/ include root for scene_golden_support.hpp (the
    # aero_editor_imgui_test precedent at :106). AERO_GOLDEN_OUT_DIR differs from the engine
    # battery's on purpose -- `ctest -j` runs both targets concurrently (spec D13). No new ctest
    # entry is registered here: ctest -N stays 94/5/18.
    target_sources(aero_editor_shell_test PRIVATE editor/scene_golden_test.cpp)
    target_compile_definitions(aero_editor_shell_test PRIVATE
        AERO_GOLDEN_SCENES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/scenes"
        AERO_GOLDEN_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/golden/editor")
endif()

# ---------------------------------------------------------------------------------------------
# The math-boundary COMPILE-TIME guard (task 0.2.3; docs/02-adrs.md:211).
#
# OBJECT, not an executable: compiling is the whole assertion, so there is nothing to link or run
# and no ctest entry to register. It builds as part of `all`, so every preset on every CI lane
# enforces it for free.
#
# THE LINK LINE IS THE TEST. aero::core links glm::glm PRIVATE, so a target that links ONLY
# aero::core never sees vcpkg's shared per-triplet include/ directory and cannot resolve
# <glm/...>. That is exactly what makes a leaked GLM include in a PUBLIC math header a compile
# error here (verified 2026-07-15: with GLM installed in the shared root, this flag set still
# reports `fatal error: 'glm/vec3.hpp' file not found`, while aero_tests' flag set compiles it
# clean — risk R12, docs/08-risks.md).
#
# DO NOT ADD ANY OTHER LINK LIBRARY. Not doctest::doctest, not aero::profiling (it links Tracy —
# a vcpkg package — in Release), not glm::glm. Any one of them puts the shared vcpkg include root
# back on this compile line and silently reduces this guard to a no-op WITHOUT turning CI red.
# That is the only way this guard can rot, so it is the one thing to never "simplify".
add_library(aero_math_boundary_probe OBJECT math_boundary_probe.cpp)
target_link_libraries(aero_math_boundary_probe PRIVATE aero::core)

# ---------------------------------------------------------------------------------------------
# The jobs-boundary COMPILE-TIME guard (task 0.2.5; docs/04 boundary rule).
#
# Same mechanism as aero_math_boundary_probe above, for a different backend: aero::core links
# enkiTS::enkiTS PRIVATE, so a target linking ONLY aero::core never sees vcpkg's shared per-triplet
# include/ directory and cannot resolve <TaskScheduler.h>. A leaked enkiTS include in a public header
# is therefore a compile error the moment it is written.
#
# A separate target from the math probe on purpose: each guard names its own backend, so a failure
# says which boundary broke. A future task may consolidate both into one aero_core_boundary_probe as
# 0.2.6 adds time/VFS headers — do NOT do that here; it is churn on a guard that just landed.
#
# DO NOT ADD ANY OTHER LINK LIBRARY — not doctest, not aero::profiling, not enkiTS::enkiTS. Any of
# them restores the shared vcpkg include root and silently reduces this guard to a no-op while CI
# stays green.
add_library(aero_jobs_boundary_probe OBJECT jobs_boundary_probe.cpp)
target_link_libraries(aero_jobs_boundary_probe PRIVATE aero::core)

# ---------------------------------------------------------------------------------------------
# The platform SDL-boundary COMPILE-TIME guard (task 0.3.1; docs/04 boundary rule).
#
# Same mechanism as the math/jobs probes, for SDL: aero::platform links SDL3 PRIVATE, so a target
# linking ONLY aero::platform never sees vcpkg's shared per-triplet include/ directory and cannot
# resolve <SDL3/...>. A leaked SDL include in a public platform header is therefore a compile error
# the moment it is written. (This CORRECTS the 0.2.5 handoff note that platform "must be greps":
# the probe works here exactly as for glm — spec D8.)
#
# DO NOT ADD ANY OTHER LINK LIBRARY — not doctest, not SDL3::SDL3, not aero::profiling. Any of them
# restores the shared vcpkg include root and silently reduces this guard to a no-op while CI stays
# green. That is the only way this guard can rot.
add_library(aero_platform_boundary_probe OBJECT platform_boundary_probe.cpp)
target_link_libraries(aero_platform_boundary_probe PRIVATE aero::platform)

# ---------------------------------------------------------------------------------------------
# The RHI SDL_GPU-boundary COMPILE-TIME guard (task 0.4.5; ADR-002 "the sacred wrapper").
#
# Same mechanism as the math/jobs/platform probes, for SDL_GPU: aero::rhi links SDL3 PRIVATE (and its
# PUBLIC deps aero::core/aero::platform propagate no vcpkg header), so a target linking ONLY aero::rhi
# never sees vcpkg's shared per-triplet include/ directory and cannot resolve <SDL3/SDL_gpu.h>. A
# leaked SDL include in a public rhi header is therefore a compile error the moment it is written
# (verified 2026-07-19: rhi.hpp's whole surface compiles with only aero::rhi/aero::core includes,
# while a seeded <SDL3/SDL_gpu.h> reports 'file not found' -- risk R12, docs/08-risks.md).
#
# The textual grep guard .github/scripts/check-rhi-boundary.sh (also 0.4.5, run by the `lint` job) is
# the enforcement that reaches tests/ and every engine/runtime .cpp, where R12 breaks this compile
# boundary. This probe holds the public-header half.
#
# DO NOT ADD ANY OTHER LINK LIBRARY -- not doctest, not SDL3::SDL3, not aero::profiling (Tracy, a
# vcpkg package, in Release). Any of them restores the shared vcpkg include root and silently reduces
# this guard to a no-op while CI stays green. That is the only way this guard can rot.
add_library(aero_rhi_boundary_probe OBJECT rhi_boundary_probe.cpp)
target_link_libraries(aero_rhi_boundary_probe PRIVATE aero::rhi)

# ---------------------------------------------------------------------------------------------
# The scene EnTT-boundary COMPILE-TIME guard (task 1.3.1; project rule #3).
#
# Same mechanism as the math/jobs/platform/rhi probes, for EnTT: aero::scene links EnTT::EnTT PRIVATE
# (and its only PUBLIC dep, aero::core, propagates no vcpkg header), so a target that links ONLY
# aero::scene never sees vcpkg's shared per-triplet include/ directory and cannot resolve
# <entt/entt.hpp>. A leaked entt include in a public scene header is therefore a compile error the
# moment it is written. EnTT is the FIFTH private flat-root backend this mechanism bites for (after
# glm, SDL3, miniaudio, SDL_GPU) -- risk R12, docs/08-risks.md.
#
# The textual guard .github/scripts/check-scene-boundary.sh (also 1.3.1, run by the `lint` job) is the
# enforcement that reaches every public engine header; this probe holds the compile-time half.
#
# DO NOT ADD ANY OTHER LINK LIBRARY -- not doctest, not aero::profiling (Tracy, a vcpkg package, in
# Release), not EnTT::EnTT, and ABOVE ALL not aero::scene_internal, which carries EnTT::EnTT INTERFACE
# BY DESIGN. Any of them restores the shared vcpkg include root and silently reduces this guard to a
# no-op while CI stays green. That is the only way this guard can rot.
add_library(aero_scene_boundary_probe OBJECT scene_boundary_probe.cpp)
target_link_libraries(aero_scene_boundary_probe PRIVATE aero::scene)

# ---------------------------------------------------------------------------------------------
# The audio no-vcpkg-boundary COMPILE-TIME guard (task 3.7.3; ADR-006; epic 3.7's DoD).
#
# A DIFFERENT MECHANISM from the five probes above, and the difference is the point: aero::audio
# links NO vcpkg package at all (as do its PUBLIC deps' propagated surfaces), so this probe's
# compile line is vcpkg-free in EVERY preset -- including *-release, where aero_audio's OWN line is
# NOT (its PRIVATE aero::profiling carries Tracy::TracyClient and with it the shared vcpkg include
# root when AERO_ENABLE_PROFILING=ON; measured on this tree from both compile_commands.json). In
# Release this probe is therefore the ONLY compile-time enforcement that a public audio header pulls
# in no third-party header (risk R12, docs/08-risks.md); the textual half is
# .github/scripts/check-audio-boundary.sh.
#
# DO NOT ADD ANY OTHER LINK LIBRARY -- not doctest, not aero::profiling (Tracy, a vcpkg package, in
# Release), not any vcpkg package. Any of them restores the shared vcpkg include root and silently
# reduces this guard to a no-op while CI stays green. Unlike the five siblings, that sentence is now
# ENFORCED: .github/scripts/check-boundary-probes.sh reds the lint job if this target's link line
# ever holds anything but exactly one aero:: library, PRIVATE.
add_library(aero_audio_boundary_probe OBJECT audio_boundary_probe.cpp)
target_link_libraries(aero_audio_boundary_probe PRIVATE aero::audio)

# ---------------------------------------------------------------------------------------------
# The script quickjs-boundary COMPILE-TIME guard (task 4.1.1; project rule #3; R12's named next case).
#
# Same mechanism as the math/jobs/platform/rhi/scene probes, for quickjs-ng: aero::script links qjs PRIVATE
# (and its only PUBLIC dep, aero::core, propagates no vcpkg header), so a target linking ONLY aero::script
# never sees vcpkg's shared per-triplet include/ root and cannot resolve <quickjs.h>. The textual guard
# .github/scripts/check-script-boundary.sh reaches every public header and every engine/runtime source.
#
# DO NOT ADD ANY OTHER LINK LIBRARY -- not doctest, not aero::profiling (Tracy, a vcpkg package, in Release),
# not qjs. Any of them restores the shared root and silently reduces this guard to a no-op while CI stays
# green. ENFORCED by .github/scripts/check-boundary-probes.sh, which derives this probe from the line below.
add_library(aero_script_boundary_probe OBJECT script_boundary_probe.cpp)
target_link_libraries(aero_script_boundary_probe PRIVATE aero::script)

# ---------------------------------------------------------------------------------------------
# The shaderc end-to-end CTest suite (task 0.4.3; spec D9/§3.6) -- a net-new harness (no prior
# cmake -P / external-binary add_test precedent in this repo). Each case runs the REAL aero_shaderc
# binary through tests/shaderc/run_case.cmake, which is what actually asserts exit codes -- several
# cases are NEGATIVE (the tool is expected to exit non-zero), and a raw `add_test(COMMAND
# aero_shaderc ...)` would treat any non-zero exit as a ctest FAILURE regardless of whether that was
# the expected behavior (see run_case.cmake's own header comment).
#
# No doctest TU for the tool, and no tool code links into aero_tests (spec D9) -- a CLI's honest test
# is its process boundary: argv in, exit code + files out.
#
# Gated on AERO_SHADER_TOOLS: when OFF, aero_shaderc is never built and these tests must not be
# registered (spec E18) -- the ctest count visibly shrinking is deliberate, not a bug.
if(AERO_SHADER_TOOLS)
    set(_aero_shaderc_cases
        help vert_happy frag_happy reflect_ubo subset_msl include_dir defines
        bad_syntax missing_input bad_stage unknown_flag double_include determinism
    )
    foreach(_aero_case IN LISTS _aero_shaderc_cases)
        add_test(
            NAME shaderc.${_aero_case}
            COMMAND "${CMAKE_COMMAND}"
                    -DTOOL=$<TARGET_FILE:aero_shaderc>
                    -DCASE=${_aero_case}
                    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                    -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/shaderc/${_aero_case}
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/shaderc/run_case.cmake
        )
    endforeach()
    unset(_aero_shaderc_cases)
endif()

# ---------------------------------------------------------------------------------------------
# The reflect-gen end-to-end CTest suite (task 1.1.1; plan/spec D9/§3.6) -- mirrors the shaderc
# harness immediately above: each case runs the REAL aero_reflect_gen binary through
# tests/reflect-gen/run_case.cmake, which is what actually asserts exit codes -- several cases are
# NEGATIVE (bad_syntax=2, missing_input=3, unknown_flag/double_input=1), and a raw
# `add_test(COMMAND aero_reflect_gen ...)` would treat any non-zero exit as a ctest FAILURE
# regardless of whether that was the expected behavior (see run_case.cmake's own header comment).
#
# No doctest TU for the tool, and no tool code links into aero_tests (spec D9) -- a CLI's honest test
# is its process boundary: argv in, exit code + stdout/stderr out.
#
# Gated on AERO_REFLECT_TOOLS: when OFF, aero_reflect_gen is never built and these tests must not be
# registered -- the ctest count visibly shrinking is deliberate (AC-10), not a bug.
if(AERO_REFLECT_TOOLS)
    # AERO_REFLECT_CLANG_ARGS (the per-OS libclang parse flags) and AERO_LLVM_ROOT are now owned by
    # cmake/reflect.cmake (task 1.1.4, D2), included at ROOT scope before add_subdirectory(tests) runs
    # — both are already set here with no local computation needed.

    set(_aero_reflect_cases
        help version walk_plain parse_engine_header engine_types all_flag
        annotation_visible bad_syntax missing_input no_input unknown_flag double_input determinism
        components_basic components_categories components_unsupported components_multi
        components_none components_tag components_determinism
        components_bad_syntax components_missing_input
        emit_basic emit_output_file emit_unsupported emit_multi emit_tag
        emit_none emit_determinism emit_bad_syntax emit_missing_input
        depfile_basic depfile_requires_output depfile_requires_emit
        depfile_parse_fail depfile_space_escape depfile_determinism
        depfile_unwritable
        json_basic json_output_file json_unsupported json_multi json_tag
        json_none json_determinism json_depfile json_bad_syntax json_missing_input
        json_mutually_exclusive
        json_reader_basic json_reader_unsupported json_reader_multi json_reader_tag
        json_reader_none json_reader_limits components_longdouble
        json_nested_skip
        components_engine_transform   # task 1.3.2 — the REAL tool over the REAL engine header
        components_engine_camera      # task 1.3.3
        components_engine_light       # task 1.3.3
        components_engine_mesh_renderer   # task 1.4.1
        components_engine_environment     # task E.2.1
        components_engine_spot_light      # task E.2.2
        components_engine_script_component  # task 4.4.1
        # task 2.2.2: field annotations (AERO_RANGE/AERO_COLOR) and the std::string category
        annotations_components annotations_meta annotations_malformed annotations_nonfinite
        annotations_misapplied annotations_unknown annotations_determinism
        string_components string_meta string_json
        # task 3.1.5: the engine::Guid category
        guid_components guid_meta guid_json
        # task E.3.3: the AERO_ASSET annotation
        asset_components asset_meta asset_misapplied asset_malformed
        # task E.5.2: the AERO_LABELS annotation
        labels_components labels_meta labels_misapplied labels_malformed labels_mismatch
        # task 4.2.1: --emit-script
        script_basic script_output_file script_unsupported script_multi script_nested script_tag
        script_none script_determinism script_depfile script_depfile_requires_output
        script_bad_syntax script_missing_input script_mutually_exclusive script_engine_light
        # task 4.2.2: --emit-dts
        dts_basic dts_output_file dts_unsupported dts_multi dts_nested dts_tag dts_none dts_determinism
        dts_depfile dts_depfile_requires_output dts_bad_syntax dts_missing_input dts_mutually_exclusive
        dts_annotations dts_labels dts_asset dts_string dts_matches_script dts_engine_light)
    foreach(_aero_reflect_case IN LISTS _aero_reflect_cases)
        add_test(NAME reflect-gen.${_aero_reflect_case}
            COMMAND "${CMAKE_COMMAND}"
                    -DTOOL=$<TARGET_FILE:aero_reflect_gen>
                    -DCASE=${_aero_reflect_case}
                    -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                    -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/reflect-gen/${_aero_reflect_case}
                    "-DCLANG_ARGS=${AERO_REFLECT_CLANG_ARGS}"
                    -P ${CMAKE_CURRENT_SOURCE_DIR}/reflect-gen/run_case.cmake)
    endforeach()
    unset(_aero_reflect_cases)

    # --- task 1.1.4: the module's first real consumer (replaces the 1.1.3 hand-wired block, D12) ---
    find_package(EnTT CONFIG REQUIRED)   # EnTT::EnTT (header-only) — unchanged from 1.1.3
    add_executable(aero_reflect_meta_test reflect-gen/meta_test.cpp)
    # aero::scene (task 1.3.2) supplies the COMPILE-side include roots for the generated
    # transform.meta.gen.cpp: scene (its own header), reflect (annotations.hpp) and core (math.hpp),
    # all via aero_scene's PUBLIC chain. The INCLUDE_DIRS below supply the PARSE side, which is a
    # separate problem — a linked library's interface include dirs are not target-derivable.
    target_link_libraries(aero_reflect_meta_test PRIVATE doctest::doctest EnTT::EnTT aero::scene aero::core)
    target_include_directories(aero_reflect_meta_test PRIVATE reflect-gen/fixtures)  # meta_test.cpp's own #includes
    aero_reflect_generate(aero_reflect_meta_test
        HEADERS reflect-gen/fixtures/component_codegen.hpp
                reflect-gen/fixtures/component_wiring.hpp
                ${AERO_BUILTIN_COMPONENT_HEADERS}   # task 3.5.2 (D7) -- the REAL headers, named once
                reflect-gen/fixtures/component_guid.hpp  # task 3.1.5 -- the engine::Guid category
                reflect-gen/fixtures/component_asset.hpp  # task E.3.3 -- the AERO_ASSET annotation
                reflect-gen/fixtures/component_labels.hpp  # task E.5.2 -- the AERO_LABELS annotation
        INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/engine/core/include"      # aero::core PUBLIC dir (D9)
                     "${CMAKE_SOURCE_DIR}/engine/scene/include"     # 1.3.2 — parse: entity.hpp
                     "${CMAKE_SOURCE_DIR}/engine/reflect/include")  # 1.3.2 — parse: annotations.hpp
    add_test(NAME aero_reflect_meta_test COMMAND aero_reflect_meta_test)

    # --- task 1.1.4: the end-to-end incremental-build proof (spec D13) ---
    get_target_property(_aero_entt_include EnTT::EnTT INTERFACE_INCLUDE_DIRECTORIES)   # V4
    add_test(NAME reflect-gen.incremental_e2e
        COMMAND "${CMAKE_COMMAND}"
                -DTOOL=$<TARGET_FILE:aero_reflect_gen>
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/reflect-gen/incremental_e2e
                -DAERO_LLVM_ROOT=${AERO_LLVM_ROOT}
                "-DENTT_INCLUDE=${_aero_entt_include}"
                -P ${CMAKE_CURRENT_SOURCE_DIR}/reflect-gen/incremental_e2e.cmake)

    # --- task 1.2.1: the JSON writer runtime proof (sibling of aero_reflect_meta_test; NO EnTT — D4/D11) ---
    add_executable(aero_reflect_json_test reflect-gen/json_test.cpp)
    target_link_libraries(aero_reflect_json_test PRIVATE doctest::doctest aero::reflect aero::scene aero::core)
    target_include_directories(aero_reflect_json_test PRIVATE reflect-gen/fixtures)   # component_*.hpp + aero_reflect.hpp
    aero_reflect_generate_json(aero_reflect_json_test
        HEADERS reflect-gen/fixtures/component_codegen.hpp
                reflect-gen/fixtures/component_wiring.hpp
                reflect-gen/fixtures/component_multi.hpp
                reflect-gen/fixtures/component_limits.hpp   # task 1.2.2 — the D12 numeric-edge fixture
                reflect-gen/fixtures/component_tag.hpp      # task 1.2.2 review fix — a REAL generated
                                                             # zero-field aeroReadJson, proven end-to-end
                ${AERO_BUILTIN_COMPONENT_HEADERS}   # task 3.5.2 (D7) -- the REAL headers, named once
                reflect-gen/fixtures/component_text.hpp     # task 2.2.2 -- the std::string category
                reflect-gen/fixtures/component_guid.hpp     # task 3.1.5 -- the engine::Guid category
        INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/engine/core/include"
                     "${CMAKE_SOURCE_DIR}/engine/scene/include"     # 1.3.2
                     "${CMAKE_SOURCE_DIR}/engine/reflect/include")  # 1.3.2
    add_test(NAME aero_reflect_json_test COMMAND aero_reflect_json_test)

    # --- task 1.4.2: the World <-> SceneDocument bridge's own tier-0 battery (Correction 2, plan) ---
    # This target LINKS aero::scene_serialize (the generated serializers already compiled INTO that
    # library by engine/scene_serialize/CMakeLists.txt) — it does NOT call aero_reflect_generate_json
    # itself and does NOT forward-declare aeroReadJson/aeroWriteJson (contrast aero_reflect_json_test,
    # which generates into itself because before 1.4.2 there was no shipping consumer).
    add_executable(aero_scene_serialize_test scene_serialize_test.cpp)
    target_link_libraries(aero_scene_serialize_test PRIVATE doctest::doctest aero::scene_serialize aero::scene
                                                             aero::reflect aero::core)
    target_compile_definitions(aero_scene_serialize_test PRIVATE
        AERO_PHASE1_SCENE_DIR="${CMAKE_SOURCE_DIR}/samples/phase-1-scene")  # locates the committed file (test 9)

    # task 2.5.2: the golden fixtures reach the ENGINE battery. AERO_GOLDEN_SCENES_DIR is NOT
    # optional -- scene_serialize_test.cpp's new G1-G10 use it with no #ifdef guard (spec D8), so a
    # missing definition is a COMPILE error and a missing fixture file is a REQUIRE failure. Neither
    # can silently skip, which is the same failure mode as a regeneration flag. The pre-existing
    # AERO_PHASE1_SCENE_DIR line above and its #ifdef consumer at scene_serialize_test.cpp:314 are
    # left ALONE: that guard is acceptable for an OPTIONAL sample and this task does not touch it.
    # AERO_GOLDEN_OUT_DIR is a per-battery failure-dump root -- `ctest -j` runs this target and
    # aero_editor_shell_test concurrently, and neither may write where the other reads (D13).
    # The include dir is for tests/scene_golden_support.hpp; the aero_editor_imgui_test precedent is
    # at :106. This target is NOT a boundary probe, so R12's "exactly one aero:: entry" rule does not
    # apply to it and NO link line changes -- <filesystem> needs no link library, and aero::core
    # (already on the line) has used it since engine/core/src/vfs.cpp.
    target_compile_definitions(aero_scene_serialize_test PRIVATE
        AERO_GOLDEN_SCENES_DIR="${CMAKE_SOURCE_DIR}/tests/fixtures/scenes"
        AERO_GOLDEN_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}/golden/engine")
    target_include_directories(aero_scene_serialize_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME aero_scene_serialize_test COMMAND aero_scene_serialize_test)

    # --- task 2.2.2: the inspector's tier-0 battery + the zero-per-component-code proof (D18) ---
    # GATED: unlike aero_editor_shell_test, this target compiles GENERATED meta for its own fixture.
    # aero::scene_internal is here for the SAME reason aero_tests and aero_editor_shell_test link it:
    # the fixture is registered through engine::scene::internal::registerComponent<T>. Tier-0: no GPU,
    # no window, no ImGui context, no AERO_REQUIRE_GPU, no vulkan_stack_pin.cpp, no ${CMAKE_DL_LIBS}.
    #
    # task 2.4.2 joins this target with editor/field_command_test.cpp (step 5: SetFieldCommand driven
    # against the real generated InspectorProbe meta, cases P1-P7, and step 7's P8) -- a SECOND TU on
    # this already-two-TU-capable target (inspector_test.cpp defines DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN;
    # the new TU must not). The link line below is unchanged.
    add_executable(aero_editor_inspector_test editor/inspector_test.cpp editor/field_command_test.cpp)
    target_link_libraries(aero_editor_inspector_test PRIVATE
        doctest::doctest aero::editor_core aero::scene aero::scene_internal aero::core)
    target_include_directories(aero_editor_inspector_test PRIVATE editor/fixtures)
    # task 3.1.5 (IR8): the inspector must never grow a drop target, and no runtime tier in this tree
    # can drive an ImGui drag -- so the proof reads inspector_panel.cpp's own source text, the
    # AERO_EDITOR_SRC_DIR precedent this target is the third to take (project_test.cpp's PU1 and
    # imgui_layer_test.cpp's I30 are the first two).
    target_compile_definitions(aero_editor_inspector_test PRIVATE
        AERO_EDITOR_SRC_DIR="${CMAKE_SOURCE_DIR}/editor/src")
    aero_reflect_generate(aero_editor_inspector_test
        HEADERS editor/fixtures/inspector_probe.hpp
                editor/fixtures/inspector_tag.hpp  # review finding 6 -- the zero-field tag proof
        INCLUDE_DIRS "${CMAKE_SOURCE_DIR}/engine/core/include"
                     "${CMAKE_SOURCE_DIR}/engine/scene/include"
                     "${CMAKE_SOURCE_DIR}/engine/reflect/include")
    add_test(NAME aero_editor_inspector_test COMMAND aero_editor_inspector_test)
endif()

# ---------------------------------------------------------------------------------------------
# The cooker end-to-end CTest suite (task 3.3.1) -- the third harness of this shape, cloned from the
# shaderc and reflect-gen blocks above. Each case runs the REAL aero_cooker binary through
# tests/cooker/run_case.cmake, which is what actually asserts exit codes: most cases here are
# NEGATIVE, and a raw `add_test(COMMAND aero_cooker ...)` would treat any non-zero exit as a ctest
# failure regardless of whether that was the expected behaviour (see run_case.cmake's own header).
#
# No doctest TU for the tool, and no tool code links into aero_tests -- a CLI's honest test is its
# process boundary: argv in, exit code + files out. The PURE halves it is built from (cookMesh,
# parseCookedMesh, meshCookPrimitives) are covered by aero_tests and aero_editor_shell_test instead.
#
# UNGATED, unlike both blocks above: aero_cooker needs neither libclang nor a shader toolchain, and
# aero_editor_core builds in both reduced configurations. ctest -N therefore MOVES IN ALL THREE
# configurations -- deliberate, and the first time in Epic 3.2/3.3 that number has moved. A reduced
# configuration whose count did not move means this block was gated by accident.
set(_aero_cooker_cases
    help version no_subcommand unknown_subcommand unknown_flag
    missing_input_flag missing_output_flag missing_flag_value repeated_flag
    bad_guid bad_scale
    missing_file blend_refused
    gltf_happy gltf_external_bin obj_missing_mtl
    guid_written scale_applied no_materials
    determinism nothing_written_on_failure output_dir_missing
    # task 3.3.2 -- the texture subcommand. Fourteen more names, on the same terms: ungated, so
    # ctest -N moves in ALL THREE configurations again. MEASURED at the tip of this branch, never
    # derived by addition: 117 -> 131 with tools ON, 28 -> 42 with -DAERO_REFLECT_TOOLS=OFF
    # -DAERO_SHADER_TOOLS=OFF, and 41 -> 55 with -DAERO_REFLECT_TOOLS=OFF alone, the last two in
    # build directories configured FRESH with -G Ninja (the generator enters the shadercross
    # bootstrap's option hash, so the generator-less form reads the cached toolchain as COLD and pays
    # a from-source DXC rebuild). CT1, TX1, BB1, TK1 and all fourteen names below are present in both
    # reduced configurations -- which is the proof that this block is still ungated.
    texture_help texture_no_colorspace texture_both_colorspace
    texture_srgb_bc5_conflict texture_unknown_format
    texture_hdr_refused texture_unclaimed_extension
    texture_png_happy texture_auto_picks_bc3 texture_no_mips
    texture_guid_written texture_determinism
    texture_nothing_written_on_failure texture_output_dir_missing
    # task 3.3.3 -- the frozen cook-determinism manifest. Two more names, on the same terms: ungated,
    # so ctest -N moves in ALL THREE configurations again. MEASURED at the tip of this branch, never
    # derived by addition: 131 -> 133 with tools ON, 42 -> 44 with -DAERO_REFLECT_TOOLS=OFF
    # -DAERO_SHADER_TOOLS=OFF, and 55 -> 57 with -DAERO_REFLECT_TOOLS=OFF alone, the last two in
    # build directories configured FRESH with -G Ninja (the generator enters the shadercross
    # bootstrap's option hash). Both names are present in both reduced configurations, which is the
    # proof that this block is still ungated.
    #
    # These two -- four since task 3.5.1 added skeleton_golden_manifest and task 3.5.2
    # animation_golden_manifest below -- cook the whole 18-artifact matrix through the real binary and
    # compare against tests/cooker/determinism.sha256. Their WORK_DIRs are what ci.yml's `build` legs
    # upload and its `cook-determinism` job downloads -- if any of them is renamed, THREE places change
    # together: this list, the upload step's paths, and the job's directory expectations.
    golden_manifest texture_golden_manifest
    # task 3.5.1 -- the skeleton subcommand. Ten more names, on the same terms: ungated, so ctest -N
    # moves in ALL THREE configurations again. MEASURED at the tip of this branch, never derived by
    # addition: 133 -> 143 with tools ON, 44 -> 54 with -DAERO_REFLECT_TOOLS=OFF
    # -DAERO_SHADER_TOOLS=OFF, and 57 -> 67 with -DAERO_REFLECT_TOOLS=OFF alone, the last two in
    # build directories configured FRESH with -G Ninja (the generator enters the shadercross
    # bootstrap's option hash). All ten names are present in both reduced configurations, which is the
    # proof that this block is still ungated.
    #
    # Nine drive the new `skeleton` subcommand against tests/cooker/fixtures/skinned-quad.gltf; the
    # tenth drives `mesh` twice, with and without --no-skins, and is the artifact-level witness that
    # the flag finally does something for the glTF path.
    skeleton_happy skeleton_unknown_flag skeleton_bad_skin
    skeleton_no_skin skeleton_skin_out_of_range
    skeleton_guid_written skeleton_determinism
    skeleton_nothing_written_on_failure skeleton_output_dir_missing
    no_skins_gltf
    # task 3.5.1 -- the manifest's THIRD arm, and the eleventh name this task adds. It is a separate
    # arm rather than a sixth mesh tuple because aero_manifest_tuple reads the arm-level SUBCOMMAND
    # and the per-kind orphan check stays sound only while one arm claims each name prefix. It cooks
    # skeleton-skinned.aeroskel; golden_manifest gained mesh-skinned.aeromesh in the same commit, so
    # tests/cooker/determinism.sha256 goes 13 -> 15 lines and every literal pinning it moves at once.
    # MEASURED, never derived by addition: 143 -> 144 with tools ON, 54 -> 55 with
    # -DAERO_REFLECT_TOOLS=OFF -DAERO_SHADER_TOOLS=OFF, and 67 -> 68 with -DAERO_REFLECT_TOOLS=OFF
    # alone, the last two in build directories configured with -G Ninja.
    skeleton_golden_manifest
    # task 3.5.2 -- the `animation` subcommand's nine arms. They drive the EXISTING
    # tests/fixtures/assets/skinned.gltf, the tree's only multi-clip glTF (three animations, one per
    # interpolation mode), so this task commits no new cooker fixture at all. Registered ungated like
    # every name above them, so the triple moves by the SAME +9 in all three configurations -- a
    # smaller move in a reduced configuration would mean this block had accidentally grown a gate,
    # and no test could report that.
    #
    # MEASURED at this step's exit, never derived by addition: 144 -> 153 with tools ON, 55 -> 64 with
    # -DAERO_REFLECT_TOOLS=OFF -DAERO_SHADER_TOOLS=OFF, and 68 -> 77 with -DAERO_REFLECT_TOOLS=OFF
    # alone, the last two in build directories configured FRESH with -G Ninja. The manifest's fourth
    # arm is a later step's and takes each of those one higher.
    animation_happy animation_unknown_flag animation_bad_clip
    animation_no_animation animation_clip_out_of_range
    animation_guid_written animation_determinism
    animation_nothing_written_on_failure animation_output_dir_missing
    # task 3.5.2 -- the manifest's FOURTH arm, and the tenth name this task adds. A separate arm
    # rather than three more tuples on an existing one for the same structural reason 3.5.1 recorded:
    # aero_manifest_tuple reads the arm-level SUBCOMMAND, and the per-kind orphan check stays sound
    # only while one arm claims each name prefix. It cooks one tuple per glTF interpolation mode from
    # tests/fixtures/assets/skinned.gltf, so tests/cooker/determinism.sha256 goes 15 -> 18 lines and
    # every literal pinning it moves at once. MEASURED at this step's exit, never derived by addition:
    # 153 -> 154 with tools ON. Ungated like every name above it, so the two reduced configurations
    # move by the SAME +1 -- 64 -> 65 and 77 -> 78, re-measured at the task's full gate in build
    # directories configured FRESH with -G Ninja. A smaller move in either of them would mean this
    # block had accidentally grown a gate, and no test could report that.
    animation_golden_manifest
    # task 3.7.1 -- the `audio` subcommand's nine arms. They drive five of the committed fixtures under
    # tests/fixtures/audio/ (four encodings plus ffmpeg's own decode), so no lane and no other machine
    # ever needs ffmpeg. The directory also holds tone.aerowave (the loader golden, read by aero_tests)
    # and tone-lying-length.ogg (a deliberately corrupt stream, read by aero_editor_shell_test's AD21);
    # no cooker arm drives either, and nothing here globs the directory. Registered ungated like every name above them, so the triple moves by the
    # SAME +9 in all three configurations -- a smaller move in a reduced configuration would mean this
    # block had accidentally grown a gate, and no test could report that.
    #
    # MEASURED at this step's exit, never derived by addition: 157 -> 166 with tools ON, 65 -> 74 with
    # -DAERO_REFLECT_TOOLS=OFF -DAERO_SHADER_TOOLS=OFF, and 78 -> 87 with -DAERO_REFLECT_TOOLS=OFF
    # alone, the last two read from build directories configured with -G Ninja. The cooker block
    # itself reads 68 in all three, which is the lockstep this comment exists to make checkable.
    #
    # audio_determinism is driven from tone.wav ALONE, deliberately: tone.mp3 and tone.ogg are decoded
    # by floating-point transforms whose code paths differ by SIMD availability and FMA contraction
    # policy, so no cross-lane byte claim is made about either anywhere and neither may ever enter the
    # frozen manifest.
    audio_happy audio_unknown_flag audio_missing_input
    audio_bad_extension audio_output_dir_missing
    audio_nothing_written_on_failure audio_guid_written
    audio_determinism audio_all_four_formats
    # task 3.7.1 -- the manifest's FIFTH arm, plus the one case in this whole list that asserts NO
    # expected value at all. audio_golden_manifest is a separate arm rather than two more tuples on
    # an existing one for the same structural reason 3.5.1 and 3.5.2 recorded: aero_manifest_tuple
    # reads the arm-level SUBCOMMAND, and the per-kind orphan check stays sound only while exactly
    # one arm claims each name prefix. It cooks audio-tone-wav.aerowave and
    # audio-tone-flac.aerowave, so tests/cooker/determinism.sha256 goes 18 -> 20 lines and every
    # literal pinning it moves at once -- including ci.yml's four `-ne 18` sites, its `-ne 36`, its
    # upload paths and the manifest header's own regeneration regex.
    #
    # audio_lossy_digests is the OTHER kind. It cooks tone.mp3 and tone.ogg, asserts exit 0 and a
    # non-empty artifact and NOTHING ELSE, and PRINTS each SHA-256 so three CI logs from one push
    # measure whether the lossy decoders agree across lanes. It must NEVER assert a digest, and its
    # own comment in run_case.cmake carries that prohibition and the reason: agreement today at one
    # vcpkg baseline and three pinned compilers is a fact, not a contract. It uploads nothing -- it
    # writes straight into WORK_DIR rather than an `artifacts/` subdirectory -- so the manifest arm's
    # "this directory IS the CI upload set" count and the job's exact-count check are untouched.
    #
    # MEASURED at this step's exit, never derived by addition: 166 -> 168 with tools ON, 74 -> 76
    # with -DAERO_REFLECT_TOOLS=OFF -DAERO_SHADER_TOOLS=OFF, and 87 -> 89 with
    # -DAERO_REFLECT_TOOLS=OFF alone, the last two read from build directories configured with
    # -G Ninja. Ungated like every name above them, so the two reduced configurations move by the
    # SAME +2 -- a smaller move in either would mean this block had accidentally grown a gate, and
    # no test could report that.
    audio_golden_manifest audio_lossy_digests
    # task 4.3.2 -- the script subcommand. Ten more names, on the same terms: ungated, so ctest -N moves
    # in ALL THREE configurations by the same +10, measured (never derived by addition). A smaller move
    # in either reduced configuration would mean this block had accidentally grown a gate, and no test
    # could report that.
    script_happy script_unknown_flag script_missing_input script_bad_extension script_unreadable_input
    script_compile_error script_import_refused script_output_dir_missing script_guid_written
    script_determinism
    # task 4.3.2 -- the manifest's SIXTH arm, and the eleventh name this task adds. A separate arm
    # rather than two more tuples on an existing one for the reason 3.5.1 recorded: aero_manifest_tuple
    # reads the arm-level SUBCOMMAND, and the per-kind orphan check stays sound only while exactly one
    # arm claims each name prefix. It cooks script-hello.aeroscript and script-features.aeroscript, so
    # tests/cooker/determinism.sha256 goes 20 -> 22 lines and every literal pinning it moves at once --
    # including ci.yml's four `-ne 20` sites, its `-ne 40`, its upload paths and the manifest header's
    # own regeneration regex. Ungated like every name above it, so ctest -N moves by the SAME +1 in all
    # three configurations, measured (never derived by addition).
    script_golden_manifest
)
foreach(_aero_case IN LISTS _aero_cooker_cases)
    add_test(
        NAME cooker.${_aero_case}
        COMMAND "${CMAKE_COMMAND}"
                -DTOOL=$<TARGET_FILE:aero_cooker>
                -DCASE=${_aero_case}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/cooker/${_aero_case}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/cooker/run_case.cmake
    )
endforeach()
unset(_aero_cooker_cases)

# ---------------------------------------------------------------------------------------------
# task 2.1.2 -- hermetic proofs that the golden-rule guards actually go RED. Ungated (D15): the
# guards depend on neither codegen nor shaders (the aero_editor_imgui_test precedent above). Neither
# case writes inside the repo tree; both use distinct scratch roots, so ctest -j is safe.
find_program(AERO_BASH_EXECUTABLE bash)
find_package(Git QUIET)      # NOT previously in scope anywhere -- verified; this is its first use

# NOT WIN32 (D16): the script never runs on Windows in CI at all (the lint job is ubuntu-24.04-only),
# and this case's real value-add -- proving the regexes + `nl | sed` comment-stripping behave under
# BSD userland -- comes from the macOS lane. Git Bash is an MSYS2/GNU userland, so Windows would
# re-prove what Linux already proves, against three failure modes that cannot be verified from this
# dev machine (see spec D16). No coverage of the invariant is lost.
if(NOT WIN32 AND AERO_BASH_EXECUTABLE AND GIT_EXECUTABLE)
    add_test(NAME golden-rule.include_scan_e2e COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${CMAKE_SOURCE_DIR}/.github/scripts/check-golden-rule.sh
        -DBASH=${AERO_BASH_EXECUTABLE}
        -DGIT=${GIT_EXECUTABLE}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/golden-rule-scratch/include-scan
        -P ${CMAKE_CURRENT_SOURCE_DIR}/golden-rule/include_scan_e2e.cmake)
else()
    message(STATUS "golden-rule: include_scan_e2e SKIPPED (Windows, or bash/git not found) -- the "
                   "guard itself still runs in CI's lint job on Linux")
endif()

# All three lanes: pure CMake, spawns no shell, creates no git repo. Six nested configures (clean + 5
# seams) prove both violation arms and all three self-verify arms of aero_assert_golden_rule.
# The `editor` segment in WORK_DIR is LOAD-BEARING -- it is the hermetic proof of D10 (a repo checked
# out under a directory literally named `editor` must still configure clean). Do not "tidy" it away.
add_test(NAME golden-rule.link_graph_e2e COMMAND ${CMAKE_COMMAND}
    -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/golden-rule/link_probe
    -DAERO_REPO_ROOT=${CMAKE_SOURCE_DIR}
    -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/golden-rule-scratch/editor/link-graph
    -P ${CMAKE_CURRENT_SOURCE_DIR}/golden-rule/link_graph_e2e.cmake)

# ---------------------------------------------------------------------------------------------
# Sixth architecture guard: project-no-delete (task 2.6.1, code-review round; D7/INV-P4). A hermetic
# proof that .github/scripts/check-project-no-delete.sh actually goes RED, mirroring
# golden-rule.include_scan_e2e's shape exactly -- the reviewer's condition for accepting sabotage seed
# S11 as documented debt was that the ONLY artefact proving a future `remove_all` would be caught
# (the plan's own §V7 grep) lives in the gitignored docs/plans/ tree and ceases to exist at merge; this
# ctest entry is what survives it. Same NOT WIN32 gate as golden-rule's own e2e case, and for the same
# reason (D16): the script never runs on Windows in CI (the lint job is ubuntu-24.04-only), and this
# case's value -- proving the regex + `nl | sed` comment-stripping pipeline behaves under BSD userland
# -- comes from the macOS lane; Linux would only re-prove what Linux already proves.
if(NOT WIN32 AND AERO_BASH_EXECUTABLE AND GIT_EXECUTABLE)
    add_test(NAME project-no-delete.no_delete_e2e COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${CMAKE_SOURCE_DIR}/.github/scripts/check-project-no-delete.sh
        -DBASH=${AERO_BASH_EXECUTABLE}
        -DGIT=${GIT_EXECUTABLE}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/project-no-delete-scratch
        -P ${CMAKE_CURRENT_SOURCE_DIR}/project-no-delete/no_delete_e2e.cmake)
else()
    message(STATUS "project-no-delete: no_delete_e2e SKIPPED (Windows, or bash/git not found) -- the "
                   "guard itself still runs in CI's lint job on Linux")
endif()

# ---------------------------------------------------------------------------------------------
# Seventh architecture guard: audio-boundary (task 3.7.3; epic 3.7's DoD). A hermetic proof that
# .github/scripts/check-audio-boundary.sh actually goes RED, in golden-rule.include_scan_e2e's shape
# exactly. This one matters more than most: the guard is green on the tree it ships into BY
# CONSTRUCTION -- the three CMakeLists already link no vcpkg package and the audio roots already hold
# no miniaudio token -- so "it passes" is evidence of nothing at all until a seeded violation has
# been watched to redden it. The project-no-delete precedent applies too: sabotage proofs living only
# in a gitignored plan die at merge; a ctest entry is what survives. Same NOT WIN32 gate and the same
# reason (D16): the script never runs on Windows in CI (the lint job is ubuntu-24.04-only), and this
# case's value -- proving the regexes, the `nl | sed` comment-stripping and the `tr`-flatten
# extractor behave under BSD userland -- comes from the macOS lane. Ungated by the tools flags;
# distinct scratch root, so ctest -j stays safe.
if(NOT WIN32 AND AERO_BASH_EXECUTABLE AND GIT_EXECUTABLE)
    add_test(NAME audio-boundary.guard_e2e COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${CMAKE_SOURCE_DIR}/.github/scripts/check-audio-boundary.sh
        -DBASH=${AERO_BASH_EXECUTABLE}
        -DGIT=${GIT_EXECUTABLE}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/audio-boundary-scratch
        -P ${CMAKE_CURRENT_SOURCE_DIR}/audio-boundary/guard_e2e.cmake)
else()
    message(STATUS "audio-boundary: guard_e2e SKIPPED (Windows, or bash/git not found) -- the "
                   "guard itself still runs in CI's lint job on Linux")
endif()

# ---------------------------------------------------------------------------------------------
# Eighth architecture guard: boundary-probes (task 3.7.3, taking the handoff 0.2.3 opened and 0.4.5
# §7.1 routed here by name). A hermetic proof that .github/scripts/check-boundary-probes.sh actually
# goes RED. The invariant it guards is the one every probe block above states in prose -- exactly one
# aero:: library, PRIVATE -- and the one way each of them can rot: a second library on the line puts
# vcpkg's shared include root back, and the probe then compiles forever while asserting nothing.
# A SEPARATE ctest entry from audio-boundary.guard_e2e on purpose: a math-probe regression reported
# under "audio-boundary" would mislead, and two fixtures keep two focused failure messages. Same
# NOT WIN32 gate and reasoning as its two siblings; ungated by the tools flags; distinct scratch root.
if(NOT WIN32 AND AERO_BASH_EXECUTABLE AND GIT_EXECUTABLE)
    add_test(NAME boundary-probes.probe_links_e2e COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${CMAKE_SOURCE_DIR}/.github/scripts/check-boundary-probes.sh
        -DBASH=${AERO_BASH_EXECUTABLE}
        -DGIT=${GIT_EXECUTABLE}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/boundary-probes-scratch
        -P ${CMAKE_CURRENT_SOURCE_DIR}/boundary-probes/probe_links_e2e.cmake)
else()
    message(STATUS "boundary-probes: probe_links_e2e SKIPPED (Windows, or bash/git not found) -- the "
                   "guard itself still runs in CI's lint job on Linux")
endif()

# ---------------------------------------------------------------------------------------------
# The one check that reads the PROPERTY instead of a textual prediction of it (task 3.7.3, fourth
# code-review round). Every arm of both boundary guards infers, from the CMake sources, that no
# probe's compile line carries vcpkg's shared include root. This case reads the compile lines.
#
# It exists because the "reaches a target without naming it" direction cannot be inverted the way
# the naming direction was: CMake pushes state into a directory scope through include_directories,
# add_compile_options, add_definitions, set_property(DIRECTORY ...), a CMAKE_<LANG>_FLAGS mutation,
# a toolchain file and a preset's cache variables -- and the last two appear in no CMakeLists at all,
# so no textual guard can ever read them. add_compile_options(-I/opt/vcpkg/.../include) at the root
# was measured reaching every probe's compile line while both textual guards exited 0.
#
# UNGATED by the tools flags and by NOT WIN32 -- it spawns no shell and no git. It self-skips when
# compile_commands.json is absent, which is how multi-config generators (Visual Studio, Xcode) are
# handled: CMAKE_EXPORT_COMPILE_COMMANDS is ON in every preset, but those generators do not write
# the file.
add_test(NAME boundary-probes.probe_compile_line COMMAND ${CMAKE_COMMAND}
    -DDB=${CMAKE_BINARY_DIR}/compile_commands.json
    -P ${CMAKE_CURRENT_SOURCE_DIR}/boundary-probes/probe_compile_line.cmake)
# Without this, a configure that wrote no compile_commands.json made the case report Passed with its
# own SKIPPED line unread -- vacuous, in the case described as what closes the class. The two reduced
# gate configurations are raw `cmake -S . -B ...` calls that do not set CMAKE_EXPORT_COMPILE_COMMANDS
# (only the presets do), so that was two of three configurations.
#
# SKIP_REGULAR_EXPRESSION rather than SKIP_RETURN_CODE, deliberately: signalling 77 out of `cmake -P`
# needs cmake_language(EXIT), which is CMake 3.29, above this project's declared 3.28 floor and above
# the 3.28.3 that Ubuntu 24.04 LTS ships. This property has existed since 3.16. The pattern is
# anchored on the driver's own prefix so no other message -- OK banner or failure text -- can match.
set_tests_properties(boundary-probes.probe_compile_line PROPERTIES
    SKIP_REGULAR_EXPRESSION "probe_compile_line: SKIPPED")

# The red-proof for the case above, in the same idiom as the two textual guards' e2e drivers and for
# the same reason (plan §H): a proof living only in prose ceases to exist at merge. It feeds the
# driver synthetic compile_commands.json files -- clean, both vcpkg layouts, both the `command` and
# `arguments` entry forms, a malformed entry, an empty array, and no database at all -- and asserts
# EXACT exit codes including 77 for skip. Pure CMake: no shell, no git, no build, so it is ungated.
add_test(NAME boundary-probes.compile_line_e2e COMMAND ${CMAKE_COMMAND}
    -DDRIVER=${CMAKE_CURRENT_SOURCE_DIR}/boundary-probes/probe_compile_line.cmake
    -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/compile-line-scratch
    -P ${CMAKE_CURRENT_SOURCE_DIR}/boundary-probes/compile_line_e2e.cmake)

# ---------------------------------------------------------------------------------------------
# Ninth architecture guard: script-boundary (task 4.1.1; R12's named next case). A hermetic proof that
# .github/scripts/check-script-boundary.sh actually goes RED. Like audio-boundary's, this guard is green
# on the tree it ships into BY CONSTRUCTION -- no first-party file named a quickjs token before this
# task -- so "it passes" is evidence of nothing until a seeded violation has been watched to redden it,
# and a proof living only in a gitignored plan would die at merge. Same NOT WIN32 gate and reason as its
# siblings (D16 of 2.1.2): the script runs only in the ubuntu lint job, and this case's value -- the
# regexes, the comment stripping and the allowlist under BSD userland -- comes from the macOS lane.
# Ungated by the tools flags; distinct scratch root, so ctest -j stays safe.
if(NOT WIN32 AND AERO_BASH_EXECUTABLE AND GIT_EXECUTABLE)
    add_test(NAME script-boundary.guard_e2e COMMAND ${CMAKE_COMMAND}
        -DSCRIPT=${CMAKE_SOURCE_DIR}/.github/scripts/check-script-boundary.sh
        -DBASH=${AERO_BASH_EXECUTABLE}
        -DGIT=${GIT_EXECUTABLE}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/script-boundary-scratch
        -P ${CMAKE_CURRENT_SOURCE_DIR}/script-boundary/guard_e2e.cmake)
else()
    message(STATUS "script-boundary: guard_e2e SKIPPED (Windows, or bash/git not found) -- the "
                   "guard itself still runs in CI's lint job on Linux")
endif()

# ---------------------------------------------------------------------------------------------
# task 4.2.2: the type-check suite. tests/typescript/run_tsc.cmake assembles a script project (the build's
# aero-engine.d.ts, the editor's tsconfig template, a fixture folder) and runs the PINNED TypeScript over it
# (tests/typescript/package.json, installed by `npm ci` inside that folder; nothing installs at configure). A missing
# Node or compiler is a loud skip, and a failure when AERO_REQUIRE_TSC=1, as AERO_REQUIRE_GPU makes a missing GPU
# one. A compiler whose version differs from the pin always fails. Each case has its own work directory, so
# `ctest -j` stays safe.
function(aero_add_typescript_case CASE)
    add_test(NAME typescript.${CASE} COMMAND ${CMAKE_COMMAND}
        -DCASE=${CASE}
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
        -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/typescript/${CASE}
        -DDECLARATIONS=${_aero_script_declarations_file}
        -DPRELUDE=${CMAKE_SOURCE_DIR}/engine/script/types/prelude.d.ts
        -DJOIN=${CMAKE_SOURCE_DIR}/cmake/reflect_declarations_join.cmake
        -DTEMPLATE=${CMAKE_SOURCE_DIR}/editor/templates/tsconfig.json.in
        -P ${CMAKE_CURRENT_SOURCE_DIR}/typescript/run_tsc.cmake)
    # SKIP_REGULAR_EXPRESSION, not SKIP_RETURN_CODE: signalling 77 out of `cmake -P` needs cmake_language(EXIT), which
    # is CMake 3.29, above the 3.28 floor (the same reason boundary-probes.probe_compile_line gives).
    if(NOT CASE STREQUAL "driver_e2e")
        set_tests_properties(typescript.${CASE} PROPERTIES SKIP_REGULAR_EXPRESSION "typescript: SKIPPED")
    endif()
endfunction()

# These two name no built-in component, so they run in the reflect-tools-OFF tree too; driver_e2e needs no Node at all.
aero_add_typescript_case(prelude_only)
aero_add_typescript_case(driver_e2e)
# These three name built-in components, which the tools-OFF artifact does not declare. `sample` type-checks the committed
# TypeScript samples' scripts (the Phase 4 demo's two and, since F.1.1, the Phase F gate project's one), which name
# Transform, ScriptComponent and the like.
if(AERO_REFLECT_TOOLS)
    aero_add_typescript_case(clean)
    aero_add_typescript_case(broken)
    aero_add_typescript_case(sample)
endif()

# ---------------------------------------------------------------------------------------------
# task 4.5.2: the C++ project template's writer as a stand-alone tool, for tests/sdk/template.cmake. In every
# configuration, so its .cpp stays in linux-debug's compile database for CI's clang-tidy; EXCLUDE_FROM_ALL, so it is in
# no `all`. It compiles the writer's own sources with aero::core alone: the SDK build must not need the editor.
include("${CMAKE_SOURCE_DIR}/cmake/embed.cmake")
add_executable(aero_sdk_project_writer EXCLUDE_FROM_ALL
    sdk/project_writer_tool.cpp
    ${CMAKE_SOURCE_DIR}/editor/src/cpp_project_template.cpp
    ${CMAKE_SOURCE_DIR}/editor/src/text_file.cpp)
target_include_directories(aero_sdk_project_writer PRIVATE ${CMAKE_SOURCE_DIR}/editor/include)
target_link_libraries(aero_sdk_project_writer PRIVATE aero::core)
aero_embed_text_files(aero_sdk_project_writer
    HEADER "${CMAKE_SOURCE_DIR}/editor/src/cpp_project_template_data.hpp"
    NAMESPACE engine::editor::embedded
    FILES
        cppProjectCmakeTemplate=${CMAKE_SOURCE_DIR}/editor/templates/cpp-project/CMakeLists.txt.in
        cppProjectMainTemplate=${CMAKE_SOURCE_DIR}/editor/templates/cpp-project/main.cpp.in
        cppProjectReadmeTemplate=${CMAKE_SOURCE_DIR}/editor/templates/cpp-project/README.md.in
        cppProjectGitignoreTemplate=${CMAKE_SOURCE_DIR}/editor/templates/cpp-project/gitignore.in)

# ---------------------------------------------------------------------------------------------
# task 4.5.1: the AERO_SDK configuration. The entries exist only in an SDK tree (the *-sdk presets), so every other
# configuration's `ctest -N` is unchanged. sdk.refusals runs cmake/sdk_check.cmake alone under `cmake -P`, one
# combination per arm, and needs no build.
if(AERO_SDK)
    add_test(NAME sdk.refusals COMMAND ${CMAKE_COMMAND}
        -DCHECK=${CMAKE_SOURCE_DIR}/cmake/sdk_check.cmake
        -P ${CMAKE_CURRENT_SOURCE_DIR}/sdk/refusals.cmake)

    # The three drivers that read an installed prefix. One argument list, so a consumer is configured with the tree's
    # own generator, compiler and build type and no toolchain. sdk.install removes and re-creates <WORK_ROOT>/prefix
    # on every run (the fixture); the other two require it and, with it, hold the lock: sdk.prefix renames the prefix
    # for a moment, and a `ctest -j` must not see that.
    set(_aero_sdk_args
        -DSOURCE_DIR=${CMAKE_SOURCE_DIR} -DBUILD_DIR=${CMAKE_BINARY_DIR}
        -DWORK_ROOT=${CMAKE_CURRENT_BINARY_DIR}/sdk-test
        -DCONSUMER_GENERATOR=${CMAKE_GENERATOR} -DCONSUMER_MAKE_PROGRAM=${CMAKE_MAKE_PROGRAM}
        -DCONSUMER_CXX_COMPILER=${CMAKE_CXX_COMPILER} -DCONSUMER_BUILD_TYPE=${CMAKE_BUILD_TYPE})
    foreach(_aero_sdk_case IN ITEMS install prefix headers)
        add_test(NAME sdk.${_aero_sdk_case} COMMAND ${CMAKE_COMMAND} ${_aero_sdk_args}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/sdk/${_aero_sdk_case}.cmake)
        set_tests_properties(sdk.${_aero_sdk_case} PROPERTIES RESOURCE_LOCK sdk_prefix TIMEOUT 1500)
    endforeach()
    unset(_aero_sdk_case)
    set_tests_properties(sdk.install PROPERTIES FIXTURES_SETUP sdk_prefix)
    set_tests_properties(sdk.prefix sdk.headers PROPERTIES FIXTURES_REQUIRED sdk_prefix)

    # The C++ mini-game, built against that prefix alone and run twice. It needs a GPU: without one the driver prints
    # `sdk: SKIPPED` and exits 0, which the regular expression turns into a skip. It never exits 77 (a ctest skip code
    # would hide a missing GPU from AERO_REQUIRE_GPU).
    add_test(NAME sdk.mini_game COMMAND ${CMAKE_COMMAND} ${_aero_sdk_args}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/sdk/mini_game.cmake)
    set_tests_properties(sdk.mini_game PROPERTIES
        FIXTURES_REQUIRED sdk_prefix RESOURCE_LOCK sdk_prefix TIMEOUT 1500 SKIP_REGULAR_EXPRESSION "sdk: SKIPPED")

    # The generated C++ project: the tool writes it, the README's own commands build it against that prefix, and it runs.
    add_test(NAME sdk.template COMMAND ${CMAKE_COMMAND} ${_aero_sdk_args}
        -DWRITER=$<TARGET_FILE:aero_sdk_project_writer>
        -P ${CMAKE_CURRENT_SOURCE_DIR}/sdk/template.cmake)
    set_tests_properties(sdk.template PROPERTIES
        FIXTURES_REQUIRED sdk_prefix RESOURCE_LOCK sdk_prefix TIMEOUT 1500 SKIP_REGULAR_EXPRESSION "sdk: SKIPPED")
endif()
