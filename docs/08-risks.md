# 08 — Risks & Open Decisions

> A living register. Review at the start of each phase. Likelihood/Impact are Low / Med / High.

---

## Risk register

| # | Risk | L | I | Mitigation |
|---|---|:--:|:--:|---|
| **R1** | **Learning C++ solo** while building an engine — the #1 project risk (ADR-001) | High | High | Phase 0 budgeted as a learning phase; handles-not-pointers; ASan/UBSan from commit #1; never manual `new`/`delete` |
| **R2** | **Reflection generator complexity** (`reflect-gen`, ADR-004) — the #2 technical risk; feeds four systems | Med | High | Start with the minimal subset (plain structs + primitives + `Vec3`/`Quat`); build it in Phase 1 before anything depends on it; native `std::meta` migration path kept open. **Task 1.1.1 (2026-07-21) landed the harness rung**: `tools/reflect-gen`/`aero_reflect_gen` links system libclang 18's stable C API and proves it parses a real, unmodified engine header (`engine/core/include/aero/core/handle.hpp`) to a clean, zero-diagnostic AST on macOS (CI provisioning shipped for all 3 lanes; the C-API-only boundary, spec D5/F3, is what keeps the `std::meta` exit door open — confirmed live, not just asserted). **1.1.2 (2026-07-21) landed the detection rung**: `--components` detects `engine::component`-annotated structs/classes (authored via an `AERO_COMPONENT` macro → `clang::annotate`, since the literal attribute is discarded by Clang) and classifies their fields (primitives + `Vec3`/`Quat` supported; anything else collected, tagged `unsupported`, and warned about — never fatal) into an in-memory `Component`/`Field` model, proven end-to-end by 20 process-boundary ctest cases before 1.1.3's codegen consumes it. **1.1.3 (2026-07-22) landed the codegen rung**: `--emit-meta` emits `entt::meta` registration from the detected model, proven end-to-end (compiles + registers) on a fixture via the new `aero_reflect_meta_test`. **1.1.4 (2026-07-22) closed Epic 1.1's DoD**: codegen is now a first-class, incremental build step — `cmake/reflect.cmake`'s `aero_reflect_generate()` wires `--depfile`-driven `add_custom_command(DEPFILE)` per component header plus a machine-generated aggregator, proven end-to-end by a nested-project incremental-rebuild ctest (`reflect-gen.incremental_e2e`) that regenerates on a *transitively*-included header change and no-ops otherwise. R2 is downgraded from an open risk to a closed rung — the reflection generator's harness → detection → codegen → build-integration chain is complete; only the four downstream *consumers* (inspector, serialization, quickjs-ng bindings, `.d.ts`) remain, each its own later task. **Epic 1.2 (Serialization) opened at task 1.2.1 (2026-07-22): the JSON writer generated** — `--emit-json` emits per-component `aeroWriteJson` serializers against the new `engine::reflect`/`JsonWriter` runtime; the second of the four downstream consumers is under way. **1.2.2 (2026-07-22) closed the serialization consumer's JSON loop** — generated readers (`aeroReadJson`, against a new hand-rolled iterative `engine::parseJson`/`JsonValue` parser+DOM) + byte-equal round-trip proven on 3 OSes, closing Epic 1.2's Definition of Done ("component → JSON → component byte-equal"); also closed a latent 1.2.1 defect (an 18-`CXTypeKind` explicit whitelist replaces the old builtin-range test, excluding `long double`/`__int128`/`unsigned __int128`, which had no viable serializer overload). **1.2.3 (2026-07-22) froze the scene envelope**: schema v1 + version gate + strict-envelope/tolerant-payload policy documented in docs/09 and enforced in `aero_reflect`; the four reflection consumers are unchanged — the format layer treats payloads as opaque `JsonValue` objects by design. **The Epic 1.2 close-out audit (2026-07-23) re-verified the serialization consumer end-to-end and hardened three edges (non-namespace-scoped components now skip in `--emit-json` instead of emitting uncompilable code; `parseScene` rejects duplicate component keys on a hand-built DOM; a negative `JsonWriterConfig::indentWidth` clamps instead of throwing) — zero blockers found; the epic is audited-closed (accepted residual debt: R19 + the deferred WARN-text assertions pending the Phase-2 log sink)** **The `entt::meta` and JSON consumers are now proven end to end over the first real engine component (`engine::Transform`, task 1.3.2), not only over test fixtures.** |
| **R3** | **SDL3 dependency concentration** — it is platform + render + (via shadercross) shaders at once; single point of failure | Med | High | The `engine/rhi` wrapper is the escape hatch — treat it as sacred; boundary CI guards; SDL_GPU is otherwise economical and proven |
| **R4** | **SDL_shadercross is still preview** (v3.0.0-preview2, April 2026; re-verified July 2026, third stack pass — unchanged) | Med | Med | **The isolation seam now exists (task 0.4.3):** the frozen `aero_shaderc` CLI grammar, the JSON artifact schema, and `aero_add_shaders()` are the only contracts anything downstream depends on — never SDL_shadercross's own API/CLI/CMake package. The documented fallback (raw DirectX Shader Compiler + SPIRV-Cross calls swapped in behind that same frozen surface) lives in `tools/shaderc/README.md` |
| **R5** | **Scope creep → solo abandonment** — the classic engine-project death | High | High | The non-goals list ([06](./06-scope-and-non-goals.md)) is load-bearing; project rule #2 (every phase ships something usable); realistic 20–32 month horizon; re-plan per phase |
| **R6** | **Two export pipelines** (TS instant + C++ native, ADR-008) double the export surface | Med | Med | Sequence them: C++ authoring is free/early (dogfooding), TS layer is the dedicated build; consolidate both in Phase 5 |
| **R7** | **Cross-platform build pain** (CMake + vcpkg on 3 OSes) | High | Med | CI from commit #1; CMake presets; pinned vcpkg baseline; `main` always green |
| **R8** | **Mobile signing & platform quirks** (iOS/Android) surface late | Med | Med | Deferred to Phase 6 by design; Mac required for iOS; precompiled-runtime model keeps user-side export toolchain-free for TS projects |
| **R9** | **quickjs-ng scripting performance** (no JIT) becomes a gameplay bottleneck | Low | Med | Move hot logic to a C++ ECS system (ADR-007), not a language change; heavy work already lives in C++ |
| **R10** | **Time estimates slip** — part-time solo | High | Med | Estimates are planning aids, not commitments; the deliverable-gate model surfaces slippage early; re-estimate at each phase boundary |
| **R11** | **In-process play-in-editor** (4.7) — a gameplay crash takes the editor down with it | Med | Med | Autosave-before-play (4.7.3: before Play, a scene with unsaved changes is written to a recovery copy under `Library/` and a record that a game is playing, `docs/09` §4.13; a dirty scene whose copy or record cannot be written does not play; a project that opens after a Play that never stopped offers the copy back); scene snapshot & exact restore (4.7.2: Play runs on an identity-exact copy and Stop hands back the original World); separate-process play mode deferred to v2 |
| **R12** | **vcpkg's shared per-triplet `include/` directory limits the "private backend" compile-time boundary** (found in task 0.2.2) — every port installs into one flat `vcpkg_installed/<triplet>/include/`, and every vcpkg CONFIG target's `INTERFACE_INCLUDE_DIRECTORIES` is that same shared root, not a per-package directory. `PRIVATE`-linking a backend library (e.g. `aero_core`'s GLM link, ADR-005) makes a stray `#include` a hard compile error **only** for targets that link no vcpkg package directly; any target that does (e.g. `tests/` → `doctest::doctest`, or a future `engine/platform` → SDL3) inherits the whole shared root and can resolve the "private" backend's headers regardless | Med | Low | Engine layers (which link no vcpkg package directly) get the compile-time guarantee for free — verified for ADR-005/task 0.2.2 with a throwaway probe target, now the permanent `tests/math_boundary_probe.cpp` (task 0.2.3). Test targets and any layer linking a vcpkg package directly do not, and must rely on the textual grep guards docs/04 already specifies — **math's mitigation is now in place**: `.github/scripts/check-math-boundary.sh`, run by the `lint` job (task 0.2.3). SDL (0.3.1) and now **miniaudio (task 0.3.3)** are the second and third PRIVATE flat-root backends the probe bites for — miniaudio's is `tests/platform_boundary_probe.cpp` again (extended, not a new probe), because the *device* lives in `engine/platform`; the *separate* `engine/audio` guard for Phase 3.7's mixer/clip layer was owned by task 3.7.3, and **audio's mitigation is now in place**: `.github/scripts/check-audio-boundary.sh` (prong A, the no-vcpkg property of `engine/assets`/`engine/audio`/`engine/scene_audio`'s CMakeLists; prong B, a miniaudio token ban over both audio roots with **sources included**) + `tests/audio_boundary_probe.cpp`, which links `aero::audio` alone and is the **sixth** probe. That task also **measured a sharpening of this very risk that no sentence here had stated**: the three vcpkg-free targets link `aero::profiling` `PRIVATE`, and `cmake/profiling.cmake` makes that an INTERFACE library carrying `Tracy::TracyClient` — and with it this shared root — whenever `AERO_ENABLE_PROFILING=ON`. `PRIVATE` keeps it off *consumers'* compile lines, but a target's own `PRIVATE` usage requirements apply to its **own** line, so `engine/audio/src/mixer.cpp`'s compile line carries `vcpkg_installed` in `macos-release` and does not in `macos-debug` (read from both `compile_commands.json`). **Every "hard compile error" claim about a vcpkg-free target is therefore a profiling-OFF claim, and any future sentence making one must say in which configurations.** The probe, which links no profiling, is the only compile-time enforcement that survives Release. Separately, task 3.7.3 closed the probes' own rot mode — a vcpkg package silently joining a probe's link line, opened at 0.2.3 and renewed at 0.4.5 §7.1 — with `.github/scripts/check-boundary-probes.sh`, which derives the probe set from `tests/CMakeLists.txt` and states one bounded predicate: a probe may be named by exactly two calls — its own `add_library(<probe> OBJECT …)` and its single `target_link_libraries(<probe> PRIVATE aero::x)` — and **any other command, in any tracked CMake file, naming a derived probe is a violation**. That is an allowlist rather than a list of banned commands, and deliberately so: three code-review rounds each closed the spellings they were shown (`target_include_directories`, `target_compile_options`, `set_target_properties`, `set_property`, the CMake ≥ 3.13 cross-directory append) and left the class open, because CMake has too many ways to reach a target for enumeration to converge. The link call's own shape — one `aero::` library, one `PRIVATE`, one call — is checked separately, and the routes that reach a probe *without naming it* — a directory-scoped include/link command, and the `EXCLUDE_FROM_ALL` spellings, in the registry's own file, any ancestor, or any `.cmake` module those `include()` — are refused separately. That arm is a denylist and is **not** claimed complete: `add_compile_options(-I…)`, a `CMAKE_CXX_FLAGS` mutation, a toolchain file and a preset's cache variables reach the same compile line, the last two from no CMakeLists at all. The ctest case `boundary-probes.probe_compile_line` is what closes the class, by reading `compile_commands.json` and asserting the property directly rather than predicting it. **RHI's mitigation is now in place**: `.github/scripts/check-rhi-boundary.sh` + `tests/rhi_boundary_probe.cpp` (task 0.4.5) — SDL_GPU is the fourth PRIVATE flat-root backend the probe bites for (after glm, SDL, miniaudio). **EnTT (task 1.3.1) is the fifth**: `.github/scripts/check-scene-boundary.sh` + `tests/scene_boundary_probe.cpp`. **quickjs-ng (task 4.1.1) is the sixth**, and the named next case is closed for it: `.github/scripts/check-script-boundary.sh` + `tests/script_boundary_probe.cpp`, the **seventh** probe — covered by `check-boundary-probes.sh` and `boundary-probes.probe_compile_line` with no edit to either, because both derive their probe sets. One structural novelty: `aero::scene_internal` **deliberately** carries `EnTT::EnTT` INTERFACE, so linking it into any boundary probe would silently make that probe vacuous — recorded in the probe's own comment block, and **refused by name** by both 3.7.3 guards since. R12 itself stays **open** in general: future private backends still inherit it, and so does the residual the textual guards cannot reach. **That residual was bounded wrongly three times in this task and is no longer bounded by a list**: it was described as "a contamination that never touches `tests/CMakeLists.txt`", and a `link_libraries()` in that very file was then measured escaping. CMake pushes state into a directory scope through many commands and through a toolchain file or preset cache variables that are in no CMakeLists at all. What reads a fact rather than predicting it is the ctest case `boundary-probes.probe_compile_line` — and it reads exactly **one symptom**, vcpkg's shared include root on a *probe's* compile line: it filters to `*_boundary_probe.cpp` entries, so it says nothing about `EXCLUDE_FROM_ALL` (an excluded target is still configured and still has an entry) and nothing about the three vcpkg-free targets, whose own lines legitimately carry that root in Release; what remains beyond it is a per-probe negative compile, which is what the still-deferred `try_compile` harness would add |
| **R13** | **No ThreadSanitizer in CI** (raised by task 0.2.5) — the Debug lanes run ASan/UBSan (0.1.4), neither of which detects data races. `engine/core`'s job system (0.2.5) is the engine's first genuinely concurrent code, and every future subsystem that uses it inherits the gap: the suite can prove a job graph's *results* are correct while a race silently corrupts state on another machine or another day | Med | Med | Accepted for now — the job system's own internals are thin wrappers over enkiTS, which ships its own test suite, and the public API's contract (build single-threaded, submit/wait on the owning thread) keeps first-party concurrent code minimal. Revisit when the first real consumer lands (Phase 3+, likely `render` or `assets`): a TSan lane is a separate task, cheaper to add once there is concurrent first-party code worth pointing it at. TSan cannot share a lane with ASan. Task 2.2.5 added the second genuinely concurrent first-party code path (after 0.2.5's job system): the editor console's `LogSink` is written from arbitrary logging threads and drained from the frame thread. Its coverage is a stress arm under ASan/UBSan, which detects no races — this strengthens the case for a TSan lane. **Still open; the lane was deliberately not opened here.** |
| **R14** | **In-flight log callbacks are not drained on detach** (raised by task 0.2.4) — `setLogCallback({})` and `shutdownLogging()` clear the *stored* callback but do not wait for an invocation already running on another thread, because the callback is invoked outside the internal lock by design. A record that passed the level check just before the detach can still be mid-callback after it returns, so detaching does **not** make the callback's captured state safe to destroy. ASan-proven heap-use-after-free for the Phase 2 editor-console pattern: a panel detaches, destructs, and a worker-thread record invokes the freed lambda | Med | Med | Documented on the public API at `engine/core/include/aero/core/log.hpp:92-101`. No consumer detaches-then-destroys yet, so it is unreachable today: the only callers are tests, which outlive their callbacks. Until a drain exists the contract is the caller's — keep anything the callback captures (e.g. a `this` pointer) alive until independently certain no in-flight record can still be executing, or synchronize externally. A drain/join was deliberately out of 0.2.4's scope; **decide at Phase 2**, when the editor console panel becomes the first real consumer and can pin down whether the drain belongs at the call site or in `core`. **RESOLVED 2026-07-28 (task 2.2.5)** — at the CALL SITE, by shared ownership, with `engine/core` byte-identical. `editor::LogSinkScope` installs a callback that captures a `std::shared_ptr<LogSink>` **by value**; `logWrite` copies the stored callback under its mutex (`log.cpp:123-133`) and invokes it outside (`:153-156`), so the `std::function` — and every object it captures — is alive for the whole invocation no matter when another thread detaches. Detach-then-destroy is structurally impossible. Proven deterministically by `use_count() >= 2` while installed (`tests/editor/console_model_test.cpp`, case 21) and stressed with 4 concurrent producers under ASan/UBSan (case 24). A drain/join in `core` was **rejected**: it would put a blocking wait into a global logging API on behalf of one consumer, need a reader count or a second lock on `logWrite`'s hot path (every record, every thread), and still not save a consumer that captured a raw `this` — the caller's ownership is what actually has to be right. `log.hpp:92-101`'s warning **stays as written**: it is still correct for anyone who captures raw state, and this task is the worked example of doing it right. |
| **R15** | **CI never opens a real on-screen window** (raised by task 0.3.1) — the platform layer's window + event pump are exercised in CI only under SDL's headless `dummy` video driver (no runner has a display). Real-driver behaviour — HiDPI point-vs-pixel scaling, genuine resize/focus/minimize events from a window manager, DPI changes when dragging between monitors — is validated only by running `samples/phase-0-window` manually, and gets its first automated cross-OS exercise at the 0.5.3 spinning-cube gate | Med | Low | Accepted — the dummy driver covers window lifecycle, the pump's drain/translate path (white-box via `SDL_PushEvent`), and RAII/ASan; the translation is a pure mapping a real driver does not change. The residual is driver-specific window behaviour, inherently a with-a-display concern. Revisit if a real-window bug ships: an Xvfb (Linux) + windowed CI lane is a separate task, cheaper once render exists to make a window worth showing |
| **R16** | **CI's GPU-backed test coverage rests on software rasterizers and runner-image GPU sessions** (raised by task 0.4.2) — Linux uses lavapipe (Mesa's software Vulkan ICD, no real GPU), Windows uses D3D12's WARP software adapter, and macOS relies on the hosted runner VM's paravirtualized Metal session. Any of these could stop being available in a future runner image, or a lavapipe/WARP correctness gap could produce a false pass/fail unrelated to the engine | Med | Low | Mitigated by `AERO_REQUIRE_GPU=1` on all three CI lanes: a missing/broken GPU device is a hard test FAILURE, not a silent skip, so a runner-image regression cannot rot into invisible coverage loss — it turns the lane red immediately. If a lane's software path ever proves unavailable, the pre-decided fallback (spec 0.4.2 D7) is to flip that lane's `require_gpu` matrix value to `0` (skip-mode) in the same PR that discovers it, record the outcome here, and re-check promotion at task 0.4.4. Revisit this row whenever the vcpkg SDL baseline bumps — re-verify per task 0.4.2's own H6 checklist: the `MAX_*` limit constants (`SDL_sysgpu.h`), each backend's `PrepareDriver` video-driver gate, the deferred-GPU-reclamation structure (E13), and the SDR swapchain format set |
| **R17** | **The shader toolchain is a from-source bootstrap outside vcpkg's binary cache** (raised by task 0.4.3) — `tools/shaderc/bootstrap.cmake` clones SDL_shadercross and builds vendored DirectXShaderCompiler + SPIRV-Cross from source into a per-user cache; this is a first-build cost per machine/lane (several minutes to ~20 minutes locally, more on a cold CI runner) that vcpkg's own binary cache does not cover. Two narrower sub-risks: the Windows-vendored build configuration is the one build upstream's own CI does **not** exercise (F4) — a pre-decided contingency exists (switch that lane to prebuilt DXC `v1.9.2602` + `SDLSHADERCROSS_VENDORED=OFF` in the same PR if it fails); and DXIL is emitted with **no post-compile validation/signing step** (SDL_shadercross takes DXC's raw output as-is) — bytes-level validity (the `DXBC` fourcc) is all this task can prove, so *acceptance* by a real D3D12 runtime (WARP) is a named deliverable of 0.4.4's Windows lane. **A third, found-during-review correction**: the spec's F6 claim that the built `SDL3_shadercross` shared library is "self-contained (no dxcompiler runtime file)" is **empirically false** at this pin — `libdxcompiler`, `libdxil`, and `libspirv-cross-c-shared` install as real, separate shared objects alongside it in the prefix's `lib/`, and it is dynamically linked against them (confirmed via `otool -L`/inspecting the installed prefix). macOS resolves this for free via `aero_shaderc`'s own executable rpath (dyld resolves a dependent dylib's `@rpath` against the *loading executable's* `LC_RPATH`), but Linux's `DT_RUNPATH` is explicitly **not transitive** the same way, so `libSDL3_shadercross.so` needed its own `$ORIGIN`-relative install rpath (`CMAKE_INSTALL_RPATH=$ORIGIN` on the Linux sub-configure) to find its siblings — caught by code review before any CI run, not by a red Linux lane | Med | Low | The per-lane `actions/cache@v4` step (keyed on the toolchain SHA, no `restore-keys`) means the cost is paid once per machine/lane, not on every CI run; a SHA bump naturally invalidates the cache rather than silently reusing a stale toolchain. The Windows contingency is pre-decided, not improvised, and is upstream's own Windows CI pattern if taken. The DXIL-signing question is deliberately deferred to 0.4.4 (the real verdict is *acceptance* at `createGraphicsPipeline`/PSO creation under WARP — **not** `createShader`, which only checks the `DXBC` fourcc; 0.4.4's F6 correction) rather than guessed at here — if it rejects, the escalation options (verify the fork's embedded-validator behavior; add explicit validation; fall back to prebuilt DXC's signing `dxil.dll`) are pre-listed in the spec, not invented under pressure. **RESOLVED 2026-07-19 (task 0.4.4, PR #18, merged as `a31773d`): SDL_shadercross's unsigned DXIL IS accepted at PSO creation under D3D12/WARP — the Windows CI lane's `createGraphicsPipeline` passed on real WARP, so none of the escalation options were needed. First-party first-bytecode pipeline creation is now proven green on all three backends (WARP/DXIL, lavapipe/SPIR-V, Metal/MSL).** The from-source bootstrap + per-lane cache held on all three lanes; this row stays open only for the standing per-machine first-build cost. |
| **R18** | **`reflect-gen` uses system-discovered libclang 18, not a pinned artifact** (raised by task 1.1.1) — a contributor's machine or a future CI runner image with a different LLVM major installed parses the engine's headers with a different Clang frontend than the one this repo lints/formats against, which could in principle accept or reject different code than intended | Low | Low | Mitigated by the stable C API (libclang's `<clang-c/...>` headers carry source and binary compatibility guarantees across an LLVM major, spec F3) — `aero_reflect_gen` never includes a C++ Clang/LLVM header, so system-discovery across 18.x is safe by construction; the `find_package(Clang 18 CONFIG)` version match (when it fires) plus the fallback `llvm-config --version` assertion (plan C.3) both fail loud, not silent, on a real major-version drift; explicit per-lane provisioning pins LLVM 18 on all three CI hosts (Linux apt, macOS Homebrew, Windows choco); and `-DAERO_REFLECT_TOOLS=OFF` is the escape hatch for a machine that cannot install LLVM 18 at all. A future deliberate bump (e.g. to LLVM 19+) is a tested, recorded change, never an accidental drift |
| **R19** | **`JsonValue`'s compiler-generated special members are mutually recursive** (raised by the Epic 1.2 close-out audit, 2026-07-23) — destroy, copy, and move of a `JsonValue`/`JsonMember` tree all recurse once per nesting level (exactly the implicit members the `misc-no-recursion` NOLINT concession in `json_value.hpp` covers). Every parser-produced DOM is safe by construction (`JsonParseConfig::maxDepth`, default 256), but the `JsonValue::array`/`object` factories impose no cap, so a pathologically deep **hand-built** tree can overflow the stack on destruction (or copy) — the one non-iterative path in an otherwise deliberately iterative subsystem (parser, DOM re-emitter, and both scene walks are loop-based and stay checked) | Low | Low | Accepted and documented rather than fixed: an iterative destructor alone would be incomplete (copy/move recurse identically), and the full fix forces rule-of-five churn plus NOLINT renegotiation in a settled file, for a call pattern no current or planned code has (scene envelopes are shallow; payloads only come from the depth-capped parser). **Trigger condition for reopening**: any future code path that builds or copies unbounded-depth `JsonValue` trees by hand must first add iterative teardown/copy or a construction-depth cap — revisit this row at that point |
| **R20** | **Multi-viewport (OS-level floating ImGui panels) is deferred** (raised by task 2.1.1, 2026-07-25) — `ImGuiConfigFlags_ViewportsEnable` is left off; only `ImGuiConfigFlags_DockingEnable` is set. SDL_GPU's multi-viewport support is experimental, and enabling it would force the RHI to model ImGui-spawned OS windows plus a per-viewport swapchain each — a real architectural expansion `rhi::Device` does not need for anything else in view. Docking alone (undock/redock/split/tab within the one host window) already satisfies the "dockable panels" deliverable | Low | Low | Accepted: docking-only ships in 2.1.1 and is expected to carry the editor through Phase 2's panel work with no gap in day-to-day usability — nothing so far needs a panel to float outside the main window. **Trigger condition for reopening**: a real workflow need for an OS-level floating panel (e.g. a second monitor holding just the viewport) surfaces; at that point, re-evaluate SDL_GPU's multi-viewport maturity and the `rhi::Device` modeling cost together, as a dedicated task, not a drive-by flag flip. Separately: the editor observes the raw backend event stream (for ImGui's SDL3 backend) through a new generic, void-based `engine::platform::Context` seam (`RawEventAccessor`/`native_event.hpp`) rather than anything ImGui-named — the engine still names nothing ImGui, keeping the dependency-placement invariant intact. |
| **R21** | **quickjs-ng absorbs the time budget's interrupt on two paths `engine/script` cannot reach** (raised by task 4.1.1, 2026-10-22) — the interrupt that stops a script past its budget is an error the script cannot catch, and the backend converts it into an ordinary value in a few places. `engine::script::Vm` keeps every call that converts it `Interrupted` and lets no new JavaScript call start in it, but two paths survive that. (1) **A loop around a `using` block can outlast its budget for good.** When a dispose method fails while another exception is pending, the interpreter wraps both into a new, catchable `SuppressedError` (`quickjs.c:18897-18911`), and the interrupt can be raised at that call's entry poll, before the exhausted stack limit refuses the call. The backend consults the interrupt handler once every 10 000 polls, so a loop whose poll count divides 10 000 meets it at the same point every time. Measured under a 100 ms budget on both macOS presets: `for (;;) { try { using r = res; throw 1; } catch (e) {} }` ran until a 20 s cap killed it at two of four poll offsets, and ended in about 100 ms at the other two. The engine thread stays inside that call. (2) **An interrupt that rejects a promise a handler already waits for stays uncatchable.** The backend reports a rejection to the tracker only when no handler is attached (`quickjs.c:54371-54376`), so nothing clears the object's flag. In a later call the handler receives an error no `catch` takes: throwing it again ends that call `Exception`, and a reaction that passes it on is abandoned (`quickjs.c:54315-54317`), so the rest of that promise chain never runs | Low | High | **Recorded, not fixed, and unowned.** The impact is (1)'s, a hung engine thread; (2) costs one wrong status and a stalled chain. 4.2.1 exposes the bindings; 4.4.1 is the first per-frame caller. **Path (1) through TypeScript, measured (task 4.2.1):** esbuild 0.28.2 keeps `using` as written at `--target=esnext` and with no target at all (its default), and the hang reproduces on that output. At `es2022` / `es2024` or with `--supported:using=false` it lowers `using` to plain `try` / `finally` helpers, and the lowered form ended `Interrupted` at every poll offset tried (40 of 40, both presets). So 4.3.1 inherits: esbuild runs with `using` lowered, and a test proves it. Path (1) stays reachable through a script's own `eval` / `new Function`; path (2) costs one wrong status, never a hang. The wrapper cannot close either path, because the poll counter is private to the backend and the wrapping happens inside the interpreter. Closing both needs a patched backend: a vcpkg overlay port of quickjs-ng whose conversion sites let an uncatchable error propagate, as `promise_reaction_job` already does. That would be the project's first patched dependency, so it is a decision of its own, and the defect is worth reporting upstream either way. `VM57` pins (2) as it stands and is meant to go red when such a patch lands. **The tsconfig `target` does not lower it (task 4.2.2, measured):** esbuild 0.28.2 ignores the `target` of a `tsconfig.json` for syntax lowering, so the template's `ES2023` changes nothing here. Only the command-line `--target=es2022` / `--target=es2024` or `--supported:using=false` lowers `using`, and R21 therefore stays 4.3.1's command-line constraint. **Met by task 4.3.1:** the editor's esbuild command line lowers `using` (`--target=es2023 --supported:using=false`); `ST22` checks the output textually, before it evaluates anything, and evaluates the R21 loop shape to `Interrupted` under a 100 ms budget. **4.4.1, the first per-frame caller:** a hook reaches path (1) only through a script's own `eval` or `new Function` (4.3.1 lowers `using`), and path (2), a wrong status in a later call, faults that one instance under `ScriptSystem`'s failure policy. No patch |
| **R22** | **quickjs-ng 0.15.1 can leave a module reachable by name that points at freed memory, or link one module twice** (raised by task 4.1.2, 2026-10-22) — both measured in standalone programs against the installed port. (1) When a module's compile fails while it resolves its imports, the backend frees that module and nothing it loaded (`quickjs.c:37411-37415`: "should free all the unresolved dependencies"). A dependency that imported it back — a cycle — has already recorded its address and stays listed under its own name, so a later import that finds it links through freed memory: a SIGSEGV, or `Assertion failed: (m->status == JS_MODULE_STATUS_UNLINKED)` in `js_inner_module_linking` (`quickjs.c:30684`), with the port's Debug variant, and silently wrong linking with its Release one. (2) A link that fails after binding one import resets the module to unlinked without undoing the binding (`quickjs.c:30873-30878`), so linking it again counts the binding twice: `Assertion failed: (list_empty(&rt->gc_obj_list))` in `JS_FreeRuntime` (`quickjs.c:2348`) in Debug, one leaked block in Release | Med | High | **Mitigated in `engine/script`, not fixed in the backend.** Every module a failed load or link attempt created is retired under a new generation name (`<path>?gen=N`), so the backend never finds it again; a dynamic `import()` is linked by the engine itself before the backend sees the module's name, so no module is linked twice. ML23 and ML24 reproduce both shapes through the VFS on every lane. An embedder without the rule meets (1) with an ordinary missing file inside a cycle; the defect is worth reporting upstream. 4.3.2 re-measured both shapes on its bytecode path, where the reader resolves imports while reading (`quickjs.c:39136-39144`): both reproduce through `JS_ReadObject`, and the load-time rename retires a bytecode module exactly as a JavaScript one (BY33, BY34) |
| **R23** | **quickjs-ng frees a context's modules while objects outside it still hold module values** (raised by task 4.1.2's code-review round, 2026-10-23) — `JS_FreeContext` frees every module of the context unconditionally (`quickjs.c:2714`). When a module's top-level await is still pending at teardown and something still refers to that evaluation — a resolver a global or a module binding keeps, an importer awaiting it, or an `import()` of it — the await's reaction functions hold module values (`quickjs.c:31377-31379`, `:31030-31035`). The collector releases those functions after the module is gone, and each release decrements a count inside the freed module (`:6208`, `:6803`). Measured on both variants of the 0.15.1 port: five shapes, every one an abort at `quickjs.c:6779` once freed memory is poisoned, and silent corruption of whatever reuses the block otherwise. It is bellard/quickjs #280, fixed there on 2025-06-28 by letting a module outlive its context. quickjs-ng 0.17.0 still frees the modules (`quickjs.c:3073`) | Med | High | **Mitigated in `engine/script`, not fixed in the backend.** `Vm::shutdown` makes the VM's allocator hold every block the backend releases, from `JS_FreeContext` until `JS_FreeRuntime` returns, so the late writes land in memory the VM still owns. They are counted in `VmTeardownReport::writtenAfterRelease`. A block the backend hands back a second time — released, or reallocated — is absorbed and counted in `repeatedReleases`. The allocator answers the backend's size query with 0 for a held block, because the backend asks it before every release (`quickjs.c:1666-1669`). None has been measured. The hold costs about 4 ms on a full 64 MiB heap and no memory of its own. ML52 reproduces the shapes on every lane and VM61 pins the hold. Every other case asserts a zero count. A quickjs-ng report citing #280 is owed. If a port bump takes the fix, ML52's counts go to zero and tell |
| **R24** | **quickjs-ng can compile past a bytecode buffer that failed to grow** (raised by task 4.1.2's code-review round 3, 2026-10-25). The bytecode buffer records a refused growth and drops later writes. The only place that reads that record is `get_prev_opcode` (`quickjs.c:23358`), which an assignment's lvalue check calls. A compile whose lost growth no assignment follows therefore succeeds, and `resolve_variables` decodes the truncated buffer (`:34336`, `:34478`): a SIGBUS or SEGV, or `heap-buffer-overflow` with an instrumented backend. It is reached by `evaluateScript`, `evaluateModule`, `import()` and a script's own `eval()` and `new Function()`, under a heap filled to within a few hundred bytes to about 2 KB of its limit. Repro: `f()` compiled after a 1 MiB fill (`exp-review3/review3.cpp`, `compilecrash*`). quickjs-ng 0.17.0 has the same structure (`:23992`, `:37046`) | Low | High | **Recorded, not fixed, and unowned**, as R21 and R23. Script code reaches it through `eval()`, so no engine-side wrapper can close it. The backend fix is one check: refuse to create the function when `dbuf_error(&fd->byte_code)` holds, before `resolve_variables`. That makes the backend the project's first patched dependency, a decision of its own, together with R21 and R23. An upstream report is owed. The tests that sweep compiles near the limit are kept off it by construction: each source's bytecode growths are followed by an assignment (task 4.1.2 §O1). **4.3.2 widened it**: one refused allocation can also hang the compiler in `resolve_scope_var` (`quickjs.c:33053-33067`; 12 of 858 points in Debug, 12 of 526 in Release), abort on two assertions, or return a module while an out-of-memory error is pending (89 / 55), and `JS_WriteObject` can return a truncated buffer with a valid checksum (21 of 64 / 12 of 48). The cook's three checks and its read-back catch every bad output measured; the crash and the hang stay unfixed |
| **R25** | **quickjs-ng 0.15.1 compiles and matches the regexp `v` flag wrongly** (raised by task 4.2.2's spike, 2026-10-28) — the engine accepts the flag and gets the result wrong. Measured against Node 24: `/\p{L}/v.test('A')` is false (Node: true), `/[[a-z]--[b]]/v.test('a')` is false (Node: true), and `/[\p{L}--[a-z]]/v` is a `SyntaxError` (Node: compiles and matches). Duplicate named groups and regexp modifiers are `SyntaxError`s as well. A script that uses any of them runs, and takes the wrong branch without saying so | Low | Med | **Mitigated in the editor, not fixed in the backend.** The tsconfig the editor writes sets `target` `ES2023`, under which the TypeScript compiler refuses the `v` flag (TS1501), so a script author sees the error before the VM runs it (`typescript.broken` pins it). A script that does not go through that tsconfig, and a script's own `new RegExp(…, 'v')`, are not covered. Owned by the same **unowned patched-backend handoff** as R21, R23 and R24: a port bump or a patched backend that fixes the flag lets the template's `target` rise. An upstream report is owed |
| **R26** | **An entry path spelled in decomposed (NFD) Unicode is not found by esbuild on APFS** (raised by task 4.3.1's spike, Q7) — the operating system opens the file, esbuild answers `Could not resolve` and exits 1. The editor hands esbuild the project-relative path the asset database holds, so a script whose folder or file name was written decomposed reports that error as a failed script | Low | Low | **Known limit, not fixed.** An NFC spelling transpiles (`ST18`, a name with a space and non-ASCII characters) |
| **R27** | **Module-level state in a shared `util.ts` is copied into each bundle, not shared** (task 4.3.1, D1) — esbuild bundles every script with its imports into one module, so two scripts that import the same file each carry their own copy of its top-level variables. A counter or cache kept at module level in a helper is per script, not per project | Med | Low | **A documented semantic of the one-bundle-per-script design, not a defect** |
| **R28** | **A new file that would change how an existing import resolves is not noticed** (task 4.3.1) — adding `util.ts` beside an existing `util.js` that a script already imports as `./util` changes what esbuild would pick, yet the script's record lists only the files it read last time. The script is re-run when it or one of its recorded inputs changes, not when a file appears | Low | Low | **Known limit, not fixed.** Saving the importing script re-runs it. A failed record is the exception: it also keeps a fingerprint of the asset tree's path set, so creating a missing file retries it |
| **R29** | **An input the asset database does not hash is recorded with no hash, and its script re-runs at every scan** (task 4.3.1) — a hidden file imported by a script has no content hash in the scan, so its record entry can never compare equal; and on a case-insensitive file system an import spelled in another case than its file (`./Util` for `util.ts`) is listed by esbuild 0.28.2 under the import's spelling, which the scan does not hold (measured on APFS; esbuild also warns `different-path-case`, so the warning repeats at every scan until the case is fixed) | Low | Low | **Known limit, not fixed.** The cost is one esbuild run per such script per scan (`ST36` pins the casing trigger on macOS). A case-folding lookup is not the fix: it would silence the only signal that the import does not resolve on a case-sensitive host. Each re-run rewrites byte-identical artifacts, so a hot reload (4.4.x) must key on content or on the record, never on a rewrite. Since 4.3.3 the engine keys on content: `Vm::loadScript` compares a file's bytes with those its class was compiled from and answers `Unchanged` on a match, running and logging nothing (HR9), so any reload trigger is safe |
| **R30** | **A quarantined esbuild never exits** (found by task 4.3.1's spike, Q1) — a binary carrying `com.apple.quarantine` does not fail to start, it hangs, so the exit code that normally reports a problem never arrives. The binary the build copies beside the editor carries no such attribute; one supplied through `AERO_ESBUILD_PATH` might | Low | Low | **Bounded, not prevented.** The 30 s run limit kills the child and logs the one error that names the binary's path. Checking the attribute before spawning would add a per-OS branch beside `currentHostOs()`, so it is not done |
| **R31** | **An out-of-memory inside quickjs-ng's `JS_ReadModule` crashes the reader** (raised by task 4.3.2's spike, 2026-10-30) — the reader stores each entry count before it allocates the array (`quickjs.c:39119-39193`), and `js_free_module_def` walks that count (`:29684-29725`), so a refused allocation leaves a module whose free walks memory that was never allocated. Two smaller defects are recorded with it: the backend's checksum has no arm for a remainder of four, so the last four bytes of such a payload are never summed (`bc_csum`, `:37806-37829`; the container's payload hash covers them), and `JS_ReadBigInt` leaks on a failed read (`:38792-38837`, reachable only through a hand-made file) | Low | High | **Mitigated by the headroom guard, not fixed in the backend.** A read starts only with 64 KiB + 48 x the payload free. The densest read measured, a module of tagged templates, is 33.7x its payload in Release and about 40x in Debug; every other shape measured reads at 1.3-9.6x in Release, an export list of short aliases the highest (about 11x in Debug); BY24's four ratios per preset are recorded at the fix commit's gate (macos-debug / macos-release: one-line module a fixed 2.5 KB over 69 bytes, one ~200 KB function 1.27 / 1.27, exported small functions 5.46 / 5.33, tagged templates 39.93 / 33.74). The cost: a fresh 64 MiB VM reads at most about a 1.3 MiB payload (about 1 MB of JavaScript), where the JavaScript path reads up to the heap limit. Not covered: a system allocation failure inside a read; and a read of bytecode with static imports, whose imports load between the reader's first entry array and its other three (`quickjs.c:39121-39154`), so a nested load that succeeds with too little room left crashes the reader whatever the multiple. The product cook refuses imports, so only test-seam or hand-made bytecode reaches it. Joins the unowned patched-backend handoff; an upstream report is owed. A BY24 ratio above 43 on any lane is a finding, and one above 48 is BY24 red: re-measure the template family and raise the multiple |
| **R32** | **A module nested in a bytecode payload under a name other than atom #0 is listed by the reader and later imported without the loader** (found by task 4.3.2's second code-review round) — `JS_ReadObject` lists every `BC_TAG_MODULE` it meets, at any depth, as an array element, an object property or a function's constant-pool entry, whether the root is a module or not (`quickjs.c:29652`, `:39029-39034`, `:39569-39575`). The loader renames atom #0 only, so a module nested under another name stays listed under that name, and a later `import` of the name resolves to the listed module before the loader is called (`quickjs.c:30031-30037`); retiring the container's own key does not reach it. A module nested under atom #0 is closed on both arms: when the payload is not a module (BY36) and when the read fails after listing it (BY37), because any read that started retires the key. The residue (a module nested under another name) stands | Low | High | **Recorded, not fixed.** Reachable only through a container this build did not cook, and the loader's checks defend against damage, not against a hostile writer (docs/09 section 16.0; `quickjs.h` warns that adversarial bytecode can corrupt memory). Owned by 5.1.1, whose pak mount is the first reader of containers this build did not cook |
| **R33** | **The import cap's 8 KiB per level is a C-stack budget measured on macOS alone** (raised by task 4.3.2's CI run `41060944618`) — `maxImportDepth = stackLimitBytes / 8 KiB` admits a chain only while one level's frames (seven of the backend's, three of the engine's) stay under 8 KiB on every lane; past that the backend's own stack check refuses a chain the cap admits, a `CompileError` "Maximum call stack size exceeded" in place of the cap's `LoadError`. At `8191af2` the loader's bytecode branch grew `compileModule`'s frame by about 1.4 KB per level in Debug (6624 B against `main`'s 5216 on macOS) and ML35 failed on Windows Debug (MSVC, ASan) alone; from ML35's pass at `main`, MSVC Debug was already within `F/64` of the budget there, `F` being the stack below the first level. | Low | Low | **Mitigated; not measured off macOS.** The three engine frames hold only what is live across the nested compile (`.claude/rules/scripting.md`): a level is 3904 B in Debug and 1040 B in Release on macOS arm64, against 5216 / 1024 at `main`. ML35 on all six lanes is the witness; the MSVC and GCC figures are unmeasured and need a Windows or a Linux machine (a test backend's `fileSize` frame address, level by level). If a lane nears 8 KiB, the next frame to shrink is `loadModule` (1376 B in macOS Debug); a larger budget is the last resort, since it shortens every chain the cap admits. |
| **R34** | **A call interrupted inside a promise executor leaves its rejection's reaction job for the VM's next call** (found by task 4.3.3's first fix round, 2026-10-31) — when a call's time budget ends inside a `new Promise` executor, the call skips its job drain, so the rejection's reaction job stays queued, and the VM's next call of any kind runs it first and answers `Exception` (`script: <file>: uncaught InternalError: interrupted`). A corrected `loadScript` that happens to be that next call is refused and remembers its bytes, so it answers `AlreadyRefused` until they change. It predates 4.3.3: 4.1.1's budget design, and `evaluateModule` behaves the same | Low | Low | **Accepted and documented, not fixed (4.3.3).** HR33 pins it: the executor body's next call is `Exception` with exactly that one ERROR, and a thenable body's next call is `Ok` with no record. 4.3.3 makes no VM-core change; the fix is an unowned handoff, revisited when 4.7.4's play loop exists. **4.4.1:** after any call that ends Interrupted, `ScriptSystem` makes one empty `evaluateScript` named with that script's path, so the left-over job answers for the script it came from and faults no other instance (LC17, LC38). The VM-core fix stays unowned |
| **R35** | **A source-mapped frame can name the wrong line, because quickjs records a position only at some operations** (raised by task 4.3.4's spike, 2026-10-31) — quickjs-ng 0.15.1 records a frame's position only at `new`, a call, a binary operator, `throw`, an expression statement and a destructuring or `for-of` close, so a frame can name its function's first line or the previous loop iteration (five of the spike's measured frames did, before any map). The source map translates that position faithfully, so the `.ts` line is as wrong as the JavaScript one; the file and the function name stay right. A stack also holds at most 10 frames (the VM fixes `Error.stackTraceLimit`), so a deeper one loses its outermost frames | Med | Low | **Accepted and documented, not fixed (4.3.4).** The validation page lists both under "known and expected". A fix is a quickjs-ng patch that records more positions (R21's family), owned by no task. **A sibling, found by 4.4.1's spike (Q6):** a frame inside a throwing class-field initializer names line 0, a shape apart from the positions above; recorded, not fixed |
| **R36** | **Nothing of a script generation is freed before its VM is torn down** (raised by task 4.3.4's plan, 2026-10-31; the module half measured by 4.3.3) — every reload keeps the old generation's module, about 4.3–4.5× its bundle plus about 3 KB of heap (4.3.3, in Release: a 64 MiB VM held 8 632, 1 532 and 165 reloads of 1, 9.4 and 93 KB bundles), and since 4.3.4 its source map, outside the heap: the map's bytes (about 2.4× the bundle) until the generation's first error, then 16–20 bytes per decoded segment. The heap limit refuses one map larger than itself, never the sum, so a long hot-reload session grows with its reload count and nothing else bounds it | Med | Low | **Accepted and documented (4.3.3, 4.3.4).** A new VM is the full reset, and `ScriptLoadResult`'s heap figures let 4.7.4 warn before a full heap. A `VmStats` figure for map bytes is 4.7.4's to ask for if its play loop shows pressure |
| **R37** | **A script recursing past about 50 levels from a hook fails in Debug builds only** (decided by task 4.4.1, 2026-11-01) — from `onUpdate` the deepest recursion is 56 calls in Debug and 535 in Release at the 512 KiB default stack. The engine's frames below a hook cost nothing measurable, and a realistic hook chain uses 4 / 5 frames' worth. Release recursion from global code reads 536 against 4.1.1's 544; the cause was not investigated | Low | Low | **Accepted (4.4.1, D8):** no larger default stack (above 512 KiB, Windows' 1 MiB main thread needs `/STACK`), no `/STACK`, and no optimised Debug backend (it would cross MSVC's Debug and Release runtimes for one port, unmeasured). Editors and exported games run Release builds. Revisit when a real script needs deeper recursion in Debug |
| **R38** | **Windows' DirectInput driver can stall a real-driver gamepad start-up for up to a minute** (raised by task 4.4.3's spike, 2026-11-03) — SDL's own comment (`joystick/windows/SDL_dinputjoystick.c:407-411`) warns that DirectInput's initialisation can take a minute with no controller attached. A Context with `GamepadDrivers::System` starts that driver; `VirtualOnly` sets `SDL_HINT_JOYSTICK_DIRECTINPUT` to `0` and skips it, and no CI lane runs `System` on Windows (GP22 runs it on macOS only). Not measured: no Windows host has run it, and since 4.7.1 the editor's own Context starts `System` on every OS (`main.cpp`) | Med | Med | Time `System`'s Context construction on the Windows validation pass, with and without a pad. If it stalls, the editor (4.7.1) and the runtime (Phase 5) can turn DirectInput off through the hint, at the cost of the pads only DirectInput reads |
| **R39** | **BS8 can go red on Windows on a branch that touches nothing near it** (raised by task 4.4.4's CI, 2026-11-05) — BS8 (`blender_service_test.cpp:635`) reopens a child's log for a truncating write right after `ToolProcess`'s destructor. The destructor force-kills and destroys with no wait (`tool_process.cpp:78-80`), which on Windows is `TerminateProcess` (`SDL_windowsprocess.c:561`), and the child holds the log through the handle it inherited from `SDL_IOFromFile`, opened by `CreateFileW` with share mode 0 (`SDL_iostream.c:126-128`). A reopen while that handle lives fails, and `writeBytes`'s REQUIRE reads false (`:118`). Seen once: PR #135's run `42014951944`, attempt 1, Windows Release, one case of 2540; Debug passed in the same job, attempt 2 passed with no change, and none of the six earlier failed runs checked names BS8. The cause is read from the source, not reproduced: no Windows host is at hand | Low | Low | A red on this case alone, on a first attempt, is this race: rerun the failed job once, and treat a second red as a defect. The fix is its own small change (an unowned handoff below): wait for the child after the kill in `reset`, or give BS8's reopen a bounded retry |
| **R40** | **A game component's storage leans on two private EnTT virtuals** (raised by Epic 4.5, 2026-11-08) — `World::registerComponent<T>` gives a game's own type a `RuntimeStorage` (`world.cpp`), a storage sized at run time that overrides two of EnTT's private virtuals so it can live in the registry beside the typed pools. A version `static_assert` fences the pinned EnTT 3.16, so a bump fails to compile rather than misbehaving. A run-time pool id can also collide with a later typed pool, at about 2^-32 per pair. That is reachable only through a typed registration made after the World is built, which only tests do. MSVC and GCC first compiled and ran it on PR #136's CI, green | Low | Med | An EnTT bump re-reads the two virtuals, re-runs RG1–RG18 and re-measures the pool-id walk before the `static_assert` moves. Never widen the fence to a version range |
| **R41** | **kubazip's upstream can move under the pin again** (raised by #141, 2026-11-29) — upstream rewrote `kuba--/zip`'s history and re-pointed both `v0.3.14` and `v0.3.15`, so the baseline's port named a hash GitHub no longer serves and every cold configure failed at kubazip, an assimp dependency. `cmake/vcpkg-ports/kubazip/` pins `9aa49a35` by commit id, a commit `master` reaches today, whose tree (`104cbe5f`) is the one `0230fd90` held. A second rewrite, or a commit archive whose bytes change (GitHub does not promise them stable), fails every lane the same way, and GitHub removes an Actions cache unused for seven days, so a quiet week makes the next run cold | Low | High | **Mitigated by the overlay; nothing watches upstream.** A configure that fails on kubazip's hash is this risk: re-hash the archive, compare its tree with `104cbe5f`, and re-pin. The overlay goes only with a baseline bump to vcpkg `504152f3f` (2026-11-21) or later, which moves kubazip to 0.3.15, a different source (`.claude/rules/build-and-guards.md`) |
| **R42** | **A full-screen start can be revealed by its fallback rather than its enter event** (raised by F.2.1, 2026-12-09) — on macOS a full-screen start stays transparent until its window's enter or leave event, or until the first event pump 3000 ms or more after the first, which logs `platform: window <id> did not enter full screen within 3000 ms of the first event pump` (`engine/platform/src/full_screen_reveal.hpp`). A refused transition sends no event (`SDL_cocoawindow.m:1437-1440`) and has never been provoked, and no test tier can make a window transparent: WN11, WN12, WN14 and WN15 pin the fallback's gate and its wiring, not its effect. The 3000 ms is about twice the longest gap measured from the first pump to the enter event, 1486 ms under two permission prompts (spike 2). Story 2's demo ran past it once on 2026-12-09: a first launch under the same two prompts logged the WARN, and the window then entered full screen. What showed between the reveal and the enter event was not recorded | Med | Low | **Accepted (F.2.1's G13 and G14).** The fallback never leaves a window invisible, and a reveal before the transition shows at worst the windowed window the transparent start exists to hide, until the transition runs. The WARN on a start with no permission prompt pending is this risk: measure that start, with Tracy or a recording like row 1's, before changing the 3000 ms, and never time the fallback from the show |
| **R43** | **The duplicate-GUID repair can hand an asset's identity to a copy of it** (raised by F.3.1, 2026-12-14) — 3.1.1's D9 repairs a GUID claimed by two sidecars by path order: the first claimant in byte order keeps it, and the other gets a new GUID at the scan. A folder copied with its sidecars outside the editor (in the file manager, or by a script) therefore leaves the identity with whichever path sorts first, which can be the copy. Every scene reference to the original then resolves to the copy. It predates F.3.1 and has been measured nowhere. | Low | Med | **Open; no task owns it.** F.3.1's drop cannot cause it: a dropped `.meta` is never copied, at the top level (DF14) or inside a folder (DF16), so each dropped asset gets a new identity (its spec's D20). A copy made outside the editor still can. A repair that keeps the original's identity needs a way to tell which claimant is the original, which nothing records today; it belongs with the GUID-preserving import handoff below. |

---

## Open decisions

Decisions deliberately deferred until there is data or the relevant phase arrives.

| Decision | Decide at | Notes |
|---|---|---|
| **Render architecture: forward+ vs deferred** | Phase 8 | With real Tracy profiling data — not before |
| **Long-term editor UI: ImGui forever?** | Phase 8 | ImGui is right for v1; revisit only with evidence |
| **Migrate to native C++26 `std::meta` reflection** | When MSVC ships support (~2027–2028) | `reflect-gen` output boundary designed for this swap (ADR-004) |
| **Spatial audio: Steam Audio / Resonance** | Phase 5+ | Optional HRTF/occlusion layer over miniaudio (ADR-006) |
| **Math backend: RTM instead of GLM** | If profiling shows GLM cost | Swappable by design (ADR-005); no engine changes needed |
| **Split Phase 3 into 3a/3b** | Start of Phase 3 | It is the largest phase (3–5 mo after the July 2026 additions); natural cut: 3a = 3.1–3.3, 3b = 3.4–3.7 |
| **HUD-text mechanism for the Phase 5 game** | Task 5.5.3 | Planned: editor-baked msdf atlas → engine-internal textured quads; formalized into the real text system at 7.3 |
| **Tilemap import format (JSON vs Tiled subset)** | Task 7.2.2 | Record the choice here when taken |
| **Transform world-matrix caching / dirty tracking** | Phase 2+ (first editor viewport, or 1.4.x profiling with Tracy data) | Requires a change-detection mechanism first (setter discipline, an explicit `Dirty` tag, or entt signals through the seam); until then `worldMatrix` recomputes on demand — the only correct option while components are mutated through bare `get<T>()` pointers |

---

## Unowned handoffs

Work a task found, measured or declined that no task in `docs/tasks/` owns yet. The list moved here from
`CLAUDE.md`'s state block on 2026-10-26, where a pointer to this section remains.

**ONE HUNDRED AND EIGHTEEN UNOWNED HANDOFFS — one per bullet below; re-count the bullets, never the headline.** It read
"NINE" over a list that already held thirteen, because two "smaller" items, the exposure clause and
`FillMode::Line` were never counted. Handoffs recorded in their own paragraphs in `CLAUDE.md`'s state block (fact
4's four permitted cases, the inspector-row gap, the closed `File` section, E.1.1's fired thick-line handoff) are
not repeated here.

