# 04 — Conventions & Setup

> How the code is written, built, and shipped. These conventions exist to keep a solo, long-horizon C++ project maintainable and to make the ADR mitigations enforceable rather than aspirational.

---

## The non-negotiable mitigations (from ADR-001)

These are enforced, not encouraged:

1. **Handles, not pointers** for every resource. No raw owning pointers cross a subsystem boundary.
2. **Never manual `new`/`delete`.** RAII, `std::unique_ptr`/`std::vector`, standard containers.
3. **ASan + UBSan run in CI on every commit**, on all three OSes (Windows: ASan only — MSVC has no UBSan).
4. **No third-party type crosses the engine's public API** (project rule #3), enforced by CI tests (below).

---

## C++ style

- **Standard:** C++20 baseline; opt into C++23 features only where all three compilers (Clang, MSVC, GCC) support them.
- **Naming:** `PascalCase` types, `camelCase` functions/variables, `SCREAMING_SNAKE_CASE` compile-time constants, `snake_case` files and directories.
- **Namespaces:** everything under `engine::`; subsystem sub-namespaces (`engine::render`, `engine::rhi`, …) as needed.
- **Headers:** `#pragma once`. Public headers expose only engine types — never `glm`, `SDL`, `entt`, `miniaudio`, or other third-party types.
- **Errors:** no exceptions across public API boundaries; prefer explicit result/status types and asserts in debug. Handles return invalid rather than throw.
- **Formatting:** `clang-format` (config committed); enforced in CI. `clang-tidy` for lint. `.clang-format`/`.clang-tidy` live at the repo root, pinned to **LLVM 18** (`clang-format-18`/`clang-tidy-18`; task 0.1.6). The docs/04 naming law above is machine-enforced by `readability-identifier-naming`. Enforcement is split for speed: a standalone `lint` CI job runs `clang-format --dry-run --Werror` over every tracked C/C++ source (no build); a step on the Linux Debug lane runs `clang-tidy --warnings-as-errors='*'` over the first-party `.cpp` translation units, reusing that lane's compile-commands database.
- **No `using namespace` in headers.**

---

## The architecture-guard CI tests

Automated tests that fail the build if an invariant is broken. Every guard has an owning task that creates it (July 2026 re-plan):

| Guard | Fails when… | Created by |
|---|---|---|
| **Math-boundary guard** | any `#include <glm/...>` appears outside `engine/core/src/math/glm_backend.cpp` (plus a compile-time probe target for public headers) | [0.2.3](./tasks/phase-0.md) |
| **RHI-boundary guard** | an SDL_GPU token appears anywhere in `engine/`/`runtime/` outside `engine/rhi/src/sdl_gpu_backend.cpp` (plus a compile-time probe target for public headers) | [0.4.5](./tasks/phase-0.md) |
| **Golden-rule guard** | any `#include` under `/engine` or `/runtime` references `/editor`, or any CMake target under `/engine` or `/runtime` transitively links an `/editor` target or carries `/editor` on its include path (a `lint`-job script plus a configure-time CMake assertion) | [2.1.2](./tasks/phase-2.md) |
| **Audio-boundary guard** | a miniaudio token appears anywhere under `engine/audio`/`engine/scene_audio` (**sources included**, not only public headers), **or** a dependency hook (`find_package`, `find_path`, …) or a non-`aero::` link token enters a vcpkg-free CMakeLists (`engine/assets`/`engine/audio`/`engine/scene_audio`), **or** another CMake file adds a cross-directory `target_link_libraries` to one of those three targets (a `lint`-job script plus the `aero_audio_boundary_probe` compile-time probe, which links `aero::audio` alone) | [3.7.3](./tasks/phase-3.md) |
| **Boundary-probe integrity guard** | any `aero_*_boundary_probe` target's link line stops being exactly one `aero::` library, `PRIVATE` — the one way every compile-time probe rots, and it rots while CI stays green. The probe set is **derived** from `tests/CMakeLists.txt`, never enumerated, so a future probe is covered on arrival | [3.7.3](./tasks/phase-3.md) |
| **Script-boundary guard** | a quickjs-ng include or identifier (`JS_…`, `JSValue`-style types) appears in any public engine header, or anywhere under `engine/`/`runtime/` outside `engine/script/src/` (plus the `aero_script_boundary_probe` compile-time probe, which links `aero::script` alone) | [4.1.1](./tasks/phase-4.md) |
| **Runtime-purity guard** | the runtime binary links ImGui, Assimp, or libclang | [5.2.2](./tasks/phase-5.md) |

