# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

Aero Engine — an open-source (MIT), cross-platform 3D game engine with an editor and per-project TypeScript **or** C++ scripting. Solo project, started July 2026. The goal is core-workflow parity with Unity/Godot (edit → script → play → export), explicitly **not** feature parity. 3D-first; 2D arrives in Phase 7.

Two platform matrices, never to be conflated: the **editor** runs on macOS/Windows/Linux only; the **runtime** (exported games) targets those three plus iOS and Android. The editor never runs on mobile — no touch UI, no adaptive layouts.

## Current state — read this first

**Phase F (Editor Workflow) is IN PROGRESS — nine tasks of fifteen merged, Epics F.1 (viewport selection &
orientation) and F.2 (window, menus & panels) CLOSED in code, and Stories 1 and 2 DONE: Story 1's demo ran 6 / 6 on a
build of `main` on 2026-12-14 (`editor/validation/phase-F-story-1-demo.md`, gitignored), Story 2's 5 / 5 on
2026-12-09.** Epic F.1 (#142–#145): per-triangle picking and the gate project `samples/phase-F-workflow/`, whole-model
selection, Delete, Backspace and Cmd/Ctrl+D wherever the Viewport holds the keyboard through one push path,
`edit_actions` (tests press keys through pushed SDL key events, I443), the view-axis widget's lines, and a selected
Camera's frustum and inset, judged with Play by one check, `checkCamera` (`.claude/rules/render.md`). F.2.1 + F.2.2
(#146, `bcee313`): a full-screen start, transparent on Cocoa until full screen (`.claude/rules/boundary-guards.md`,
R42), the window kept as it was left and never under 1024 × 640 points, and View ▸ Viewport's options kept in
`editor_prefs.json` (`docs/09` §8.5). F.2.3 + F.3.1 (#147, `5858176`, macOS 12 / 12): a selection ACT brings its panel
to the front, never a target change, and files dragged in from the file manager are copied, without their sidecars
(R43), into the Assets panel's folder on a worker thread and import; a mouse event ends the drag only when the system
reports no button held (`Context::systemMouseButtonHeld()`; both in `.claude/rules/editor.md`).
Since #141 (`56b4f75`), vcpkg builds kubazip from an overlay port,
`cmake/vcpkg-ports/kubazip/`, because upstream rewrote its history and moved its tags (R41). The overlay goes only with
a baseline bump to vcpkg `504152f3f` or later. **Phase 4 (Scripting) is COMPLETE**, gate met 2026-11-15 on macOS
(`samples/phase-4-scripting/VALIDATION.md`; Windows and Linux pending): the quickjs-ng VM, the `engine` namespace and
its `.d.ts`, esbuild bundling, bytecode, hot reload, `ScriptComponent`, the entity, input and prefab APIs, the C++ SDK,
and play-in-editor with an exact restore. Each task's history is in `docs/10`; R21, R23, R24, R25 and R31 stay open in
`docs/08`. **Next: F.3.2 (New Script and New Scene from the browser), Story 3's next task;
then the rest of Story 3 (F.3.3–F.3.5) and Story 4 (F.4.1, F.4.2), in `docs/tasks/phase-F.md`. Phase G (3D Physics)
follows Phase F — five epics, seventeen tasks and a
four-story map in `docs/tasks/phase-G.md`, Story 1's tasks in the order G.1.1, G.2.1, G.2.2, G.4.1. Phase 5 (Export &
Ship a Game) follows Phase G, starting with its own Step 0a — a `## Stories` section in `docs/tasks/phase-5.md`, gate
first.**

**Three phase gates are still open**, each owing its deliverable rather than code:
- **Phase 0**: macOS-PASS, held open for the Windows/Linux 60 fps sign-off (`samples/phase-0-cube/VALIDATION.md`).
- **Phase 3**: all seven epics closed in code; the gate artifact `samples/phase-3-content/` does not exist, and the
  gate's audible half has never been heard.
- **Phase E**: all 24 tasks merged; the gate artifact `samples/phase-E-editor/` does not exist, and E.1.5's validation
  page has never been run.

No Windows or Linux validation pass exists for any task in any phase. The validation debt is itemised in the
"Validation debt" section of `docs/08-risks.md`.

**Phase E is lettered, not fractioned.** `3.5` and `3.5.1`/`3.5.2` are already Phase 3's skeletal-animation
epic and its tasks, and numbering is append-only, so a "Phase 3.5" would collide with referenced numbers.
In Notion its `Phase #` is `3.5` — a sort key, not an identifier. **Phase F is lettered for the same reason**: `4.5` is
Phase 4's C++-project-mode epic, and its Notion `Phase #` is `4.5`. **Phase G is lettered too**: it runs between Phase F
and Phase 5, and its Notion `Phase #` is `4.75`.

**Where things live.**
- Per-task history (what shipped, what was left out, every trap and dead end) and the merged-task index (PR, merge sha
  and macOS verdict of every task) are in `docs/10-engineering-log.md`. Grep it before re-deriving anything; never read
  it whole.
- The standing rules that govern new work live in `.claude/rules/`, one file per area. Each loads when a file matching
  its `paths` is read or edited, so open the files a change touches before relying on a rule.
- Risks, open decisions, unowned handoffs and the validation debt are in `docs/08-risks.md`.

| Rules file | Loads with | Holds |
|---|---|---|
| `boundary-guards.md` | `engine/**` sources, `runtime/**` | rule #3's eight backends, the guard/probe pairs, the audio subsystems |
| `build-and-guards.md` | `CMakeLists.txt`, `cmake/**`, `.github/**`, the boundary probes | guard design, the `find_package` boundary, generated sources, grep traps |
| `ci-portability.md` | every C++ source, CI workflows | what fails on MSVC, libstdc++ or the Linux clang-tidy lane alone |
| `tests.md` | `tests/**` | the test method, the sabotage method, measuring totals, case ids, fixtures |
| `numerics.md` | engine, editor, test and sample sources | floating-point facts |
| `render.md` | `engine/render`, `engine/rhi`, `engine/scene_render`, `shaders/`, the viewport's editor sources | GPU and rendering rules |
| `components.md` | `engine/scene*`, `engine/reflect`, `tools/reflect-gen`, the Inspector and its tests | built-in components, reflection, serialization |
| `scripting.md` | `engine/script/**`, the script tests | the quickjs-ng embedding |
| `cooked-assets.md` | `engine/assets`, `tools/cooker`, the cooker tests | cooked formats, the determinism manifest |
| `reflect-gen.md` | `tools/reflect-gen`, `engine/reflect` | the generator |
| `editor.md`, `editor-invariants.md`, `editor-projects.md` | `editor/**`, `tests/editor/**` | conventions, panels, focus, scenes and projects |
| `editor-assets.md` | the editor's asset, material and thumbnail sources | the AssetDatabase, browser, watcher, materials, thumbnails |
| `editor-importers.md` | the editor's importer sources | glTF, FBX, OBJ, Blender and Assimp import |
| `session-end.md` | every session (it has no `paths`) | the closing line of a session, and no process left running |

### The phase table

| | State |
|---|---|
| **Phase 0** — Foundations & First Triangle | Complete in code. Gate **macOS-PASS**, held **OPEN** pending Windows/Linux 60 fps sign-off (`samples/phase-0-cube/VALIDATION.md`). |
| **Phase 1** — Reflection, ECS & Serialization | **COMPLETE.** Gate reached, macOS-validated; Windows/Linux render rows pending (`samples/phase-1-scene/VALIDATION.md`). |
| **Phase 2** — Editor | **COMPLETE, gate met 2026-08-02.** All six epics closed and macOS-validated; Windows/Linux rows pending for every task (`editor/VALIDATION.md`). Gate artifact: `samples/phase-2-editor-scene/` — data, deliberately not `add_subdirectory`'d. |
| **Phase 3** — Asset Pipeline & 3D Content | **OPEN.** All seven epics (3.1–3.7) **CLOSED in code**. What is left is the gate below and the validation debt. |
| **Phase 3 gate** | Drop a rigged glTF/FBX in → PBR materials + shadows + a playing animation + **an audible sound**. The audible half exists in code as of 3.7.2 and **has never been heard on any platform.** |
| **Phase E** — Editor Experience | **OPEN.** Epics E.1–E.6 **CLOSED in code** — 24 of 24 merged, see the merged-task index in `docs/10` (E.6.4, `52a5b68`, the last). What is left is the gate below — its artifact `samples/phase-E-editor/` does not exist yet — and ONE unrun validation page (E.1.5), the whole of this OS's remaining Phase E risk. |
| **Phase E gate** | Open a project and land in the scene you were last editing, on a lit grid floor under a sky; create a Cube from the menu, drop a material on it and see it shade; aim a spot light with a visible gizmo; rename, move and delete assets without leaving the editor. Gate artifact: `samples/phase-E-editor/`. |
| **Phase 4** — Scripting | **COMPLETE, gate met 2026-11-15.** All seven epics closed and every task merged and macOS-validated: Epic 4.1 — 4.1.1 (#123) and 4.1.2 (#124); Epic 4.2 — 4.2.1 (#125) and 4.2.2 (#126); Epic 4.3 — 4.3.1 (#127), 4.3.2 (#129), 4.3.3 (#130) and 4.3.4 (#131); Epic 4.4 — 4.4.1 (#132), 4.4.2 (#133), 4.4.3 (#134), 4.4.4 (#135) and 4.4.5, the small TypeScript game (#140); Epic 4.5 — 4.5.1 and 4.5.2 together (#136); Epic 4.6 — 4.6.1 with 4.7.1 (#137); Epic 4.7 — 4.7.1 (#137), 4.7.2 (#138), and 4.7.3 and 4.7.4 together (#139). Every story's demo passed on a build of `main`. Windows/Linux rows pending for every task (`docs/08`'s validation debt). |
| **Phase 4 gate** | Press Play in the editor: hot-reloaded TS or native C++ drives entities; press Stop: the scene restores exactly. **Met 2026-11-15** on macOS, 3 / 3 gate lines, none NOT EXECUTABLE (`samples/phase-4-scripting/VALIDATION.md`). Gate artifact: `samples/phase-4-scripting/` (the two-language demo). |
| **Phase F** — Editor Workflow | **IN PROGRESS.** Nine of fifteen tasks merged, and **Epics F.1 and F.2 are CLOSED in code**: F.1.1 2026-11-29 (#142, `4be43b1`), macOS 8 / 8, which committed the gate project; F.1.2 2026-12-01 (#143, `961894f`), macOS 12 / 12; F.1.3 + F.1.4 2026-12-03 (#144, `73201b2`), macOS 14 / 14, one row NOT EXECUTABLE; F.1.5 2026-12-06 (#145, `28e745f`), macOS 9 / 9, one row NOT EXECUTABLE; F.2.1 + F.2.2 2026-12-09 (#146, `bcee313`), macOS 14 / 14, one row NOT EXECUTABLE; F.2.3 + F.3.1 2026-12-14 (#147, `5858176`), macOS 12 / 12. **Stories 1 and 2 DONE**: Story 1's demo ran 6 / 6 on a build of `main` on 2026-12-14, Story 2's 5 / 5 on 2026-12-09. Story 3 continues with F.3.2. Epics F.1 (viewport selection & orientation), F.2 (window, menus & panels), F.3 (assets & scenes), F.4 (iteration speed) — 15 tasks, cut into four stories in `docs/tasks/phase-F.md`. |
| **Phase F gate** | Open the editor and it fills the screen; drag a model in from the file manager and it imports; click the object under the cursor, even one behind another object's bounding box, and delete it with the Delete key; select a camera and see what it sees; create a script and a second scene from the browser and switch scenes from the breadcrumb; save a script while the game plays and see the change at once. Gate artifact: `samples/phase-F-workflow/` (its project committed by F.1.1). |
| **Phase G** — 3D Physics | **After Phase F, planned 2026-11-16, not started.** Epics G.1 (physics core: Jolt behind `engine/physics`), G.2 (bodies & colliders in the scene), G.3 (physics for gameplay), G.4 (physics in the editor), G.5 (sample & SDK) — 17 tasks, cut into four stories in `docs/tasks/phase-G.md`. No physics code exists yet: `engine/physics/` holds a `.gitkeep` and Jolt is not in `vcpkg.json`. |
| **Phase G gate** | In the editor, give a cube a Rigid Body and a collider and see the collider drawn around it; press Play and it falls, lands on the floor and comes to rest; a ball pushed by a script knocks over a stack of crates; a character walks up a ramp and stops at a wall; a door swings on its hinge when the character pushes it; a script hears a trigger volume and finds a crate with a raycast; press Stop and the scene restores exactly; and the same scene runs as a native C++ game. Gate artifact: `samples/phase-G-physics/`. |
| **Phase 5** — Export & Ship a Game | **After Phase G, not started.** Step 0a first: its story map (`docs/tasks/phase-5.md` has no `## Stories` section yet). Gate: a downloadable, playable 3D game made entirely in Aero Engine (desktop); artifact `samples/phase-5-game/`. |

### Engine layers, in dependency order

`core` → `assets` → `audio` → `platform` → `rhi` → `render` → `reflect` → `scene` → `scene_render` →
**`scene_audio`** → `scene_serialize`, and **`script`** (on `core`, since 4.2.1 `scene`, since 4.3.2 `assets`, PRIVATE, since 4.3.4 `reflect`, PRIVATE, and since 4.4.3 `platform`, PRIVATE), plus `/editor` (`aero_editor_core` +
`aero_editor`) and
`/tools` (`reflect-gen`, `shaderc`, `cooker`). **`/runtime` is still empty** — it arrives in Phase 5.

### Test inventory — measured, never remembered

**After F.2.3 + F.3.1 (#147)**, measured on both presets and on fresh build directories at `8cd6aeb` (the merge's
second parent, the same tree as `5858176`), with both reduced configurations configured fresh.

| Measurement | Value |
|---|---|
| `ctest -N` | **234** in both presets; **221** shader-tools-OFF (exactly the 13 `shaderc.*` removed), **107** reflect-tools-OFF (120 `reflect-gen.*`, four doctest binaries and `typescript.clean` / `typescript.broken` / `typescript.sample` removed), nothing added in either; `cooker.*` **81 / 81 / 81**; an `AERO_SDK` tree is 234 + 6 (`sdk.*`), and `ctest --preset macos-sdk` selects those six |
| doctest, seven binaries | **2109 / 2808 / 530 / 52 / 77 / 14 / 28** (`aero_tests` +8: WN16–WN23; shell +45: RT31–RT47, AV78–AV80, AH21, GI16, DF1–DF32, RT15–RT23 retired, TR15 still skipped by default; ImGui +38: I491–I528; no component); reflect-tools-OFF `aero_tests` **2077**, shader-tools-OFF **1969** |
| guards | math **705**, platform **100**, rhi **201**, scene **100**, golden-rule **203**, project-no-delete **A=10 B=126** (2 permitted), audio **11-3-77**, probes **7-79**, script **183-100-20** |
| `git ls-files` | `editor/src/*.cpp` **126**, `editor/include/aero/editor/*.hpp` **93** |

The seven doctest binaries, in order: `aero_tests`, `aero_editor_shell_test`, `aero_editor_imgui_test`,
`aero_scene_serialize_test`, `aero_editor_inspector_test`, `aero_reflect_meta_test`, `aero_reflect_json_test`.
**On a task that adds no component, only the binaries it writes cases into may move.** A moved
`aero_scene_serialize_test` or `aero_editor_inspector_test` means a component crept in; the two reflect
binaries generate from a fixture aggregator, not the built-in list. **A third guard moving on a task that adds
no target is a stop-and-find-out** — math and project-no-delete prong B move with new tracked C-family files
(prong B only for `editor/src/*.cpp`); platform, rhi, scene, golden-rule and script count engine and runtime files, so
they move only with new ones; audio's and probes' last figures count CMake files. As measured: a new target moved
every guard's figures but project-no-delete's (4.1.1, which opened script's); new `engine/script` files and tests with
no target moved math, rhi, golden-rule and script (4.1.2, 4.2.1, 4.3.3, 4.3.4, 4.4.2, and 4.4.3 with
`script_api_input.cpp` and the internal `input_names.hpp`); a new public engine header added platform and scene to
those four (4.3.2, 4.4.1, 4.4.4); new `editor/src` files moved math and project-no-delete's B, a new entry in its forbidden
list its A (4.3.1's `script_transpiler.cpp`), and a new `.cmake` file audio's and probes' last figures (4.2.2, 4.3.1).
Epic 4.5's four new targets, none an engine library, moved no engine guard: seven C-family files moved math and B, Check
A's ninth entry its A, and thirteen CMake files audio's and probes' last figures. 4.7.3 + 4.7.4's six new C-family files
(`play_recovery.hpp`, `play_recovery.cpp`, `play_scripts.hpp`, `play_scripts.cpp` and their two tests) moved math, the
two in `editor/src` B, and `play_recovery.cpp`'s entry in Check A its A. 4.4.5 added no C-family file and no target, and
no guard moved; `typescript.sample` moved `ctest -N` alone. F.1.1 made the private `src/primitives.hpp` the public
`primitive_geometry.hpp`, which moved platform, scene and script's public-header figure (not rhi or golden-rule),
and its four new C-family files moved math and, with `pick_geometry.cpp`, B. #141's two `.cmake` files moved audio's
and probes' last figures. F.1.2 added no file and no target, and no guard moved. F.1.3 + F.1.4's three new C-family
files (`edit_actions.hpp`, `edit_actions.cpp`, `edit_actions_test.cpp`) moved math and, with `edit_actions.cpp`, B.
F.1.5's two new C-family files (`camera_preview.hpp`, `camera_preview.cpp`) moved math and, with `camera_preview.cpp`,
B. F.2.1 + F.2.2's seven new C-family files moved math and, with `editor_window.cpp` and `viewport_options.cpp`, B;
one of them, the private engine header `full_screen_reveal.hpp`, moved rhi, golden-rule and script's first figure,
not platform or scene. F.2.3 + F.3.1's five new C-family files (`file_drop.{hpp,cpp}`, `file_drop_copy.{hpp,cpp}`,
`file_drop_test.cpp`) moved math and, with `file_drop.cpp` and `file_drop_copy.cpp`, B; no engine guard moved.

How to measure and compare these figures: `.claude/rules/tests.md`.

> **Before touching a subsystem, read its entry in `docs/10-engineering-log.md`.** That file is the full
> per-task history: what shipped, what was deliberately left out, the traps found, and the dead ends that must
> never be retried (the lavapipe LSan leak, `LD_PRELOAD`, vcpkg's `sdl3-shadercross` on macOS, …). It is
> deliberately *not* auto-loaded — grep it before re-deriving anything.

**Maintenance.** Rewrite "Current state" as the position moves; never append history to it. A merged task adds its row
to the merged-task index and its entry to `docs/10-engineering-log.md`, updates the phase table and "Current state",
records new risks and unowned handoffs in `docs/08-risks.md`, and puts a new standing rule into the rules file for its
area, never here. Keep this file under about 250 lines: it loads into every session, and it has swollen three times
(to 207 k, 121 k and 134 k characters) when history or rules accumulated in it.

## Build, test & lint

A fresh clone needs the vcpkg submodule: `git clone --recurse-submodules`, or `git submodule update --init` after a plain clone.

```bash
cmake --preset macos-debug          # or macos-release; windows-*/linux-* are gated to their host
cmake --build --preset macos-debug
ctest --preset macos-debug          # prefix AERO_REQUIRE_GPU=1 to rehearse the CI ratchet
```

Six presets — `{macos,windows,linux}-{debug,release}` — each gated to its host OS by preset conditions, building into `build/<preset>/`.
Three more, `{macos,windows,linux}-sdk` (4.5.1), build the installable C++ SDK (`docs/04`, "The C++ SDK") and install it into `build/sdk/<preset>`.

- **`*-debug`** — ASan/UBSan via `AERO_ENABLE_SANITIZERS` → `cmake/sanitizers.cmake` (Windows: ASan only, MSVC has no UBSan).
- **`*-release`** — `AERO_ENABLE_PROFILING=ON` links the pinned Tracy 0.13.1 client into `aero::profiling` and defines `AERO_PROFILING_ENABLED`. Tracy is dev-builds-only — never Debug, never the runtime — enforced by default-OFF plus link gating, not convention. Use the `AERO_PROFILE_*` macros from `<aero/core/profiler.hpp>`, which no-op when profiling is off.
- **`AERO_REQUIRE_GPU`** — unset, GPU-gated tests skip loudly; set (as all three CI lanes do), a missing GPU is a hard failure.
- **`-DAERO_SHADER_TOOLS=OFF` / `-DAERO_REFLECT_TOOLS=OFF`** — escape hatches for constrained or offline machines. CI never sets them OFF; both must stay green.

**The first configure is slow and needs network.** It bootstraps vcpkg, builds SDL3 from source, and builds the SDL_shadercross toolchain from source into `~/.cache/aero-engine/shadercross` — once per machine, not per preset or worktree. Later configures are instant and fully offline. `reflect-gen` additionally needs a system LLVM 18 (`brew install llvm@18`, `apt install libclang-18-dev llvm-18-dev`, or `choco install llvm --version=18.1.8`); override discovery with `-DAERO_LLVM_ROOT=…`.

**Pinning invariant:** `builtin-baseline` in `vcpkg.json` and the `/vcpkg` submodule commit are the **same SHA**. Bump them together, never separately — a CI job asserts it.

**Lint locally before pushing.** clang-format alone does not catch what CI's clang-tidy rejects, and a local format pass has been proven not to predict CI:

```bash
clang-format-18 --dry-run --Werror <files>
SDKROOT=$(xcrun --sdk macosx15.4 --show-sdk-path) \
  clang-tidy-18 -p build/macos-debug --warnings-as-errors='*' <files>
```

CI (GitHub Actions; macOS + Windows + Ubuntu) configures, builds and tests all six presets on every push to `main` and every PR, plus a `lint` job running clang-format, clang-tidy, the vcpkg-baseline guard, and the **nine** architecture guards in `.github/scripts/`: `check-math-boundary.sh`, `check-platform-boundary.sh`, `check-rhi-boundary.sh`, `check-scene-boundary.sh`, `check-golden-rule.sh`, `check-project-no-delete.sh`, `check-audio-boundary.sh`, `check-boundary-probes.sh`, `check-script-boundary.sh`. The count is measured, not remembered — `ls .github/scripts/`.

Path-scoped working rules live in `.claude/rules/` and load only when the matching files are opened — the table in "Current state" lists them.

## The three project rules (non-negotiable)

1. **Golden architecture rule** — the editor depends on the engine; the engine NEVER depends on the editor. Enforced by CI guards: no `#include` under `/engine` or `/runtime` may reference `/editor`, and the runtime binary must never link ImGui, Assimp, or libclang.
2. **Deliverable rule** — every phase ends in something playable or usable; a phase without a deliverable is not finished.
3. **Boundary rule** — no third-party type crosses the engine's public API. Not `glm::vec3`, not an SDL handle, not a miniaudio type. Everything lives behind the engine's own types (e.g. `engine::Vec3` wraps GLM inside `core/math`).

## Architecture (planned — full detail in docs/03)

Layers; each depends only on layers below it, and `core` depends on nothing:

- `/editor` (3 desktop platforms) — Dear ImGui, panels, gizmos, undo/redo, **importers**, exporter
- `/engine` (5 platforms) — subsystems in dependency order: `core` (handles, math, jobs, log, VFS, time) → `platform` (SDL3 wrapper) → `rhi` (SDL_GPU wrapper — the escape hatch for future ray tracing; treat as sacred) → `render`, `scene` (EnTT), `physics` (Jolt 3D / Box2D 2D), `audio` (own graph → miniaudio backend), `assets`, `script` (quickjs-ng), `reflect`
- `/runtime` (5 platforms) — game loop, `.pak` loading, per-platform entry points
- `/tools` — `reflect-gen` (libclang codegen), `shaderc` (HLSL → DXIL/MSL/SPIR-V via SDL_shadercross), `cooker`, `packager`

Load-bearing decisions (rationale in `docs/02-adrs.md` — settled ADRs are not re-litigated):

- **Handles, not pointers** for every resource: `Handle<Tag>` = `{index: u32, generation: u32}`. Never manual `new`/`delete`; RAII everywhere. ASan/UBSan run in CI on every commit.
- **Reflection is the spine (ADR-004).** `tools/reflect-gen` parses `[[engine::component]]` annotations with libclang and generates four consumers: `entt::meta` registration (inspector), JSON/binary serialization (scenes on disk), quickjs-ng bindings (script API), and `.d.ts` files (VSCode autocomplete). Write a component once; all four stay in sync. Built in Phase 1, before anything depends on it. Start with the minimal subset: plain structs + primitives + `Vec3`/`Quat`.
- **Asset flow:** source files (`.blend`/`.fbx`/`.obj`/…) → importer (editor-only: ufbx, tinyobjloader, Assimp, Blender invoked as external CLI) → canonical **glTF 2.0** + `.meta` file (stable GUID, committed to git) → cooker (per-platform binaries: KTX2/Basis textures, GPU buffers, script bytecode, compiled shaders) → packager (`game.pak` + precompiled runtime).
- **Two export models (ADR-008).** TypeScript projects: instant export — cooked assets packed next to a CI-precompiled runtime; user needs no toolchains (the Godot model). C++ projects: native compile + link per platform (the Unreal model). The language is fixed per project at creation and never mixed.
- **Dependency placement is an invariant:** ImGui, ImGuizmo, Assimp, ufbx, tinyobjloader, stb_image are editor/tools-only; libclang is tools-only; Tracy is dev-builds-only. An editor-only dependency linked into `/engine` or `/runtime` is an architecture bug, not an optimization issue.

## Conventions (docs/04)

- **C++20** baseline; C++23 features only where Clang, MSVC, and GCC all support them.
- Naming: `PascalCase` types, `camelCase` functions/variables, `SCREAMING_SNAKE_CASE` compile-time constants, `snake_case` files/directories. Everything under `engine::` (subsystem sub-namespaces like `engine::rhi` as needed).
- Headers: `#pragma once`; public headers expose only engine types; no `using namespace` in headers.
- Errors: no exceptions across public API boundaries — explicit result/status types, asserts in debug; handles return invalid rather than throw.
- Git: trunk-based; short-lived feature branches merged to `main` via PR even solo; `main` is always green. Conventional-commit style (`feat:`, `fix:`, `refactor:`, `docs:`, `build:`, `ci:`, `test:`), imperative mood. Phases and releases are tagged. `.meta` files are committed; cooked/build output is gitignored. **Do not add a `Co-Authored-By` trailer to commits.** **Merge with a MERGE COMMIT (`gh pr merge <n> --merge`), never a squash** — the plans deliberately split a task into one green commit per step, and a squash discards every one of them in favour of a single new GitHub-authored commit, which both loses the bisectable per-step history and drops the contributions (GitHub counts only commits that land on the default branch). PRs #22–#26 used merge commits, #38–#45 were squashed (the regression), and #46 onward restores merge commits.
- CI (GitHub Actions, macOS + Windows + Ubuntu, from commit #1): Debug build with ASan/UBSan + Release build, codegen steps, doctest unit tests, the **nine** architecture guards that exist today — math-boundary (no `<glm/...>` outside `engine/core/src/math/glm_backend.cpp`, the single allowlisted file; **not** the looser "outside `core/math`", which would license GLM in the public math headers), platform-boundary, rhi-boundary, scene-boundary, golden-rule, project-no-delete, and since 3.7.3 audio-boundary (the no-vcpkg property of `engine/assets`/`engine/audio`/`engine/scene_audio`'s CMakeLists + a miniaudio token ban over both audio roots, sources included) and boundary-probes (every `aero_*_boundary_probe` links exactly one `aero::` library, `PRIVATE`, with the probe set derived from `tests/CMakeLists.txt`), and since 4.1.1 script-boundary (no quickjs token in a public engine header, none in `engine/`/`runtime/` outside `engine/script/src`); each created by its owning task, see `docs/04` — and format/lint checks. *(Runtime-purity is planned for its owning phase (5.2.2) and does **not** exist yet; do not cite it as live.)*

## Scope discipline

`docs/06-scope-and-non-goals.md` is load-bearing. Before anything is added to v1.0 it must pass all three: (1) serves the edit → script → play → export loop; (2) needed by a real shippable game in Phase 5; (3) maintainable solo without derailing the 20–32-month horizon. Explicit v1 non-goals include ray tracing/mesh shaders, Nanite-style geometry, baked GI, terrain, visual scripting, networking, web/WASM export, a mobile editor, and FMOD/Wwise in core. Deferred items live in `docs/future-roadmap.md`.

Some decisions are deliberately deferred (`docs/08-risks.md`): forward+ vs deferred rendering (Phase 8, with Tracy data), ImGui's long-term role, migration to C++26 `std::meta`, GLM → RTM swap. Do not resolve them early.

## Documentation map

- `docs/` is the source of truth for scope and architecture. Execution tracking lives in Notion ("Aero Engine — Build Tracker", linked in README): three linked databases (Phases → Epics → Tasks); phases/epics/tasks are rows, **subtasks are to-do checklists inside their task's page**. On any conflict, the docs win and Notion gets corrected.
- **When a validation status changes, update this file's state block as well as the task's validation page** — the state block is the authoritative summary of where every task's gate stands.

| Doc | Contents |
|---|---|
| `docs/00-overview.md` | Objective, rules, platform matrices, stack table, horizon |
| `docs/01-tech-stack.md` | Choice per layer, licenses (MIT-compatibility is a hard requirement), accepted stack limits |
| `docs/02-adrs.md` | ADR-001…008 with discarded alternatives |
| `docs/03-architecture.md` | Layers, repo layout, handles, asset flow, export models, reflection consumers |
| `docs/04-conventions-setup.md` | C++ style, git, CMake/vcpkg, CI guards, testing strategy |
| `docs/05-roadmap.md` | Phases 0–8 with deliverable gates |
| `docs/06-scope-and-non-goals.md` | What v1.0 is and is not |
| `docs/07-tasks.md` | Task index: legend, numbering conventions, per-phase links |
| `docs/tasks/phase-{0..8}.md`, `docs/tasks/phase-E.md`, `docs/tasks/phase-F.md`, `docs/tasks/phase-G.md` | Full breakdown per phase: epics → tasks → subtasks, each task with goal + deliverable. **Phase E** (Editor Experience) executes between 3 and 4, and **Phase F** (Editor Workflow) then **Phase G** (3D Physics) between 4 and 5; all three are lettered because `3.5` and Phase 4's epic numbers are already taken — see `docs/07`'s numbering conventions |
| `docs/08-risks.md` | Risk register, open + resolved decisions, unowned handoffs |
| `docs/09-file-formats.md` | Scene schema v1 (entity/components/version), canonical form, versioning & evolution policy |
| `docs/10-engineering-log.md` | **Per-task build history** — what each task shipped and deliberately did not, traps found, dead ends never to retry, and per-task build/dependency impact. Not normative; not auto-loaded. Read the relevant entry before touching a subsystem. |
| `docs/future-roadmap.md` | v2 / v3–v4 deferred features |
| `.claude/rules/*.md` | Path-scoped working rules, loaded only when matching files are opened; the table in "Current state" lists the files and what each holds |