- **Asset-browser keyboard shortcuts (F2, Del)** — E.4.3 dropped both bindings AND their accelerator text:
  the gating needs a THIRD condition (`!io.WantTextInput`, because the browser's header carries an `InputText`
  search box), nothing in `tests/` can press a key, and there is no key-binding registry. E.6.2, the nearest
  candidate, built no registry (its D23), so nothing in the roadmap claims it.
  E.5.2's Create entries have no shortcut either. **E.6.3 found that condition too weak**
  (`imgui_widgets.cpp:5656-5660`): `WantTextInput` is set only while a field is ACTIVE, and Enter or Escape leaves
  the field holding `NavId` — the opening through which a Backspace after Enter deleted the Hierarchy's selection
  (the code-review round's finding 20). The gate that holds is the Hierarchy's latch (`.claude/rules/editor.md`, "A
  SELECTION SHORTCUT BESIDE A TEXT FIELD…", `I339`). Since F.1.3 a case can press a key (`I443`,
  `.claude/rules/tests.md`), and its Edit ▸ Delete and Edit ▸ Duplicate act on entities only, so neither binding is
  claimed.
- **Richer undo labels** (`Move Cube` rather than `Transform`, the mock's wording) — E.6.2 shows the existing labels
  verbatim by decision; a label is the command layer's, and nothing owns renaming them.
- **Spot and point shadows** — the shadow pass is directional-only (3.6.2); Phase E's non-goals name
  cascaded/soft shadows as 8.2.1's, and nothing owns omni or spot shadow maps.
- **A MIP CHAIN for E.2.3's icon atlas** — a 2.91x minification mitigated by a 4-texel minimum feature
  size; `Device::uploadTexture` already takes a mip level, so it is a downsampler and three lines.
- **Muting the point/spot lights the bridge TRUNCATES** — safe the day `RenderView` can report which survived.
- **A preview carrying the scene's POINT and SPOT lights** — excluded at E.2.4: a lamp lights a sphere at the
  origin by where it happens to sit, which predicts nothing about the material.
- **Exposure as a scene or camera property.**
- **A `meshIndex`-aware model pick** — needs a reflectable "sub-asset" annotation or a component-aware row;
  likely first customer 4.7 or E.5.x.
- **`AERO_ASSET(text)` and a `Text` reference** (E.3.3) — ONE edit to `assetKindIsDraggable` and three tests
  (`DR10`, `AR5`, `MP1`) the day a script component wants a `.json`.
- **A "reveal in browser" verb** from the picker or the row (E.3.3) — E.3.2's file-open handoff from the other
  side, needing the same new `ActionKind`.
- **`FillMode::Line` / wireframe-of-meshes** (fact 3 above), and with it a viewport shading mode (the mock's
  `Shaded`, declined by E.6.3's D13: no shading mode exists to name).
- **A case-only rename done OUTSIDE the editor (measured at E.4.4)** — on a case-insensitive volume the scan
  re-attaches `Wood.png` to the old GUID from `wood.png.meta`, the write of `Wood.png.meta` collides with that
  sidecar, and the record stays `Invalid` with a nil GUID on every scan. Pre-existing 3.1.2 / E.4.3 behaviour;
  only `deleteOrphanMeta`'s existence test keeps that last copy of the GUID from being deleted.
- **A project-level ignore file** (`.aeroignore` or a `project.json` key) — a format, a parse, an error
  catalog and a watcher interaction (E.4.4).
- **A directory roster** — `__MACOSX`, `node_modules`, Blender's `backup/`; `isDirectory` is the first term of
  both the browser predicate and the scan's bucket loop, so it is a traversal decision (E.4.4).
- **vim / emacs swap and auto-save files** — dot-prefixed, so already hidden on macOS and Linux (E.4.4).
- **A bulk "delete all orphaned sidecars" action or a distinct Issues category** for sidecars of now-ignored
  files — E.4.4's row 2 judged 40 of them usable, and tedious to delete one click at a time.
- **A thumbnail key that covers its DEPENDENCIES** (E.4.5) — a texture edit does not refresh a material's
  picture (R4); Reimport All refreshes only a tile NOT drawn in the frame its clear runs.
- **A quiet `parseMaterial` mode** (E.4.5) — a hand-edited file's unknown-key WARNs pass through once per card
  read and once per render; a `reflect` change.
- **A third thumbnail producer** (mesh, scene, audio waveform) — a third `ThumbnailSource` enumerator, a store
  and one `releaseKey` line (E.4.5). The scene's picture is F.3.5's; the mesh and the audio waveform stay unowned.
- **A persisted thumbnail store under `Library/`** (E.4.5) — F.3.5 persists scene pictures only; material and
  texture thumbnails are still rebuilt every launch.
- **An Apply that refreshes the browser without the watcher** — declined at E.4.5: an Apply reaches the
  browser through the watcher, as every asset kind's edit does.
- **The Delete log line's trash path** (found on E.5.1's macOS pass) — it prints `Library/Trash/1` while the
  directory on disk is `0001`: E.4.3's sequence number printed unpadded. Cosmetic; one format specifier.
- **A typed create as a CHILD of the right-clicked row** (E.5.2) — needs a local-transform rule.
- **Placement by a surface raycast** (E.5.2).
- **Click-to-place in the viewport** (E.5.2).
- **Uniquified names** (`Cube (1)`) (E.5.2).
- **`AERO_LABELS` with spaces** (E.5.2).
- **Create ▸ Audio and ▸ Environment** (E.5.2 D8).
- **A Tested debug-line producer off the ground plane** (E.5.2).
- **A sheet macOS puts ON a still-open panel leaves the panel itself un-key** (#118's rows 6 and 12) — its
  "replace?" alert closed with Escape, its Go-to-Folder sheet closed with Return: the panel then ignores keys until
  clicked. No result exists while the panel is open, so the editor cannot act; SDL exposes no panel handle.
- **A held Return past the auto-repeat delay may answer a modal raised after a keyboard-closed panel** (#118 row
  15, unverified) — SDL never saw the press, so the repeat arrives as a fresh one. Hardware-only to measure.
  E.6.4's New Project dialog is a second surface (Browse's picker closing onto the open dialog); its row 25 is N-E
  too — a synthetic autorepeat stand-in never reached the picker, and no project was created in either attempt.
- **Report the keyboard-close case upstream** (libsdl-org/SDL) — #12684's fix reactivates the app but cannot recreate
  a key window that never existed; the editor's gate retires itself if SDL hands the focus back.
- **reflect-gen's `parseRangeToken` hex-`F` quirk** — `AERO_RANGE(0, 0x2F)` reads as 2; latent.
- **`THUMBNAIL_EDGE_TEXELS` 128 → 256** (with the resident budget halved) **if** E.6.1's row 9 judges 128² too
  soft at 2× — a judgement no 1× display can make.
- **`PREVIEW_MAX_EXTENT` 512 → 768 if E.6.1's row 10 does** the same for the Material preview.
- **FreeType hinting at 1×** (E.6.1 D5), on a named legibility complaint — stb_truetype rasterises today.
- **A light theme, a user theme file, a per-user UI-scale preference** (E.6.1) — `editor_prefs` is their home;
  `EDITOR_THEME` is one constexpr value today.
- **A CJK / emoji fallback face merged after Plex** (E.6.1) — user text in those scripts draws `U+FFFD`.
- **Licence notices shipped beside a PACKAGED editor binary** (E.6.1 D24) — Plex's OFL and Lucide's ISC/MIT
  texts live under `editor/third_party/fonts/` only.
- **A theme decision for `ImGuiItemFlags_MixedValue`**, the day a multi-selection edit draws one (E.6.1 D13).
- **ImGuizmo's hit tolerances above a 100 % UI scale** (E.6.1 R7) — library literals, deliberately unscaled.
- **The mock's axis hues, across all four consumers at once** (E.6.3 D3, declined) — the gizmo, the grid's world
  axes, the view-axis widget and the Inspector letters share ONE identity colour; moving it re-opens E.1.2 / E.1.3 /
  E.1.5 / E.3.1's validation rows and moves `TH2`, `AX1`–`AX3` and `I143(c)`.
- **A stacked axis row (label above, under a width threshold) or values at `smallSize`** (E.6.3 D5) — the two ways
  to win back the risen axis thresholds; the Directional Light still clips at the 1280 launch default.
- **The axis row's last digit draws over its unit's 1-point outline in a narrow band** (E.6.3's row 7, UI scale 1,
  this task's own layout) — for `0.000` from the content width where the digit's stroke enters the border (266 / 279
  / 316, Cube / Main Camera / Directional Light) down to where its ink is first cut, 4 points lower (262 / 275 / 312);
  for `123.456` from 310 to 307. Between the two the digit hides the outline, because the frameless drag's value
  region runs to the unit's outer edge (`inspectorAxisLayout`: `valueWidth = unitWidth - valueX`), where
  `RenderTextClipped` clips — the clip every framed ImGui drag uses (`imgui_widgets.cpp:2805`,
  `RenderTextClipped(frame_bb.Min, frame_bb.Max, …)`), so a stock `DragFloat` draws over its own border the same way.
  Ending the value region inside the border closes it, and moves every threshold above.
- **No `Clear` on the Inspector's reference rows in a 640-wide window** (E.6.3's row 17, present at the branch point)
  — E.3.3's `assetReferenceFieldWidth` floors the field at one frame height and `Clear` lands past the panel's clip.
  Nothing overlaps.
- **The Material slot row's thumbnail overlaps its `Clear` at 640 wide** (E.6.3's row 17, present at the branch
  point) — E.3.4's slot row draws the 64-point well at `thumbnailEdge` whatever its ≈ 50-point frame; at 900 and
  above the well fits.
- **Widgets in a dock's tab row** — the mock's header dropdowns; the pinned ImGui has `DockNodeBeginAmendTabBar`
  (`imgui_internal.h:3734-3735`), the route E.6.3 named and did not take (E.2.4 stopped at a popover).
- **Tab icons** (E.6.3 D12) — a label change publishes a new `window->Name` to `keyboardFocusPanelId`, so it needs
  `###` labels and `I159(h)`'s respelling.
- **The Console tab's unread dot** (E.6.3 D7) — needs a "seen" notion, and it changes what the tab's X means.
- **GPU time in the stats card** (E.6.3 D9) — SDL_GPU 3.4.12 has no timestamp queries, so the card shows `—`.
- **An entity enabled flag** (the mock's `off` meta, E.6.3 D6) — engine, schema and bridge.
- **The Hierarchy's footer Create Empty / Create Child buttons** (E.6.3 D6) — the Create menu and both context menus
  already create.
- **Component Copy / Paste / Reset** (E.6.3 D13) — the card's overflow menu holds Remove Component alone.
- **Renaming from the Inspector** (E.6.3 D5) — the entity header's name is read-only.
- **The mock's 38-point menu bar** (E.6.3 D13, declined after E.6.2 handed it on) — it re-arms E.6.2's D22 fixtures.
- **The mock's default layout**, the bottom dock spanning the full width (E.6.3 D13).
- **The viewport's `Cube · Transform` chip** (E.6.3 D13) — the mock gives it no stated meaning.
- **The shell's two modals beyond the theme** (E.6.3 D13).
- **A rounded nav cursor on the asset tiles** (E.6.3 D8) — `RenderNavCursor` draws a square over the `Selectable`'s
  widened box.
- **A missing-folder marker on a recent card** (E.6.4 D9) — an existence check per entry, taken outside the draw walk
  and refreshed like the New Project probe.
- **Removing one recent project from the list** (E.6.4) — a card's overflow or context menu; Open Recent ▸ Clear is
  the only edit today.
- **The manifest name and a last-opened time on a recent card** (E.6.4) — reading each `project.json`, and a timestamp
  the recents file does not store.
- **A typable Location** in the New Project dialog (E.6.4 U3, declined) — `Browse...` is its only writer.
- **Scene/content templates of mock 1e's kind** (`Empty 3D`, `Third-person starter`, …, seeding `assets/` and a first
  scene) (E.6.4 D4). C++ project-template generation is NOT unowned: it is 4.5.2's and 4.6.1's.
- **Scene units and git-init at project creation** (E.6.4 D4) — new project-system scope.
- **A "close project" command** that returns to the Welcome window (E.6.4) — `ProjectSession::close()` has no caller.
- **Enter on the Unsaved Changes modal** (E.6.4) — `shell_ui.cpp:309` comments `SetItemDefaultFocus(); // Enter ==
  Save`, which binds nothing; the containment modal's binding (`shell_ui.cpp:440-443`, `I270`) is the one to copy.
- **A pinned header and footer for the New Project dialog** (E.6.4 D34) — under ≈ 523 points of work height the
  whole dialog scrolls; pinning them is a body `BeginChild`, with the focus arming read in the modal and passed in.
- **The mock's heading letter-spacing** (E.6.4 D28) — a glyph-by-glyph draw.
- **A drop shadow for modals** (E.6.4 D22) — ImGui 1.92.8 draws none.
- **A watcher-driven New Project probe** (E.6.4 D12) instead of the 30-tick refresh.
- **A trailing separator on the `creates` path** (E.6.4 D32).
- **A patched quickjs-ng for R21's two paths** (4.1.1) — a vcpkg overlay port whose conversion sites let an
  uncatchable error propagate (the `using` dispose wrap, and a promise rejected with the interrupt), as
  `promise_reaction_job` already does. It would be the project's first patched dependency, and the defect is worth
  reporting upstream either way. VM57 pins R21's second path and goes red when the patch lands. **4.1.2 adds two
  defects the same port would close**: R24 (refuse to create a function while `dbuf_error` holds, one check before
  `resolve_variables`) and R23 (let a module outlive its context, bellard/quickjs #280's fix), whose hold could then
  go. **4.2.2 adds R25** (the regexp `v` flag compiles and matches wrongly; the editor's tsconfig `target` `ES2023` keeps
  TS1501 on it, and a backend fix would let that `target` rise). **4.3.2 adds R31** (an out-of-memory inside `JS_ReadModule` crashes the reader: store each
  count after its array is allocated) and widens R24. Five upstream reports are owed: R21, R23 (citing #280), R24, R25, R31, plus two that
  are not patches, because each changes bytes on disk: `bc_csum`'s missing remainder-4 arm, and `JS_WriteObject2` ignoring `dbuf_error`.
- **Every `Vm::bindWorld` invalidates the entities a script holds** (4.2.1) — an entity object stays valid only until
  the next bind, because a script-held handle is checked against the bound World. 4.4.1 closed its half
  by construction: a `ScriptSystem` binds once, before its first instance, and destroys every instance before it
  unbinds, so no attached instance outlives its binding. A bind made by anyone else while a system lives turns every
  attached `entity` stale, and each hook that touches one faults its instance after one ERROR (LC26). 4.7.2 (Play and
  Stop restoring the scene) must still re-hand entities after a bind, and say so in its plan; its restore runs after
  `stop()`. 4.7.2 settled its part: the game plays on an identity-exact copy of the World, so a handle a script holds
  names the same entity after Stop and nothing is re-handed, and the order contract (`docs/03`, "The park and the
  restore") puts the restore after 4.7.4's `onDestroy` and the ScriptSystem's destruction.
- **`AERO_RANGE` is not enforced on script writes** (4.2.1) — `MeshRenderer.primitive = 3` is stored as written. No
  task owns a range check on the script side; the inspector enforces the range, a script does not.
- **A `getOrAdd` for script components** (4.2.1) — `entity.add(C)` on an entity that already holds `C` resets it to the
  defaults, as `World::add` does; a script author who expects "add if absent" needs a separate call. 4.4.2 left it
  out, since no Story 3 line or sample needs one yet; the first sample that needs it adds it.
- **Inside a macOS `.app`, the editor looks for esbuild in `Contents/Resources/`** (4.3.1's validation pass) — with no
  `AERO_ESBUILD_PATH`, `ScriptTranspiler::resolveBinary` takes `SDL_GetBasePath()`, which for an app bundle is its
  `Resources` directory, not the `Contents/MacOS/` that holds the executable; the build's copy beside `aero_editor` is
  the same directory only outside a bundle (measured: `esbuild was not found at '…/Contents/Resources/esbuild'`). No
  task packages the editor as an app; whichever does must put esbuild in `Contents/Resources/` or change the lookup,
  and re-run 4.3.1's validation rows 1 and 6 from the bundle.
- **A VM-core fix for R34** (4.3.3) — a call interrupted inside a promise executor leaves its rejection's reaction job
  for the VM's next call, which answers `Exception` whatever it is. 4.3.3 accepted and documented it; HR33 pins
  today's behaviour, so the fix changes HR33's first body. The fix belongs to the VM core, not to the script layer.
  4.7.4's play loop left it as it was: each Play makes a new VM, so whatever an interrupted call leaves ends with that
  Play's VM at Stop. Within a `ScriptSystem`, 4.4.1's settle call keeps the job from faulting another instance (R34's
  row).
- **Attaching a script by dropping it on a Hierarchy row or the Viewport** (4.4.1) — a Script asset drops only on an
  asset-field row (`classifyAssetDrop`); a drop on a Hierarchy row or on the Viewport is refused, and validation row G9
  pins that nothing changes. Attaching it there means adding a ScriptComponent and setting its `script` as one
  undoable step. No task owns it.
- **A misspelt hook name** (4.4.1) — `onUpate` is a new method that never runs. TypeScript catches it only where the
  hook is written with `override` (TS4117), and the template keeps `noImplicitOverride` off because it would demand
  `override` on every hook (TS4114). Nothing at run time reports a method that looks like a misspelt hook. No task owns
  it.
- **The runtime's input** (4.4.3) — for Phase 5's runtime loop: bind `ctx.input()` to the game's VM and opt in to
  `GamepadDrivers::System` (R38 on Windows).
- **Packing a prefab** (4.4.4) — for 5.1.2: a `.aeroprefab` packs as text at its `res://` path, and a referenced asset is
  found as a scene's is. A binary form waits for cooked scenes (`docs/09` section 17.6).
- **A first spawn's read has no deadline** (4.4.4) — `ScriptApi` does not reach the VM's deadline, so a host function
  cannot stop a read that starts inside a budget and overruns it. The size cap bounds it, and PR20's cold figure (0.31 to
  0.40 ms for a hundred spawns of a three-entity file) measures the ordinary case. The way out, should a real game show
  otherwise, is a `deadlinePassed` borrow in `ScriptApi`.
- **Closing BS8's race** (4.4.4) — R39's fix, small and outside every roadmap task: wait for the child after the kill in
  `ToolProcess::reset`, or give BS8's reopen a bounded retry.
- **`ViewportPanel::pickAt`'s comment on a zero viewport** (4.4.4) — `viewport_panel.cpp:459` calls a zero-sized viewport a
  case where no point hits, and it is not: `ndcToViewportPoints` collapses the click and every projected point to (0, 0),
  every non-mesh entity in front of the eye sits at distance 0, all of them hit, and the lowest index wins. Measured by
  I378 in a shader-tools-OFF build. Either the comment or `pickEntity`'s degenerate case changes.
- **A published SDK archive per tag** (4.5.1) — the SDK exists only as `cmake --install` of an `<os>-sdk` preset. Nothing
  builds, names or uploads a prefix per OS on a tag. It sits beside 5.2.3's precompiled runtime, and no task owns it.
- **A game in a macOS bundle** (4.5.1) — for 5.4.1. Inside a `.app`, `basePath()` is `Contents/Resources`, while
  `aero_add_game` copies `shaders/` (and a game's `assets/`, by the sample's own rule) beside the executable in
  `Contents/MacOS`. The validation pass had to copy them into `Contents/Resources` by hand to run either game as a bundle.
  An exported macOS game needs that copy.
- **A Hierarchy row's open state across Stop** (4.7.2) — ImGui keeps each tree row's expanded state under an id made
  from the entity's handle, and Stop clears the editor's handles but not ImGui's state. The restored World's next new
  entity can receive a play-time entity's handle (a new index always starts at version 0), and its row then opens as
  that entity's did. Cosmetic, and reachable since 4.7.4, which lets a script create an entity in play. No task owns it.
- **A seam-made create crossing a Quit-path Stop** (4.7.2) — `requestCreateEntity` recorded while playing, followed by a
  Quit, creates the entity in Edit. Every GUI path to it is locked in play (4.7.1), so only the test seam reaches it,
  and it carries no entity, so Stop's clears do not cover it. No task owns it.
- **The scene held twice while a game plays** (4.7.2) — the parked original and the copy coexist from Play to Stop.
  The copy's time is measured (764 µs for 10 000 slots in Release, WC8; 0.801 ms at Play for 10 000 entities in the
  manual pass), its bytes are not. A scene that does not fit in memory twice cannot be played: a `bad_alloc` inside the
  copy ends the editor, after the park has left the scene as it was and 4.7.3's autosave has run. Measure the bytes if
  a Phase 5 scene approaches the limit. No task owns it.
- **The stop-marker pin's blind spots** (4.7.2) — RS7 reads headers only, so a type local to a `.cpp` that holds an
  entity (`SubtreeSnapshot::Impl`, history, today) is outside it; it reads one line per declaration, so a declaration
  wrapped over two lines is invisible; and its name lookup is a three-step scope walk, not C++'s (`editor.md`, "Stop
  markers"). Widening it is unowned.
- **Edits not yet applied in the Material and Import Details panels at Play** (4.7.3, spec D3) — the autosave covers
  what the unsaved-changes guard covers, the scene. A Material panel's unsaved edit and an Import Details setting not
  yet Applied stay outside it, as they stay outside the guard at Quit today, so a crash during play loses them. No task
  owns it.
- **Two editors on one project** (4.7.3) — nothing locks a project, so a second editor that opens a project while
  another plays a game in it reads the live Play's record as a crash and offers its copy. No task owns it.
- **The Windows editor's 1 MiB main thread under a VM call inside `tick()`** (4.7.4) — every `PlayScripts` call runs on
  the editor's main thread, and a VM call needs `stackLimitBytes` + 256 KiB free, 768 KiB of Windows' 1 MiB (R37's
  figure); the editor's own frames above the VM's entry are unmeasured. The Windows pass records it on row 13 of 4.7.3 +
  4.7.4's page, and a stall makes a `/STACK` link option for `aero_editor` the fix. No task owns it.
- **The first Play of a launch moves glyph-edge pixels in four chrome texts** (4.7.3 + 4.7.4's validation row 11) —
  after the first Play and Stop of a launch, one-pixel columns at a glyph's left edge, 16–18 px tall, differ in the
  viewport's `RMB + WASD to fly` chip, the HUD's `Draw calls` label, the toolbar's `Local` and a Console row. Two
  further cycles read 0 px everywhere, and the rendered scene, the Hierarchy and the Inspector read 0 px in every cycle.
  The cause is not identified. No task owns it.
- **A held key that reached the first Play of a launch short, beside a shot nothing fired** (4.4.5's validation row 2) —
  in the first Play after the editor started, a 3 s synthetic hold of Right moved the small game's player only to x
  0.327, and one bullet left the player though no Space key was sent. The two permission prompts of that launch had
  been answered at start-up, more than 40 s before. Nine later holds over two Plays, the first of them after the same
  30 s idle, moved and fired exactly. Either the GUI driver or the game's input feed (4.7.1's `PlaySession::feed` and
  the game's focus hand-off) is the cause; nothing in the tests reproduces it, and three fresh-launch attempts in the
  Phase 4 gate pass (2026-11-15) each reached x 8.000 with no stray shot. No task owns it.
- **The editor's Play view and a native build light the same scene differently** (4.4.5's validation row 7) — the C++
  mini-game draws `main.cpp`'s scene much darker than the editor's Play view draws `game.scene.json`, whose components
  SX15 holds equal to `main.cpp`'s (the ground about (30, 40, 44) against (112, 129, 139) in the captures): the two
  renderers' lighting setups differ, not the scene. For Phase 5's runtime, whose exported game should look as it does in
  Play. No task owns it.
- **The pick in a skinned mesh's posed vertices** (F.1.1, its plan's G6) — skinned meshes are picked in the bind pose,
  which is what the viewport draws today (`scene_renderer.hpp:129-133` fills no joint palette). The day a joint palette
  reaches `scene_render`'s bridge, the pick must test the posed vertices, or a click on a posed figure misses where it
  is drawn. No task owns it.
- **A pick acceleration structure, and the trigger for it** (F.1.1, its plan's G7) — the pick tests every triangle of
  every box the ray enters; the largest local model measured, 43,392 triangles, costs 58.8 µs per click and 515.6 µs
  at worst in Release (TR15). The trigger is a recorded Release click over one 60 Hz frame (16.7 ms) on a model the
  editor must handle; TR15, run with `--no-skip` and `AERO_PICK_BENCH_MODEL`, is the instrument. No task owns it.
- **The selection mask's reach walk re-walks shared subtrees** (F.1.2, its plan's G1) — each selected entity walks
  its whole reach and each instance is emitted once, but a selection holding nested mesh-less entities walks the
  subtrees they share once per selected root: up to cap × N visits over a subtree of N entities, and about N × depth
  in the realistic case, a Hierarchy range-select over an expanded imported model. Measured on the 73-entity figure selected whole (validation row 11, Release): the
  mask pass costs about 75 µs per frame, 475 µs at worst. If a measured frame regresses, memoise each walked root's
  subtree answer in the visit marks. No task owns it.
- **A Hierarchy reveal deferred by a search query fires when the query clears, even after the selection moved on**
  (F.1.2, its plan's G3) — I340's rule, which the viewport click's reveal now shares with the Create menu's: while a
  query shows the flat match list the reveal waits, and it lands on its entity when the query is cleared, whatever is
  selected by then. Clearing `revealTarget` on the Hierarchy's own Select, Toggle and Range arms would fix both, and
  changes 2.2.1's and E.5.2's behaviour. No task owns it.
- **The Edit menu's Cut, Copy, Paste, Select All and Rename** (F.1.3, its spec's non-goals) — the Edit menu holds
  Undo, Redo, Duplicate, Delete and Project Settings…; there is no entity clipboard, no select-all and no rename item
  (the Hierarchy's F2 renames). F.1.3's request seam (`requestEditAction`, `EditAction`) and its one predicate,
  `selectionEditEnabled`, are where such items would join. No task owns them.
- **A selection holding only dead handles still reaches a command and WARNs** (F.1.3, its plan's G6) — the shared
  push path (`pushDeleteEntities`, `pushDuplicateEntities`) refuses an empty target set before it builds a command,
  but a non-empty set of destroyed entities still builds one whose redo fails, so `CommandStack::push` logs `could not
  be applied and was not recorded`, as the Hierarchy's empty Delete did before F.1.3. Every command and
  `ParkedScene::restore` prune the selection, and nothing creates such a selection today; pruning the targets in the
  shared path would close it. No task owns it.
- **Which Camera Play uses is implicit, and the camera inset does not say whether it shows that one** (F.1.5, its
  spec's non-goals) — Play draws from the lowest-index Camera (`resolveCameraView` through `buildRenderView`), and
  selecting any other Camera shows that Camera's view in the inset. With two cameras in a scene, the inset can show a
  picture Play will not draw. There is no designation of the game's camera and no camera switching. No task owns it.
- **The editor runs with Metal API validation on in every build** (F.1.5's spike) — `DeviceDesc::enableDebugLayer`
  defaults to true ("bring-up"), the exported runtime's `false` is task 5.2.1's, and the editor's `Device::create()`
  passes nothing (`editor/src/main.cpp:30`). So a Release editor prints `Metal API Validation Enabled`, and every
  Release cost recorded on macOS includes the validation layer. At three draws it made no measurable CPU difference
  (183.6–192.9 µs with it, 184.5–190.5 µs without); larger draw counts were not measured. No task owns the editor's
  setting.
- **An unpaced render loop grows a cycled texture's backings without bound** (F.1.5's spike) — SDL keeps every
  backing a cycled texture ever made for the texture's life, and only `SDL_WaitForGPUIdle` or a later Submit drops a
  command buffer's references. The one 2048² shadow texture holds 3 backings (48.4 MiB) paced by vsync and 5 with the
  camera inset's second shadow pass, but an offscreen loop with nothing pacing it reached 22 (354.8 MiB) in 120
  frames. The rhi also cycles colour targets whose load op is not `Load`, which covers `PostProcess`'s HDR target and
  the output `RenderTarget`; their backing counts, and the thumbnail batch's, were not measured. No task owns
  measuring them.
- **One stretched frame at a full-screen start** (F.2.1, its plan's G12) — the transparent start's opacity returns at
  the enter event, so the first visible frame can be the last windowed-size image scaled to the display (validation
  row 1 counted one, before the first full-screen frame). Making the window opaque at the first pump after the enter
  event, a change to `FullScreenReveal`'s two calls, would remove it; it is unmeasured and delays the editor by a pump.
  No task owns it.
- **The editor camera's pose is not remembered** (F.2.2, its spec's non-goals) — View ▸ Viewport's options are kept
  per user in `editor_prefs.json`, but the camera's pivot, distance and angles start from their defaults at every
  launch, and nothing keeps them per project or per scene. No task owns it.
- **A GUID-preserving cross-project import** (F.3.1, its spec's D20) — a file or folder dropped from another project
  arrives without its `.meta`, so it gets a new identity at the scan and loses its import settings, and a scene brought
  over with it no longer resolves its references. Bringing assets over with their identities needs a GUID check against
  the target project and a rule for a collision (R43). No task owns it.
- **X11's refused drop ends only at a mouse event that arrives with no button held** (F.3.1, its plan's G7 and G18) —
  X11 sends no `DropComplete` for a drag it refuses, so the session stays live, and its outline shows, until the next
  mouse event the system reports with no button held, normally the ungrab motion. SDL caches `XQueryPointer` until a
  raw mouse event or a grab (`SDL_x11mouse.c:495-545`); if the cache still reads the button held at the ungrab motion,
  the session lasts until the next motion. An accepted drop's ungrab motion can share a tick with its `DropFile` and
  `DropComplete`, which the resume covers (source-read, not run). The first Linux pass holds a drag over the editor,
  refuses one (a drag offering neither a file nor a text) and moves the mouse after it. No task owns it.
- **Windows' mouse messages during an OLE drag are unread** (F.3.1, its plan's G17) — SDL's source does not settle
  whether mouse messages reach the target window during `DoDragDrop`, or whether Windows brings it forward under a held
  hover. The rule holds either way: `GetAsyncKeyState` reads the physical button, held through the drag, and a button-up
  in the drop's own tick is resumed (I527); one in an earlier tick ends the session, and the drop's events then start a
  new one. The first Windows pass runs validation step 7. No task owns it.
- **Windows' `WM_DROPFILES` fallback sends no positions** (F.3.1, its plan's G8) — the target then comes from the
  `DropComplete` tick alone, and no hover outline or tooltip shows before the release. No task owns it.
- **A drag point up to a point stale** (F.3.1, its plan's G19) — a move made while macOS brings the editor forward can
  produce no `DropPosition` until the release, so the outline can sit one point behind the cursor until the next move.
  The motion's own point is not taken: the pointer comes from drop events only. No task owns it.
- **An interrupted run can leave a hidden `.aero-drop-<n>` entry** (F.3.1, its plan's G9) — a crash or a kill during a
  copy leaves the staging entry in the destination folder. The scan, the watcher and the browser skip it, and a later
  drop takes the next free staging name, but nothing removes it. No task owns it.
- **With Show Hidden on, a staging entry is visible during a copy** (F.3.1, its plan's G5) — the destination lock
  covers the destination and the folders above it, not the entry itself, so renaming or deleting it fails that item's
  commit with one WARN. Nothing is overwritten. No task owns it.
- **A path can change between the copy worker's check and its open** (F.3.1, its plan's G14 and G15) — each check and
  the open after it are separate calls on a path, and `std::filesystem` has no `O_NOFOLLOW`, `openat` or `fdopendir`,
  so a process of the same account that swaps an entry in those microseconds is followed. A project folder moved into a
  dropped folder while it copies is walked until a path-length error fails the item. Closing it needs a per-OS open
  path in the editor. The per-folder check has no deterministic case. No task owns it.
- **On Windows a just-written file held by a scanner can fail the final rename** (F.3.1, its plan's G10) — unmeasured;
  the item is then trashed and reported with one WARN. No task owns it.
- **A backend that reports the left button down during an external drag would hide the drop target behind an active
  text field** (F.3.1, its review's round 2) — ImGui lets a hover overlap an active `InputText` only while
  `io.MouseDown[0]` is false (`imgui_widgets.cpp:5004`). On Cocoa no button event reaches the editor during a Finder
  drag (I515 pins the overlap); on Windows (OLE) and X11 or Wayland (XDND) only a real drag with the Assets search field
  active can show it. No task owns it.

---

## Validation debt

What each task's validation still owes, and why a page is not optional. Validation pages are gitignored, so this section and CLAUDE.md's "Current state" are the tracked record.

**Validation pages are gitignored, so they enter no commit.** Per-page measurements and method notes are in
`docs/10`; this is the ledger of what is still owed.

**ONE PAGE HAS NOT BEEN RUN ON ANY PLATFORM: E.1.5's.** It is the whole of Phase E's validation risk on this OS
— every other task in E.1–E.6 is macOS-validated, as are 4.1.1, 4.1.2 and 4.2.1 (see the index above; each run page's
record and measurements are in its task's `docs/10` entry, among them 4.1.1's Debug recursion depth of 56 calls at
512 KiB against Release's 544, which 4.4.1 kept, R37). **Rows still owed on pages that otherwise passed include** the
2× rows of pages run on 1× displays — E.6.1's 2, 9, 10 and 18 (rows 9 and 10 decide two unowned handoffs), E.6.2's
19, E.6.4's 21, E.5.2's 18 and E.4.5's 11 — which need a Retina panel attached, and E.6.4's row 25 (a synthetic
autorepeat stand-in never reached the picker) and #118's row 15, which need a HELD hardware key. The index carries
every page's partial and N-E counts.

**Three method facts from E.5.2's pass:** this machine's `editor_prefs.json` had Focus Follows Selection OFF, which
row 1 needs ON (set through View, restored after); a project under `/private/tmp` makes E.4.1 record `""` because
macOS's panels return `/tmp/…`, so validate from a home-directory project; and a click that closes the Edit menu at
its first item's position IS Edit ▸ Undo — close a menu by re-clicking its header. **And always `git status` after
an interrupted sabotage run** (E.4.1's matrix once left a live seed in the working tree, caught before anything was
committed): an aborted seed looks exactly like a clean tree until it is read.

**E.4.2'S PAGE (14 of 16) OWES THREE RECORDS, EACH WITH A MEASURED REASON.** Row 9's **Escape** third, row 15
(request-hook popup close; `I192` pins only the ordering as source text and **no tier here can read
`g.HoveredWindow`**) and row 16 (the already-open-project guard; cover stays `CN25`). The pass drove the bare
executable, which no synthetic keyboard input reaches (see the method traps below); a signed `.app` takes keys, so
row 9's Escape third is executable now. Synthetic **mouse** events work fully, including navigating the native file
dialog by its column view. Row 16 additionally cannot be staged at all: `NSOpenPanel`
watches the filesystem and **clears the selection and disables `Open`** the moment the scene's parent
directory is deleted. Its two **Windows** rows are the two cross-platform risks recorded rather than fixed: `path("C:/").parent_path()` possibly yielding `"C:"` and giving the walk one extra
drive-relative probe, and a scene directly at a POSIX filesystem root being a **false refusal** — both
bounded, both in the safe direction.

**WHY A VALIDATION PAGE IS NOT OPTIONAL: for many tasks it is the ONLY cover a declared sabotage seed has
anywhere.** The recurring pattern is that no tier in this tree can type, click, press a key, open an ImGui
popup, read ImGuizmo's global state, judge a colour at a glance, or observe a frame-to-frame layout fact — so
a rect, a colour, a gesture, a wrap or a HiDPI legibility claim has no automated witness. E.3.4's pass alone
closed **eighteen of nineteen** uncovered seeds across ten rows; E.2.4's closed all six of its own; E.2.3's
rows 3 and 4 were the only cover its two seeds had. **E.3.2's seed rows are closed where synthetic input reaches**
(row 5, `S24`'s half-typed name, passed — and #116's row 9 re-ran it under the tab-only raise); what stays
uncovered is row 6 (`S24`'s drop half — no synthetic release commits a reparent), row 8 (the gizmo-drag hold — no
command can be issued while the button is held) and row 7's popup-closing half (unreachable by construction behind
the `popupOpen` Hold).

**ONE SEED REMAINS UNCOVERED ON AN OTHERWISE-COMPLETE PAGE AND CANNOT BE COVERED**: E.2.4's `S19`, the
`SkyPass::create` failure arm, is unreachable at runtime in any build whose shaders cooked, so the source-text
pin in `I140(b)` is its only witness — as that page itself states.

**STILL-OPEN RECORDS ON PAGES THAT OTHERWISE PASSED.** E.2.1 has two — its row 4 normal-mapped arm was
closed by E.5.1's pass (the bump reads in the ambient-only shade, the witness its seed 8 lacked): row 7's `Save
Scene` produced **no write and no log line** under synthetic input while New Scene, Reset Layout and Undo all
worked from the same path — **possibly a real defect, explicitly unresolved** — and rows 10/12 lacked a
material asset and a Tracy connection. E.1.3 has
two: row 6's translate/scale-in-ortho arm (blocked by the defect PR #95 fixed, re-runnable now) and row 13's
cost A/B, which needs a second build at the branch point. **Its row 7 PASSED on 2026-09-30** through E.5.2's
row 12: a created Plane receives the directional shadow in ortho, recorded on both pages.

**OUTSTANDING macOS PASSES: 3.5.1's twelve rows, 3.5.2's twelve rows, and 3.7.2's twelve rows.** Each is the
only cover its task's declared seeds have anywhere. **3.4.2's `S26` cannot be covered from macOS at all** —
SDL queues a texture-container free on Metal and performs it immediately on Vulkan and D3D12, so it is
observable only on a Windows or Linux pass.

**3.7.2's SHAPE IS WORTH STATING RATHER THAN A FORMULA.** CI genuinely compiles and runs every
`SP`/`MX`/`SY`/`SA`/`DV` case on all three lanes, so the spatializer, the mixer, the system and the bridge
**are** cross-lane covered — and **no lane produces a sound**, because CI opens the null backend only.
**LSan runs on the Linux Debug lane alone**, which makes that page's Linux row matter more than most: a green
teardown case on macOS proves the teardown is *clean*, not that a leak is *absent*, and unlike 3.7.1 (whose
leak lived in third-party code) everything 3.7.2 allocates is first-party. Its `A23` and `A36` remain
**uncovered by anything at all** — no lane runs TSan and the null-render buffer belongs to miniaudio.

**3.7.3 ADDS NO PAGE AND THAT IS DELIBERATE** — the 2.1.2 / 2.5.2 precedent: pure test/guard infrastructure
needs no ears, eyes, hardware or OS-specific behaviour a row could measure. Its standing evidence is the
hermetic e2e pair, which runs on the macOS and Linux lanes on every push. **Its residual is Windows**: both
e2e cases are `NOT WIN32` and the lint job is ubuntu-only, so nothing about the guards' *behaviour* is
exercised under an MSYS userland. Coverage of the *invariant* is unaffected.

**NO WINDOWS OR LINUX VALIDATION PASS EXISTS FOR ANY TASK IN ANY PHASE** — Phase 0's gate, Phase 1's render
rows, all thirteen Phase 2 tasks, and every Phase 3, Phase E and Phase 4 task.

**4.3.1 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. CI's Windows and Linux lanes ran the
`esbuild_tool` and `script_transpiler` cases through the real `win32-x64` and `linux-x64` binaries, green in both
configurations on PR #127's final run (`40982191901`): SDL's argument quoting carries the `--tsconfig-raw` element (it
holds `"`) and a path with a space and `å` (`ST18`) intact, and both parsers read those lanes' metafile keys and log
locations. The run before it found the one Windows difference so far, esbuild's `X` error mark (`EB30`). `ST11` skips
on Windows. `ST32` skips there too, and `ST36` runs on macOS only: whether a wrong-case import warns and re-runs on
Windows as on APFS is unmeasured. The copy beside the editor, `AERO_ESBUILD_PATH`, the watcher's rescan and the 30 s
limit on a hung binary (the page's rows 1–7) have run on macOS alone.

**4.3.2 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. CI's Windows and Linux lanes ran the
container, cook and loader cases (CK1–CK14, BY1–BY38) and the eleven `cooker.script_*` entries, green in both
configurations on PR #129's final run (`41086008009`), whose cook-determinism job matched the script arm's hashes
across the three lanes. BY24's read-peak ratios off macOS are known only from run `41060944618`'s failing Windows Debug
log (tagged templates about 39.9×, under the 43× alarm); elsewhere BY24's green arm bounds them without printing them. A
real project's bundles cooked with their GUIDs, a large bundle's cook time and the leak check (the page's rows 1–3) have
run on macOS alone, as has the per-level stack figure (R33).

**4.3.2's per-level stack figures are macOS's alone (R33).** CI's six lanes run ML35, which shows that a level
fits the 8 KiB budget, not by how much; no Windows or Linux machine has measured one level's frames.

**4.3.3 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. CI's Windows and Linux lanes ran
HR1–HR41, green in both configurations on PR #130's run (`41186262804`), HR33's and HR36's 100 ms budget cases
included. Of the page's three rows only row 2, the 10 000-instance reload time, can run off macOS; rows 1 (`leaks`)
and 3 (the cached macOS esbuild) are NOT EXECUTABLE there. HR32's time off macOS is known only through `aero_tests` on
that run's Windows Debug lane: 222.84 s against `main`'s 227.06 s, on a runner whose unchanged `aero_editor_shell_test`
took 196.24 s against 217.79 s, so the 41 HR cases cost about 18 s there together.

**4.3.4'S WINDOWS AND LINUX PAGES HAVE NO EXECUTABLE ROW.** Both rows of its page are NOT EXECUTABLE off macOS: row 1
runs `leaks` over SR1–SR30, CS11–CS16, ST43 and ST44, and row 2 compares SR9's mapping times with the spike's macOS
figures. Linux CI's LeakSanitizer covers row 1's property in Debug. CI's Windows and Linux lanes ran SR1–SR30,
CS11–CS16, ST43, ST44 and I367 green in both configurations on PR #131's run (`41252762043`), ML35 on MSVC Debug and
SR30's heap sweep included.

**4.4.1 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. Of the page's twelve rows, T1
(`leaks` over the lifecycle cases) is NOT EXECUTABLE there, and T2, T3 and the nine editor rows G1–G9 are owed by
hand; T2's and T3's bounds come from this Mac's spike figures. CI's Windows and Linux lanes ran all 89 new cases green
in both configurations on PR #132's run (`41307754224`), the 100 ms budget cases and BN57's flat heap included.

**4.4.2 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. Of the page's three rows, T1 (`leaks`
over the 81 new cases) is NOT EXECUTABLE there, and T2 and T3 are owed by hand; their bounds are 3 × this Mac's Release
medians at the commits that added WA27 and LC48. CI's Windows and Linux lanes ran all 81 new cases green in both
configurations on PR #133's run (`41544399893`), and clang-tidy found nothing on the Linux lane.

**4.4.3 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. Of the page's two executable rows,
row 1 (`leaks` over the 49 new cases) is NOT EXECUTABLE there, and row 2 (`VirtualOnly`'s Context construction cost)
is owed by hand; its bound is 3 × this Mac's Release median at the commit that added GP13. Owed by hand on both as
well: `System` with real drivers, its start-up timed on Windows (R38), and a physical pad, which no platform has run.
CI's Windows and Linux lanes ran all 49 new cases green in both configurations on PR #134's run (`41728157319`), so the
virtual pads attached headless on both; Linux's leak checker, whose suppressions cover nothing of SDL's gamepad code,
reported nothing, and clang-tidy found nothing on the Linux lane.

**4.4.4 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS. Of the page's eleven rows, row 10
(`leaks` over the 61 engine cases) is NOT EXECUTABLE there, and the other ten are owed by hand, every real right-click
and real drag among them. Row 1's bound is 16.6 ms on any host. CI's Windows and Linux lanes ran every new case in both
configurations on PR #135's run (`42014951944`, attempt 2), 228 / 228 and 233 / 233 with no new case skipped, so the exact
float comparisons in PW23–PW25 and I370, I373–I375's Asset Browser at 320x180 and PE19's write failure held under MSVC and
GCC. Linux's leak checker reported nothing, PR19's full cache at shutdown included, and clang-tidy found nothing on the
Linux lane. The same run's attempt 1 was red on BS8 alone (R39).

**EPIC 4.5 (4.5.1 AND 4.5.2) OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all eight of
the page's rows are owed by hand on both: the generated project built from its README alone, and the hello-cube's
window, turning cube, arrow keys and Escape. Owed too are the mini-game's movement keys and arena edge, a held Space's
fire rate and range, its three hits, and Escape. CI's lanes ran the SDK step for the first time on PR #136's run
(`42383159907`), with `sdk.*` 6 / 6 on each, so a game built and ran against an installed prefix under MSVC and GCC too,
a Windows Debug consumer linked against the `/MD` SDK among them. Every new doctest case ran green there in both
configurations, 228 / 228 on Windows and 233 / 233 on Linux.

**4.6.1 AND 4.7.1 OWE A WINDOWS PAGE AND A LINUX PAGE, AND ROW 8 IS OWED ON EVERY PLATFORM.** No manual pass has run off
macOS, and all eight of the page's rows are owed by hand on both: New Project's C++ card and template, Project Settings'
read-only language and a hand edit, the `.ts` tile and Add Component in each language, Play through the scene camera
with its frame count, Pause and Step, the viewport's inert keys and the three chords (Ctrl+Alt+P's delivery among them),
game focus moving and returning, and the scene lock with the guarded Quit. Row 8 is owed on macOS too, since no pad was
connected: a physical pad's buttons ignored by the editor and its sticks centred on a focus loss, and on Windows
`System`'s start-up timed with and without a pad (R38). Story 4's demo ran on macOS only. CI's lanes ran every new case
in both configurations on PR #137's run (`42483361911`), 228 / 228 on Windows and 233 / 233 on Linux, I409's and I410's
synthesised mouse press among them.

**4.7.2 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all seven of the page's rows are
owed by hand on both: Play and Stop with the Hierarchy's rows, expansion and selection, the title's unsaved marker and
the viewport's pixels; Undo and Redo of an edit made before Play; a selection made in play; Pause and Step, then Stop;
Ctrl+Q while playing, on a dirty scene and then a saved one, with the prompt's Cancel; and every frame's time at Play
and at Stop on 10 000 entities (the status bar's readout is a 0.5 s average, so a frame profiler measures the peak).
CI's lanes ran every new case in both configurations on PR #138's run (`43034906377`, attempt 4), 228 / 228 on Windows
and 233 / 233 on Linux, where LSan reported nothing for RS6's fifty cycles or WC4's destroyed source. Attempts 1–3 were
red on Linux's package install alone, because the runner could not resolve `azure.archive.ubuntu.com`.

**4.7.3 AND 4.7.4 OWE A WINDOWS PAGE AND A LINUX PAGE, AND ROW 7'S 1× CAPTURE IS OWED.** No manual pass has run off
macOS, and all seventeen of the page's rows are owed by hand on both: a killed editor's record and copy, the recovery
modal's Recover, Discard, Enter, keypad Enter and Escape, a clean scene's crash offering nothing, the modal's frame and
a long scene name's elision, a read-only `Library/`, the sample's swing, Pause, Step and Stop's restore, three saves of
`SPEED` while playing with their latency, a throw's Console row and tooltip, a held Space, a hidden Viewport, and a
dirty Play's tick on 10 000 entities. On Windows, row 13 also records whether a script call fits the editor's 1 MiB main
thread (the unowned handoff above). Row 7's frame comparison and 560-point width were measured at UI scale 1 on a 2×
panel, since no 1× display was attached; its 1× capture is owed by a pass on one. Row 15's zero-height half is
unreachable on macOS, where the dock keeps the Viewport's image at 6 points or more. PR #139's CI run (`43552203571`, 6
/ 6 green on its first attempt) is the new cases' first run on MSVC, libstdc++, D3D12 and Vulkan, among them the
fixtures that fail an atomic write onto a non-empty directory (RV19, I432, I433).

**4.4.5 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all ten of the page's rows are
owed by hand on both: the game scene's open, every movement key and both clamps, a tap and a held Space, the three
hits, Stop's restore, a saved constant reaching the running game, the scripted run's name against the C++ game's
`--scripted` line, the prefab's drop, VS Code's completion and diagnostics, and the cooker's bytecode. PR #140's CI run
(`43687898349`, 6 / 6 green on its first attempt) is SX12–SX18's and `typescript.sample`'s first run on MSVC,
libstdc++, D3D12 and Vulkan, the scripted run's frame-by-frame destroy sequence among them.

**F.1.1 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all eight of the page's rows are
owed by hand on both: the cube behind the oars' box, the hull and the oar, empty air inside the boxes, a single-sided
Plane from below and above, Double sided applied both ways, a material drop on the cube, a skinned figure (a local
asset), and clicks across a large local model. PR #142's CI run (`46252741415`, 6 / 6 green on its first attempt) is
TR1–TR16's, LG27–LG31's, PK24–PK37's, FW1–FW6's and I435–I437's first run on MSVC, libstdc++, D3D12 and Vulkan.

**F.1.2 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all twelve of the page's rows
are owed by hand on both: the whole-boat click and F, a second click on the hull and on the oars, the cube, Ctrl- and
Shift-clicks on the model and on its parts, a light nested under the boat, the Hierarchy's scroll and kept search, a
material drop on the oars, the three local models (a local asset each) with the frame cost, and a model under an
organising entity. Rows 5 and 10 are the only witnesses of sabotage seeds S33 (the click's modifiers swapped) and
S32 (the drop's accept-time peek promoted). PR #143's CI run (`46627313111`, 6 / 6 green on its second attempt; the first lost its macOS job, which no hosted runner acquired) is PK38–PK45's, SQ15–SQ23's and
I438–I441's first run on MSVC, libstdc++, D3D12 and Vulkan.

**F.1.3 + F.1.4 OWE A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all fifteen of the
page's rows are owed by hand on both, with Ctrl for Cmd: Delete, Backspace and a held Ctrl+D on a viewport selection,
each undone by one Ctrl+Z; the Hierarchy's search kept after a Duplicate; the whole boat deleted and restored at once;
the Edit menu's order, hints and enabled states; the keys inert in Play, in the view popover, while flying, mid gizmo
drag and with the Inspector focused; and the widget's lines, their colours, width, far-side dimming, paint order,
hover growth and snaps. Row 15 (a 2× display) is NOT EXECUTABLE on this Mac's two 1× displays too. Rows 5, 11, 12 and
13 are the only witnesses of sabotage seeds S33 and S49 (Edit ▸ Delete recording a Duplicate, its hint spelled
`Delete`), S78 (a zero-length line), S79 (a far line at full alpha while its ball dims) and S80 and S81 (a line's
drawn thickness ignoring hover and scale, a hovered ball that no longer grows). PR #144's CI run (`47095774574`, 6 / 6 green on its first attempt) is the first run on MSVC, libstdc++, D3D12 and Vulkan of
EA1–EA7, VA20–VA27, VO15 and I442–I458, among them the first pushed key presses (I443–I448, I456–I458).

**F.1.5 OWES A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all ten of the page's rows are
owed by hand on both: Main Camera's frustum and the inset's one-dp outline; a field-of-view drag, a gizmo move and
three Undos followed at once; Gizmos off and on; Play showing the inset's framing and the inset back after Stop; the
inset hiding, returning and taking the widget's corner; a click on the inset, a light and two cameras; the near plane
dragged through 0; Debug Play at a near plane of 0; the cost, by two profiled Release launches; and a 2× display.
Row 10 (a 2× display) is NOT EXECUTABLE on this Mac's two 1× displays too, and it is the only witness of sabotage
seed V1 (the inset rendered at point resolution). PR #145's CI run (`47600023759`, 6 / 6 green on its first attempt)
is the first run on MSVC, libstdc++, D3D12 and Vulkan of CF1–CF9, CV1–CV7, GZ18–GZ23, VG18–VG21, VO16–VO22 and
I459–I473, among them I464's and I469's byte identity of the inset with Play and I470's pixel count, which were
measured on Metal alone.

**F.2.1 + F.2.2 OWE A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all fifteen of the
page's rows are owed by hand on both, with Ctrl for Cmd and F11 for Ctrl+Cmd+F: a first run full screen with no
windowed frame; leaving full screen to 1920 × 1080; a full-screen quit and relaunch; a windowed rect kept exactly on
two displays; a maximized window kept through a minimize; off-display, oversize and corrupt saved rects; the 1024 ×
640 minimum and the HUD at it; the chord toggling once without framing the selection; each View ▸ Viewport control
and the two "Viewport" items; no chip; six options kept over a restart; the submenu in Play and Pause; the gizmo inert
under a dismissing click and a slider drag; a held slider writing once; and the minimum on a display of another UI
scale, NOT EXECUTABLE on this Mac's two 1× displays too. The transparent start is Cocoa's alone, so rows 1 and 3
decide whether a windowed frame shows on Windows, X11 and Wayland (G15). Windows' row 1 is the only witness of
sabotage seed S136 (the hidden flag deleted): there only a pending full screen lets `WIN_ShowWindow` hide the
borders, while on macOS the transparent start leaves the seed nothing to show. Wayland can neither read nor set a
toplevel's position, so row 4's position cannot be kept there (G3), and the 1920 × 1080 default is in pixels on
Windows and X11, a smaller window on a 150 % desktop (G5). PR #146's CI run (`48252351835`, 6 / 6 green on its first
attempt) is the first run on MSVC, libstdc++, D3D12 and Vulkan of WN1–WN15, GI14–GI15, WS1–WS19, EP19–EP28, HK7–HK8,
VW1–VW4, VO23 and I474–I490.

**F.2.3 + F.3.1 OWE A WINDOWS PAGE AND A LINUX PAGE.** No manual pass has run off macOS, and all twelve of the page's
rows are owed by hand on both: Focus Follows Selection on through View; each route of the route table, a second
selection of the same material and model after an entity included; a held route delivered after the hold; the raised tab
scrolled into an overflowing tab row; Import Details naming each kind that needs no import; a model dragged in from the
file manager landing and importing; the outline, the tooltip and the refusal in Play through a held hover; a leave and
an Esc leaving nothing behind; a large copy with the editor live and the destination locked; a drop on the Viewport
refused; a folder with a link and a sidecar. On Windows step 7 settles G17 (whether OLE sends mouse messages during a
drag, or brings the window forward), and a drop through the `WM_DROPFILES` fallback shows no hover. On X11 the pass also
refuses a drag and moves the mouse after it (G7, G18). Wayland reads the button up during every drag, which is harmless
there (`docs/10`). PR #147's CI run (`49159401401`, 6 / 6 green on its first attempt; ctest 229 / 229 on Windows and 234
/ 234 on Linux and macOS, Debug and Release) is the first run on MSVC, libstdc++, D3D12 and Vulkan of RT31–RT47,
AV78–AV80, AH21, GI16, WN16–WN23, DF1–DF32 and I491–I528. DF23 and DF24 skip their link halves where
`create_directory_symlink` fails, which leaves DF25 as the re-check's only witness, and the run's log cannot say which
half ran on Windows, since ctest prints a passing case's output nowhere; whether MSVC's `symlink_status` reports an NTFS
junction as a folder is unverified too (G16).

**METHOD TRAPS FOR DRIVING THE EDITOR, ALL MEASURED.** A pending TCC prompt stalls the editor to ~0.2% CPU
with a window that **NEVER RENDERS** (a black capture); the prompts **CASCADE**, one per bundle identity, and
both kinds accept a synthetic click on the affirmative button derived from the dialog's own **fresh** bounds
(~`x + 0.727w`, `y + 0.844h`). A stale editor survives `pkill -f` and must be `pkill -9`ed; a stalled bundle
identity stays stalled until a fresh `CFBundleIdentifier` clears it. Synthetic mouse MOVES do provoke ImGui
tooltips. **Synthetic KEYBOARD input reaches ImGui only when the editor runs as a signed `.app`** (a bare
executable never becomes a key window). It goes to the FRONTMOST app, so confirm that before every key; and
Enter deactivates a single-line `InputText`. **Synthetic drag-and-drop still does not work** (it undocks
panels). **Click window-relative, re-reading the origin every time** — the window can move mid-row.
**Bind every capture to its launched PID** — two live `aero_editor` processes once made a window lookup
capture the STALE one and produced three false "0 differing" comparisons, including one that provably
contained an outline. **Let an anti-vacuity control be what catches that.** **While a native sheet is open, the
first `layer=0 onscreen=1` window of the PID is the SHEET**, so window-relative clicks land elsewhere — click a
panel in absolute coordinates. And before #118, a key sent right after a native panel closed from the keyboard was
dropped by the editor itself, not by the input method. Note `screencapture` carries the
display's ICC profile, and **there is no `renderFrame` Tracy zone in this tree** — the frame-level zones are
`renderScene` and `render`. **While another device holds this Mac's keyboard and pointer through Universal
Control** (measured 2026-11-09), the front app reads `UniversalControl` and the cursor sits on a screen edge:
send nothing until both clear, because synthetic input can reach the other device.

---

## Resolved decisions (for the record)

- **Project name** → **Aero Engine** (July 2026)
- **Scripting VM** → **quickjs-ng** over Bellard's QuickJS (July 2026)
- **Scripting model** → **TypeScript OR C++ per project, never combined** (ADR-008, July 2026)
- **esbuild vs swc for TS transpilation** → **esbuild 0.28.2** (task 4.3.1, 2026-10-29): fetched at configure from the npm registry, verified against an in-repo SHA-512 table, copied beside the editor and run as a child process, one per script. swc is the fallback, per the spike's sentence: swc ships Apache-2.0 standalone Node-free CLI binaries per desktop host, and its configuration comes from an `.swcrc`, not from `tsconfig.json`
- **"Ship a game" milestone** → moved from Phase 4 to **Phase 5** (needs scripting + export first)
- **2D** → **Phase 7**, after the 3D foundation is proven
- **July 2026 plan audit** → third tech-stack pass: **zero swaps** (all pillars verified active; doctest's maintainership confirmed resumed); epics **2.6** (project system), **3.6** (rendering essentials), **3.7** (audio playback v0), **4.7** (play-in-editor) added; audio & shadows pulled forward to Phase 3; imnodes dropped from the v1 table (v2 graph editors); full-depth breakdown for all phases in `docs/tasks/`; Notion consolidated to the 3 linked DBs (duplicate "Work Breakdown" DB deleted), tasks-as-rows + subtask checklists
- **E13 (SDL_GPU destroy-while-in-flight safety)** → **RESOLVED** at task 0.4.2, verified against the pinned SDL 3.4.12 source rather than assumed from the header's silence: all three backends (Vulkan `SDL_gpu_vulkan.c:10493-10520`/`:10734`/`:10767`/`:10969`; Metal `SDL_gpu_metal.m:659-991`; D3D12 `SDL_gpu_d3d12.c:961-1368`) gate actual reclamation on an atomic per-resource reference count that in-flight command buffers hold, draining pending destroys only once that count reaches zero. The engine's `destroy*()` (SlotMap-remove then `SDL_ReleaseGPU*`) needs no engine-side deferral of its own — SDL's own contract already makes "destroy a resource submitted this frame" safe
- **0.1.2 availability-table correction** (found by task 0.4.3) → the 0.1.2 port-verification pass ("11/11 ports available, zero gaps") checked port **name + version** existence only, not each port's transitive `supports` platform expression — the same species of gap task 0.3.3's miniaudio omission found. Task 0.4.3 hit this directly: the pinned baseline's `sdl3-shadercross` port depends unconditionally on `directx-dxc`, which vcpkg marks unsupported on `arm64-osx` (a real `vcpkg install --dry-run` proves it), so the port is dead on macOS despite existing in the registry. **Lesson for any future port-availability check:** verify transitive `supports` expressions for every dependency in the chain, not just top-level port existence
- **3D physics had no owning phase** (found 2026-11-16) → **Phase G** (`docs/tasks/phase-G.md`). Jolt was in the stack table and in v1.0's scope and `engine/physics/` had been a placeholder since Phase 0's skeleton, but no task in any phase built it, while 5.2.1's runtime loop and 7.1.1's Box2D wrapper both assumed it. Phase G owns the wrapper, the components, the script and C++ API and the editor tooling, and 5.2.1 and 7.1.1 now depend on G.2.2. The same species of gap as the July audit's D1 and D2 below: in scope, and built by no phase

### The July 2026 audit findings (D1–D12)

The gap-fix codes cited as *(audit Dn)* throughout `docs/tasks/`:

| # | Gap found | Fixed by |
|---|---|---|
| D1 | Play-in-editor was in v1 scope but no phase built it | Epic 4.7 (+ risk R11, autosave-before-play) |
| D2 | Phase 5 game would ship silent — all audio waited for Phase 6 | Epic 3.7 Audio playback v0 (buses/effects stay in 6.4) |
| D3 | Game would ship shadowless, with no culling | Epic 3.6 Rendering essentials (8.2 became the *quality* pass) |
| D4 | Nothing created the *project* concept (ADR-008 and the AssetDatabase both need it) | Epic 2.6 Project system v0 |
| D5 | Scripts couldn't spawn anything at runtime | 4.4.4 prefab-lite (overrides/nesting → v2) |
| D6 | TS runtime errors would point at compiled JS, not the `.ts` source | 4.3.4 source-mapped errors (DAP debugger → v2) |
| D7 | Input under-planned: raw kb/mouse in 0.3.2, then nothing | 4.4.3 script input API; 6.1.2/6.2.2 touch (action-mapping → v2) |
| D8 | Game needs HUD text; text system was Phase 7; runtime can't link ImGui | 5.5.3 minimal msdf HUD text (formalized by 7.3) |
| D9 | Runtime player binary and two CI guards had no owning task | 5.2.1 player, 5.2.2 purity guard, 0.4.5 RHI guard |
| D10 | Mobile CI unstated | 6.5.1 mobile CI lanes (5-platform runtime coverage) |
| D11 | Missing non-goals — scope-creep holes around Phase 5 | 7 new non-goal rows in `docs/06` (each with a future-roadmap entry) |
| D12 | Editor QoL invisible in the plan | 3.1.4 hot-reload watcher, 3.1.3 asset browser v1, 5.5.4 public release page |