---

## Build & dependencies

- **Build system:** CMake with **Presets** (`CMakePresets.json`) — one preset per platform/config.
- **Dependencies:** **vcpkg in manifest mode** (`vcpkg.json`) pinned to a baseline commit for reproducibility. One overlay port, `cmake/vcpkg-ports/kubazip/` (listed in `vcpkg-configuration.json`), builds kubazip 0.3.14 from commit `9aa49a35`: upstream rewrote its history after the baseline was pinned and re-pointed the `v0.3.14` tag at that commit, whose tree is byte-identical to the one the tag named before, so the baseline's own port no longer matches GitHub's archive. The overlay is the baseline's port with only its `REF` and `SHA512` changed. Delete it only when the baseline moves to vcpkg `504152f3f` (2026-11-21) or later: the `v0.3.15` tag moved too, and every earlier vcpkg commit names a stale kubazip hash.
- **Layout:** out-of-source builds only; generated files (reflection output, cooked assets) never committed.
- **Reflection build step:** `tools/reflect-gen` runs **before** the main compile; its output is a generated source directory consumed by `/engine`.
- **Shaders:** authored in HLSL under a `shaders/` tree; `tools/shaderc` compiles them offline to DXIL/MSL/SPIR-V during the build.
- **esbuild (task 4.3.1):** the first configure also downloads the pinned esbuild 0.28.2 tarball from the npm registry, checks it against the SHA-512 table in `cmake/esbuild.cmake` and caches it at `<cache root>/aero-engine/esbuild/0.28.2/<platform>/` (network once; later configures are offline). `AERO_ESBUILD_ROOT` overrides the cache root. The build copies the binary beside `aero_editor`, and CI caches the directory per OS.
- **Format stability:** scene/asset formats may break without migration until v1.0; every format carries a version field from day one (so post-1.0 migrations are possible without archaeology).

---

## The C++ SDK

Task 4.5.1. A C++ game builds against an installed engine and nothing else: the prefix holds the eleven static engine
libraries, their headers, the compiled shaders and a CMake package, and a game's own build needs neither vcpkg nor
this repository.

- **Presets.** `macos-sdk`, `windows-sdk` and `linux-sdk`, each gated to its host. They configure `AERO_SDK=ON`, Release,
  no profiling, no sanitizers and both tool options ON, build the `aero_sdk` target (the eleven layers and the compiled
  shaders) and install into `build/sdk/<preset>` (the preset's `installDir`, the documented developer path). The test
  preset selects the `sdk.*` entries only. `AERO_SDK` is a cache option, default OFF, and an OFF tree adds no ctest
  entry and no `find_package`.
- **Refusals.** `cmake/sdk_check.cmake` makes configure fail for a non-Release build type, `AERO_ENABLE_PROFILING=ON`,
  `AERO_ENABLE_SANITIZERS=ON`, and either `AERO_SHADER_TOOLS` or `AERO_REFLECT_TOOLS` OFF. A Debug, instrumented or
  Tracy-linked archive does not link into a consumer that did not ask for the same runtime, and the SDK ships the compiled
  shaders and the generated scene serializers.
- **Layout.**

  | Path under the prefix | Holds |
  |---|---|
  | `include/aero/**` | 87 headers: the 95 public headers of the eleven layers minus the eight below |
  | `lib/` | the 11 engine archives |
  | `lib/third_party/` | the link files of spdlog, fmt, enkiTS and SDL3 (import libraries on Windows) |
  | `bin/` | the same four libraries' DLLs, on Windows only |
  | `share/aero/shaders/` | the 80 compiled shader artifacts |
  | `lib/cmake/AeroEngine/` | `AeroEngineConfig.cmake`, `AeroEngineConfigVersion.cmake`, `AeroEngineGraph.cmake`, `AeroEngineFiles.cmake`, `aero_add_game.cmake` |

  A consumer runs `find_package(AeroEngine CONFIG REQUIRED)` with `-DCMAKE_PREFIX_PATH=<prefix>` and no toolchain file,
  then `aero_add_game(<target> <source>...)`, which links `aero::engine` under C++20 and copies the shaders (and, on
  Windows, the DLLs) beside the executable, where `platform::basePath()` finds them. `aero::engine` links the eleven
  layers; `aero::script` is not one of them, because quickjs belongs to TypeScript projects. The package exposes no
  third-party include directory: nothing third-party can reach a consumer's compile line.
- **Eight headers are not installed.** Every other file in the eleven include trees installs, so a new public header
  needs no edit. A new exclusion is a new row here, and a new name in `cmake/sdk_install.cmake`'s `_sdk_excluded`.

  | Header | Why a game never gets it |
  |---|---|
  | `profiler.hpp` | Tracy is dev-builds-only |
  | `animation_cook.hpp`, `audio_cook.hpp`, `mesh_cook.hpp`, `skeleton_cook.hpp`, `texture_cook.hpp`, `bc_block.hpp` | cooking happens at tool time |
  | `cooked_script.hpp` | `.aeroscript` exists only in TypeScript projects |

- **What `sdk.*` proves.** Six ctest entries, run by `ctest --preset <os>-sdk`: `sdk.refusals` (each refusal and the MSVC
  runtime pin, under `cmake -P`), `sdk.install` (the fixture: it re-creates the prefix on every run), `sdk.prefix` (the
  layout, then the prefix, moved to a path with a space in it, serves a fresh consumer that builds and runs, with no
  reference to the old path or to vcpkg), `sdk.headers` (every installed header compiles alone, every `#include` in one is `<aero/...>` or a
  standard header, and a planted third-party include fails to build) and `sdk.mini_game` (the C++ mini-game, built against
  the prefix alone and run `--scripted` from another folder) and, since 4.5.2, `sdk.template` (the C++ project template's
  four files, written into a folder with a space in its name, built from the README's own commands and run).
  CI runs the preset on all three lanes, in a tree of its own.
- **The project template (4.5.2).** A new C++ project is given a `CMakeLists.txt`, a hello-cube `src/main.cpp`, a
  `README.md` and a `.gitignore`, rendered from `editor/templates/cpp-project/`. The files are specified in
  `docs/09-file-formats.md` section 4.12, and the generated README is the build guide for a game.
- **One Release SDK per OS.** The archives are per architecture and per compiler, and the SDK is Release only. A game
  links the engine statically, which is why there is no shared engine: `componentTypeId` is a property of one program
  image (`docs/03`).
- **Windows: the release runtime in every configuration.** The SDK is a Release build, and on Windows it uses the release
  DLL runtime (`/MD`). MSVC cannot link `/MDd` code against it (LNK2038), so `find_package(AeroEngine)` sets
  `CMAKE_MSVC_RUNTIME_LIBRARY` to `MultiThreadedDLL`, and every target defined after it gets that runtime in every
  configuration and under every generator: a Debug build links and runs, unoptimised and without the debug runtime. A
  project that sets the variable to anything else is refused, by name. A target defined before the `find_package` call
  keeps CMake's default runtime.

---

## Git conventions

- **Branching:** trunk-based. Short-lived feature branches, merged to `main` via PR (even solo — the PR is where CI runs and where the review discipline lives).
- **`main` is always green.** No merging on red CI.
- **Commits:** conventional-commit style (`feat:`, `fix:`, `refactor:`, `docs:`, `build:`, `ci:`, `test:`). Imperative mood.
- **`.meta` files are committed** (they carry stable asset GUIDs). Cooked binaries and build output are `.gitignore`d.
- **Tags:** phases and releases are tagged (`phase-0-complete`, `v1.0.0`, …).

---

## CI (GitHub Actions, from commit #1)

Matrix across **macOS + Windows + Ubuntu**. Every push/PR runs:

1. Configure (CMake presets) + build (Debug with ASan/UBSan; Release)
2. `reflect-gen` + `shaderc` codegen steps
3. Unit tests (doctest)
4. The nine architecture-guard tests below (each activates once its owning task lands)
5. `clang-format` / `clang-tidy` check
6. Task-local boundary check: no spdlog/fmt types in public engine headers (0.2.4)
7. Task-local boundary check: no enkiTS types in public engine headers (0.2.5; `lint`-job grep + the `aero_jobs_boundary_probe` compile-time probe)
8. Task-local boundary check: no SDL types in public engine headers (0.3.1; `lint`-job step running `.github/scripts/check-platform-boundary.sh` — a script, not a bare grep, because SDL's un-namespaced identifiers collide with legitimate documentation prose that cites them — + the `aero_platform_boundary_probe` compile-time probe)
9. Task-local boundary check: no entt types in public engine headers (1.3.1; `lint`-job step running `.github/scripts/check-scene-boundary.sh` — a script, not a bare grep, because the scene headers cite `entt::basic_registry` in documentation prose — + the `aero_scene_boundary_probe` compile-time probe, which links `aero::scene` alone)
10. Golden-rule check: nothing under `/engine` or `/runtime` may reference `/editor` (2.1.2; two surfaces — a `lint`-job step running `.github/scripts/check-golden-rule.sh` for the textual half, a script rather than a bare grep because 22 first-party comments under `engine/` legitimately say "editor", and `cmake/golden_rule.cmake`'s `aero_assert_golden_rule()` at the end of the root `CMakeLists.txt` for the link/include-directory half, which runs in every configure on every lane; both proved red-on-violation by the hermetic ctest cases `golden-rule.include_scan_e2e` and `golden-rule.link_graph_e2e`)

11. Math-boundary check: no `<glm/...>` include outside `engine/core/src/math/glm_backend.cpp`, the single allowlisted file (`lint`-job step running `.github/scripts/check-math-boundary.sh` + the `aero_math_boundary_probe`)
12. Project, asset and cache no-delete check — now **two checks in one script**: Check A, a NEGATIVE six-file denylist (`editor/src/project.cpp`, `project_file.cpp`, `project_ui.cpp`, `asset_meta.cpp`, `asset_database.cpp` and `asset_cache.cpp` may never call `remove_all` / `std::filesystem::remove` / `std::filesystem::rename` / a bare `::copy`; 2.6.1's code-review round, widened by task 3.1.1 to cover the asset flow and by task 3.1.2 to cover the import cache), plus Check B (task 3.1.3, D13), a POSITIVE two-file allowlist scanning every tracked `editor/src/*.cpp` and refusing a delete/rename anywhere outside `text_file.cpp` (the atomic-write primitive) and `asset_actions.cpp` (the one sanctioned orphan-sidecar delete) — closing the hole a denylist alone cannot: a delete written into a SEVENTH, unnamed file passes Check A silently. Both checks live in `.github/scripts/check-project-no-delete.sh`, proved red-on-violation by the hermetic ctest case `project-no-delete.no_delete_e2e`. A failed `createProject` must never delete a user-chosen directory tree; an invalid `.meta` is never overwritten and an orphaned `.meta` is never deleted except through that one sanctioned, user-initiated action; a stale cache entry is discarded from the in-memory index, never removed as a file. The script's name stayed narrower than its scope on purpose — see the script's own header for why a rename was rejected.
13. Audio-boundary check (task 3.7.3; epic 3.7's Definition of Done, *"no miniaudio type is public (guard-enforced)"*): a `lint`-job step running `.github/scripts/check-audio-boundary.sh`, in two prongs. **Prong A — the no-vcpkg property.** `engine/assets`, `engine/audio` and `engine/scene_audio` link no vcpkg package at all, which is what makes their `PRIVATE` links a real compile-time boundary rather than convention-plus-grep (R12); the guard refuses any of `find_package`/`find_path`/`find_library`/`find_file`/`find_program`/`pkg_check_modules`/`pkg_search_module`/`include_directories`/`link_directories`/`link_libraries`/`add_subdirectory`/**`include`**/**`set_target_properties`**/**`set_property`** in those three files (case-insensitively — CMake command names are; `include` is in the list because *nothing else in prong A follows an `include()`*, so without it a two-line edit moves a `find_package` and a foreign include dir entirely out of the guard's reach), any link token that is not an `aero::` engine target (**any `*_internal` target refused in both spellings** — the `aero::…` alias *and* the raw `aero_…` name, since both exist and both carry a backend INTERFACE by design), any include directory not rooted at `${CMAKE_CURRENT_SOURCE_DIR}` (the `SYSTEM`/`BEFORE`/`AFTER` keywords are admitted as the keywords they are), and **any mention at all** of `aero_assets`/`aero_audio`/`aero_scene_audio` in any **other** tracked CMake file — not a list of commands, because CMake ≥ 3.13 lets a dozen of them reach a target from another directory and there are zero legitimate references to those three names outside their own CMakeLists, which makes 'none' the complete predicate. The guarded files themselves may likewise contain **only** `add_library`, `target_include_directories` and `target_link_libraries`, the three they have ever used. Some things reach a target **without naming it**, and are refused separately: a directory-scoped `include_directories`/`link_libraries`/`link_directories` in the file's own directory, any ancestor, or any `.cmake` module those `include()`, since directory properties are inherited by everything below. That arm is a denylist and is **not** claimed complete — `add_compile_options(-I…)` and a `CMAKE_CXX_FLAGS` mutation reach the same compile line, and **nothing closes that class for these three targets**. Item 14's `boundary-probes.probe_compile_line` does *not* help here: it filters to `*_boundary_probe.cpp` entries, and could not read `aero_assets`/`aero_audio`/`aero_scene_audio` anyway, because their own compile lines legitimately carry the vcpkg root in Release through `aero::profiling`. The backstop for the audio layer is prong B — the `ma_` token ban over both audio roots — which reddens the *use* of a header however it became reachable. **Prong B — the miniaudio token ban**, over every tracked C-family file under `engine/audio` and `engine/scene_audio`, **sources included**; item 8's platform guard already covers every public header, and what it cannot reach is an audio `.cpp` reaching for a device type. A script, not a bare grep, for the same reason as items 8–12: three shipped audio headers cite `ma_device_uninit`/`ma_spatializer` in first-party `//` prose and all three CMakeLists carry the word `find_package` inside their own prohibition comments — the script strips comments first and **requires those citations to exist** as its anti-vacuity canaries, so deleting one is a loud exit 2 rather than a quiet pass. The compile-time half is `tests/audio_boundary_probe.cpp`, and it is not interchangeable with the textual half: `aero_audio` links `aero::profiling` `PRIVATE`, so in the `*-release` presets Tracy puts vcpkg's shared include root on `aero_audio`'s **own** compile line and a stray `#include <miniaudio.h>` there compiles clean — the probe, which links `aero::audio` alone, is the only compile-time enforcement that survives Release. Proved red-on-violation by the hermetic ctest case `audio-boundary.guard_e2e`.
14. Boundary-probe integrity (task 3.7.3, taking the handoff task 0.2.3 opened and 0.4.5 §7.1 routed here by name): a `lint`-job step running `.github/scripts/check-boundary-probes.sh`. Every compile-time boundary probe works by linking exactly one `aero::` library, so vcpkg's shared per-triplet `include/` root never reaches its compile line; anything that puts it back — a second library, a foreign include directory, a `-I` in compile options, or the target simply not being built — reduces the probe to something that compiles forever and asserts nothing, **without turning CI red**. The guard states one bounded predicate rather than a list of banned commands: **a probe may be named by exactly two calls, its own `add_library(<probe> OBJECT …)` and its single `target_link_libraries(<probe> PRIVATE aero::x)`, both in `tests/CMakeLists.txt`; any other command, in any tracked CMake file, that names a derived probe is a violation.** That shape is deliberate and was arrived at the hard way — three review rounds each closed the spellings they had been shown and left the class open, because CMake has too many ways to reach a target for enumeration to converge. The link call's own contents are checked separately (exactly one `aero::` library, exactly one `PRIVATE` keyword, exactly one call — a second one appends rather than replaces), as are the routes that reach a probe **without naming it** — a directory-scoped `include_directories`/`link_libraries`/`link_directories`, and the `EXCLUDE_FROM_ALL` spellings, in the registry's own file, any ancestor, or any `.cmake` module those `include()`. That arm is a denylist and is **not** claimed complete, which is why this item also registers **`boundary-probes.probe_compile_line`**: a ctest case that reads `compile_commands.json` and asserts one symptom directly — no probe's compile line carries vcpkg's shared include root — whatever route put it there, including a toolchain file or a preset's flags that appear in no CMakeLists at all. It detects **that symptom only**: an `EXCLUDE_FROM_ALL` target is still *configured*, so it still has a database entry and the count is unchanged, which is why the probe floor catches a probe that stops being **configured** rather than one that stops being **built**, and why the `EXCLUDE_FROM_ALL` half stays with the textual guard's own arms. When no database was written it prints a `SKIPPED` line that ctest matches through `SKIP_REGULAR_EXPRESSION`, so the run reports **Skipped**, not Passed — it was silent at first, which made it vacuous in any configuration that does not set `CMAKE_EXPORT_COMPILE_COMMANDS`. (`SKIP_RETURN_CODE` would have needed `cmake_language(EXIT)`, which is CMake 3.29, above this project's declared 3.28 floor and above the 3.28.3 Ubuntu 24.04 LTS ships.) Proved red-on-violation by `boundary-probes.compile_line_e2e`, which drives it through ten stages over nine synthetic databases — the tenth deliberately supplies none, since the absent-database path is the one that used to pass silently. The probe set is **derived** from the registry's `add_library(… OBJECT …)` lines filtered to `_boundary_probe$` rather than enumerated in the script, so a future probe is covered the moment it lands; the one hardcoded name is an anti-vacuity canary, an empty derived set is exit 2, and so is a sweep that walked no other CMake file.
15. Cook determinism (task 3.3.3): the `cook-determinism` job downloads the three lanes' cooked artifacts, byte-compares them pairwise (26 `cmp` runs, first divergent byte named on failure), re-checks the frozen manifest `tests/cooker/determinism.sha256` with coreutils `sha256sum` rather than CMake, and runs a checksum-pinned Khronos `ktx validate` 4.4.2 over every cooked `.ktx2`. The manifest itself is enforced six times per push by the ungated `cooker.golden_manifest` and `cooker.texture_golden_manifest` ctest cases (three lanes × two configurations), so the job is defence in depth rather than the mechanism — and the contract is runnable locally with plain `ctest`. The testing-strategy section's "Golden/snapshot tests: cooked-asset determinism" bullet is this. (Named rather than cited by line number: the number was already stale by one and any insertion above it widens the drift.)
16. Script-boundary check (task 4.1.1; risk R12's named next case): a `lint`-job step running `.github/scripts/check-script-boundary.sh` — a script, not a bare grep, because quickjs has no namespace and the script layer cites its identifiers in prose — + the `aero_script_boundary_probe` compile-time probe; proven red-on-violation by `script-boundary.guard_e2e`.
17. The script declarations' type-check (task 4.2.2): an `Install the pinned TypeScript` step in each lane's job runs `npm ci` inside `tests/typescript/` (Node comes preinstalled on all three runner images; `package.json` pins `typescript` 5.9.3 exactly, the compiler VS Code bundles), and both ctest steps set `AERO_REQUIRE_TSC=1` beside `AERO_REQUIRE_GPU=1`. The four `typescript.*` cases then compile the build's `aero-engine.d.ts` against a clean fixture and a broken one. See the testing strategy's type-check bullet.

**A guard asserting its scan set is non-empty is not asserting that it covers anything.** The scene- and platform-boundary guards additionally verify that the scan spans every engine subsystem shipping a public `include/`, with both sides derived from the tree (self-test 1b) — added by the Phase 2 audit after a narrowed glob was measured to take the scan from 51 files to 8 while still exiting 0. See `.claude/rules/boundary-guards.md`.

Runtime binaries for each platform are built and archived by CI (this is what makes TS-project export instant — see [ADR-008](./02-adrs.md#adr-008--per-project-language-choice-and-the-two-export-models)).

---

## Development environment

- **Editor/IDE:** VSCode (matches the TypeScript-scripting audience) or CLion; both drive CMake presets.
- **Toolchains:** Clang (macOS/Linux), MSVC (Windows), GCC (Linux secondary). The **Mac is the only machine that can build/sign macOS + iOS**.
- **Profiling:** Tracy client wired from Phase 0 (task 0.1.5); profile early, not after. Dev-builds-only, gated by `AERO_ENABLE_PROFILING` (default OFF, ON in the three `*-release` presets); wrapper header `engine/core/include/aero/core/profiler.hpp` exposes backend-agnostic `AERO_PROFILE_*` macros (`AERO_PROFILE_ZONE`, `AERO_PROFILE_ZONE_NAMED`, `AERO_PROFILE_FRAME_MARK`, …) that no-op when profiling is off.
- **Logging:** spdlog wired from Phase 0 (task 0.2.4), hidden entirely behind `engine/core/include/aero/core/log.hpp`'s `AERO_LOG_{TRACE,DEBUG,INFO,WARN,ERROR,CRITICAL}` macros — `AERO_LOG_INFO("window {}x{}", w, h)`. spdlog never appears in a public header; CI enforces that.
- **Blender:** installed locally for the `.blend` → glTF import path (auto-detected, or point the editor at the path).

---

## Testing strategy

- **Unit tests (doctest):** core utilities, math, handles, serialization round-trips, the reflection generator's output.
- **Golden/snapshot tests:** cooked-asset determinism, serialization stability.
- **Type-check tests (task 4.2.2):** `typescript.*` ctest cases (`tests/typescript/`) run the pinned TypeScript compiler over the build's `aero-engine.d.ts`, joined as the editor ships it with the tsconfig it writes: a fixture that must produce zero errors, and one whose every line must produce its tagged error code. Run `npm ci` in `tests/typescript/` once per checkout; nothing installs at configure, and a missing Node or `node_modules` is a loud skip (ctest reports Skipped). `AERO_REQUIRE_TSC=1`, which all three CI lanes set, turns that skip into a failure, as `AERO_REQUIRE_GPU` does for a missing GPU. An installed compiler whose version differs from the pin always fails. TypeScript is a test-only tool: never linked, never shipped.
- **Guard tests:** the nine architecture guards (treated as tests). Measured from `.github/scripts/`, never remembered — the count was stale at "five" for a whole task after `check-project-no-delete.sh` landed.
- **Manual validation gates:** each phase's deliverable gate ([05 — Roadmap](./05-roadmap.md)) is the human acceptance test for that phase.
