#pragma once
// Aero Engine — EditorApp: the editor's application shell (task 2.1.3, D1/D4/D11). ImGui-FREE BY
// RULE (D9/AC-3) — this header exposes engine + std types only. Owns the ImGui host, the panel
// registry, and the frame clock, and turns the loop into a callable tick() (run() is
// `while (tick()) {}`), which is what makes it drivable N-frames-at-a-time from a test.

#include <aero/core/content_hash.hpp>  // task 3.1.2: assetContentHashForPath()'s return type
#include <aero/core/guid.hpp>          // task 3.1.1: assetGuidForPath()'s return type (AC-39)
#include <aero/core/time.hpp>
#include <aero/editor/asset_cache.hpp>     // task 3.1.2: ImportChange -- assetImportChangeForPath()'s return
                                           // type; used directly, not left to transitively arrive.
#include <aero/editor/asset_view.hpp>      // code-review finding 4: AssetViewMode, by VALUE in
                                           // requestAssetBrowserViewMode's signature -- used directly,
                                           // not left to arrive transitively. ImGui-free (A17), so it
                                           // does not breach this header's ImGui-FREE-BY-RULE contract.
#include <aero/editor/asset_watcher.hpp>   // task 3.1.4: a VALUE member (assetWatcher) and a VALUE
                                           // field on EditorAppConfig (assetWatch) both need the
                                           // definition -- the asset_database.hpp precedent below.
                                           // ImGui-free and entt-free, so this header's
                                           // ImGui-FREE-BY-RULE contract is intact.
#include <aero/editor/asset_database.hpp>  // task 3.1.1: a VALUE member (assetDatabase) needs the
                                           // definition -- the command_stack.hpp/entity_ops.hpp
                                           // precedent below. Transitively brings project_files.hpp,
                                           // already a public editor header, ImGui/entt/<filesystem>-free.
#include <aero/editor/command_stack.hpp>   // a VALUE member needs the definition (the selection.hpp /
                                           // panel_registry.hpp precedent), unlike panel_context.hpp,
                                           // which holds a reference and forward-declares.
#include <aero/editor/context_router.hpp>  // task E.3.2 -- a VALUE member (contextRouter) needs the
                                           // definition, the command_stack.hpp precedent. PURE:
                                           // ImGui-free, entt-free, World-free, so this header's
                                           // ImGui-FREE-BY-RULE contract is intact.
#include <aero/editor/create_menu.hpp>     // task E.5.2 -- CreateKind by value in two seams; PURE
#include <aero/editor/edit_actions.hpp>    // task F.1.3 -- EditAction, by value in the request seam
#include <aero/editor/editor_prefs.hpp>    // task F.2.1 -- a VALUE member (editorPrefsDocument); PURE
#include <aero/editor/editor_theme.hpp>    // task E.6.1 -- EditorAppConfig's clear reads the theme; PURE
#include <aero/editor/editor_window.hpp>   // task F.2.1 -- EditorAppConfig::managedWindow, a WindowStateTracker; PURE
#include <aero/editor/entity_ops.hpp>      // a VALUE member (rootOrder) needs RootOrder's definition
#include <aero/editor/file_drop.hpp>       // task F.3.1 -- a VALUE member (fileDropSession); PURE
#include <aero/editor/gizmo.hpp>           // task E.6.2 -- a VALUE member (transformTools); PURE and ImGui-free
#include <aero/editor/imgui_layer.hpp>
#include <aero/editor/material_session.hpp>      // task 3.4.2 -- a VALUE member (materialSession) needs
#include <aero/editor/project_ui_view.hpp>       // task E.6.4 -- a VALUE member (projectUiRecordValue); PURE
#include <aero/editor/shell_chrome_record.hpp>   // task E.6.2 -- a VALUE member (chromeRecord); PURE
#include <aero/editor/status_bar.hpp>            // task E.6.2 -- a VALUE member (frameReadout); PURE
#include <aero/editor/viewport_options.hpp>      // task F.2.2 -- the pending request, by value; PURE
                                                 // the definition, the asset_database.hpp precedent.
                                                 // ImGui-free, render-free and GPU-free, so this
                                                 // header's ImGui-FREE-BY-RULE contract is intact; it
                                                 // brings MaterialDocument, which the one-shot below
                                                 // holds by value.
#include <aero/editor/model_import_session.hpp>  // task 3.2.1 -- a VALUE member (importSession), held
                                                 // to the same `noexcept = default` move requirement
                                                 // as assetDatabase and assetWatcher
#include <aero/editor/asset_drag.hpp>            // task 3.1.5 -- the three drop-request structs, held by
                                                 // value in the one-shots below. PUBLIC and PURE.
#include <aero/editor/panel_registry.hpp>
#include <aero/editor/parked_scene.hpp>        // task 4.7.2 -- a VALUE member (parkedScene); PURE
#include <aero/editor/play_recovery.hpp>       // task 4.7.3 -- a VALUE member (playRecord); PURE
#include <aero/editor/play_session.hpp>        // task 4.7.1 -- a VALUE member (playSessionValue); PURE
#include <aero/editor/scene_asset_ledger.hpp>  // task 3.1.5 -- a VALUE member (sceneAssetLedger) needs
                                               // the definition, the asset_database.hpp precedent. It
                                               // is PURE: no GPU call, no disk, no ImGui.
#include <aero/editor/scene_session.hpp>       // task 2.5.1: VALUE members SceneSession/FileFlow need the
                                               // definition, the command_stack.hpp precedent above.
#include <aero/editor/selection.hpp>
#include <aero/platform/event.hpp>  // task 4.7.1 -- requestGameInputEvent / pendingGameEvents
#include <aero/rhi/types.hpp>
#include <aero/scene/transform.hpp>  // task 3.1.5: instantiateModelDrop's root placement, by reference
#include <aero/scene/world.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace engine::platform {
class Window;  // task 2.5.1 (F14): a POINTER member needs only the name -- a precedent already set
               // below for ViewportPanel/ConsolePanel/EditorCamera. Keeps this header light (2.1.3 D9).
}  // namespace engine::platform

namespace engine::render {
class RenderTarget;  // task E.4.5: materialThumbnailTargetFor returns a POINTER, so the NAME is enough here
}  // namespace engine::render

namespace engine::editor {

class ViewportPanel;       // task 2.2.3: src-private (editor/src/viewport_panel.hpp). Only the NAME is
                           // needed here, so this PUBLIC header stays free of viewport_panel.hpp's
                           // engine includes and stays ImGui/entt-free.
class ConsolePanel;        // task 2.2.5: src-private (editor/src/console_panel.hpp). Only the NAME is
                           // needed here, so this PUBLIC header stays free of console_panel.hpp and
                           // therefore of <aero/editor/console_model.hpp> as well.
class EditorCamera;        // task 2.3.1: PUBLIC (editor/include/aero/editor/editor_camera.hpp). Only the
                           // NAME is needed here -- viewportCamera() returns a pointer -- so this header
                           // keeps its include weight, exactly as it already does for ViewportPanel and
                           // ConsolePanel.
class DialogChannel;       // task 2.5.1: src-private (editor/src/file_dialog.hpp). Only the NAME is needed
                           // here for the shared_ptr member -- the ViewportPanel/ConsolePanel precedent.
class AssetBrowserPanel;   // task 2.2.4: src-private (editor/src/asset_browser_panel.hpp). Only the
                           // NAME is needed here for the reconcile's non-owning pointer -- the
                           // ViewportPanel/ConsolePanel precedent, applied a third time.
class ImportDetailsPanel;  // task 3.2.1: src-private (editor/src/import_details_panel.hpp). Only the
                           // NAME is needed here -- the ViewportPanel/ConsolePanel/AssetBrowserPanel
                           // precedent, a fourth application.
class MaterialPanel;       // task 3.4.2: src-private (editor/src/material_panel.hpp). Only the NAME is
                           // needed here -- the same precedent, a fifth application.
class HierarchyPanel;      // task 3.1.5: src-private. The drop drain needs its one-shot taker, so the
                           // non-owning pointer joins the four above -- a sixth application.
class InspectorPanel;      // task 3.1.5: src-private. setDatabase(&assetDatabase) is reconciled beside
                           // the Material panel's, so this pointer joins them too -- a seventh.
struct AssetPickerState;   // task E.3.3: src-private (editor/src/asset_picker.hpp). A STRUCT, declared
                           // with the matching tag so clang does not warn under -Wmismatched-tags.
class ThumbnailService;    // task E.3.3: src-private (editor/src/thumbnail_service.hpp). Held through a
                           // unique_ptr for exactly the SceneAssetLoader reason -- it owns a
                           // ThumbnailStore, whose header is src-private and GPU-touching, and
                           // editor_app.hpp is a PUBLIC header that exposes engine + std types only.
class ScriptTranspiler;    // task 4.3.1: src-private (editor/src/script_transpiler.hpp), held through a
                           // unique_ptr, the thumbnails posture.
class PlayScripts;         // task 4.7.4: src-private (editor/src/play_scripts.hpp), held through a unique_ptr,
                           // the ScriptTranspiler posture: no public editor header names a script type.
class FileDropCopy;        // task F.3.1: src-private (editor/src/file_drop_copy.hpp), the editor's one worker thread,
                           // held through a unique_ptr, the PlayScripts posture.
class SceneAssetLoader;    // task 3.1.5: src-private (editor/src/scene_asset_loader.hpp). Held through
                           // a unique_ptr, which is legal with an INCOMPLETE type here because
                           // ~EditorApp is defined OUT OF LINE in editor_app.cpp, where the definition
                           // is in scope. The same reason DialogChannel above can be a shared_ptr.

struct EditorAppConfig {
    // task E.6.1: the theme's shell clear, value unchanged from 2.1.1.
    rhi::Color clearColor{EDITOR_THEME.clear.shell.r, EDITOR_THEME.clear.shell.g, EDITOR_THEME.clear.shell.b,
                          EDITOR_THEME.clear.shell.a};
    bool persistLayout = true;          // -> ImGuiLayer (imgui.ini); false in tests
    bool registerDefaultPanels = true;  // the five 2.2.x placeholders (D8)
    // The default new-scene contents (D9): Main Camera + Directional Light + Cube, so a freshly
    // launched editor is not an empty box and 2.2.3's viewport has something to render. Tests that
    // want a clean World set it false.
    bool seedDefaultScene = true;
    // Frame-rate ceiling applied ONLY while the window has no keyboard focus (D4). <= 0 disables the
    // throttle entirely — what the GPU smoke test uses so its frames stay unpaced + deterministic.
    float unfocusedFrameCapHz = 20.0F;
    // Task 2.6.1 (WAS `projectRoot`): a project DIRECTORY or a .../project.json path, as UTF-8.
    // EMPTY => the no-project state (D0), which is first-class and NOT an error: menus, panels,
    // docking, undo/redo and scene save/load all keep working; the Asset Browser simply has nothing
    // to show and a Welcome window offers the two ways out. NOT validated here (2.2.4's D17,
    // preserved): a bad path is one ERROR plus the no-project state, and the editor still opens,
    // docks and quits cleanly (AC-32). aero_editor's optional argv[1] writes this field.
    std::string projectPath;
    // Task 2.6.1 (D15): with no `projectPath`, open the first recents entry that HAS a project.json
    // on disk. TRUE is the shipping behaviour and therefore the default, matching
    // registerDefaultPanels / seedDefaultScene / persistLayout -- which makes a forgotten opt-out a
    // real footgun, so EVERY EditorAppConfig literal under tests/ sets it false and an AC-level grep
    // holds that line.
    bool restoreLastProject = true;
    // Task 2.6.1 (D15, the second defence): where the recents list lives. EMPTY =>
    // defaultRecentProjectsPath(). The two test sites that enable the restore path (I23, and task
    // E.6.4's e64AppRestoring) point this at a TempDir file, so even with restore ENABLED no test ever
    // touches the real pref directory.
    std::string recentProjectsPath;
    // Where imgui.ini lives. EMPTY => ImGuiLayer's own exe/pref-relative derivation, which is what
    // ships. This exists for the SAME reason recentProjectsPath above does, and it is the second
    // instance of the same lesson: a machine-wide file a test needs to drive is untestable until the
    // test can point it somewhere else. Any test that sets persistLayout TRUE must set this too, or
    // it writes the developer's real editor layout -- 2.6.1's BLOCKING-2 in a new costume.
    std::string layoutIniPath;
    // task 3.2.4 (D13, the recentProjectsPath/layoutIniPath precedent, a THIRD instance): where the
    // machine-local tool preferences live -- the one place the user-chosen Blender path is persisted.
    // EMPTY => defaultToolPrefsPath(). ANY test that can reach the Blender resolve path MUST set this,
    // or it writes the developer's real editor_tools.json -- 2.6.1's BLOCKING-2 in a third costume
    // (AC-47), and this tree has shipped that exact bug once already.
    std::string toolPrefsPath;
    // task E.3.2 (D14, the recentProjectsPath/layoutIniPath/toolPrefsPath precedent, a FOURTH
    // instance -- and the one with a DIFFERENT default rule, stated here rather than discovered):
    // where the machine-local editor UI preferences live. EMPTY has TWO meanings, selected by
    // persistLayout:
    //   persistLayout == true  => defaultEditorPrefsPath()
    //   persistLayout == false => NO FILE AT ALL -- read nothing, write nothing, session-only
    // That gate is what keeps 150 of the 152 EditorApp::create call sites under tests/ from reading
    // or overwriting a developer's real preference file without one of them being edited. ANY test
    // that sets persistLayout TRUE must set this too, or it writes the developer's real
    // editor_prefs.json -- exactly the rule layoutIniPath above already carries, and 2.6.1's
    // BLOCKING-2 in a fourth costume.
    std::string editorPrefsPath;
    // task 3.1.4: the assets-tree watcher's tunables. `enabled` TRUE is the shipping behaviour and
    // therefore the default (the registerDefaultPanels/seedDefaultScene precedent). A test that does
    // not want background directory enumeration sets `.assetWatch = {.enabled = false}`; a test that
    // DOES drive the watcher shrinks cooldownMs/settleMs to 0 so a change settles in one or two
    // sweeps instead of two seconds -- the ONLY way an in-process test can exercise this without
    // sleeping.
    AssetWatchConfig assetWatch{};
    // task E.6.2 (D16, the recentProjectsPath / layoutIniPath / toolPrefsPath / editorPrefsPath shape, a FIFTH
    // instance): the user's home, which the status bar shows as "~". EMPTY => defaultHomeDirectory(), resolved
    // ONCE in create(). An owning string, like every sibling path field. Tests pass a scratch parent so the root
    // reads ~/<project> without depending on the machine.
    std::string homeDirectory;
    // task E.6.3 (the code-review round, round 4; the recentProjectsPath / layoutIniPath / toolPrefsPath /
    // editorPrefsPath / homeDirectory test-seam precedent, a SIXTH instance): the default layout's Bottom split,
    // resolved ONCE in create() through resolveBottomDockFraction -- a value it refuses builds the shipping layout.
    // The shipping editor never sets it. A test that needs an Assets pane of a known proportion of the window sets
    // it, because a runner's delivered window height is not the requested one, and a pane threshold over a fixed
    // quarter of it is a guess about the runner's display. View > Reset Layout rebuilds with the same value.
    float bottomDockFraction = DEFAULT_BOTTOM_DOCK_FRACTION;
    // task 4.3.1 (the toolPrefsPath / recentProjectsPath test-seam precedent): the esbuild binary. EMPTY => resolved
    // when the first script is due, from AERO_ESBUILD_PATH and then `esbuild` beside the executable. ANY test whose
    // project holds a .ts script under its assets root MUST set it, or it runs whatever the machine's environment
    // names. Appended last so every existing designated initializer stays in declaration order.
    std::string esbuildPath;
    // task F.2.1: the window this app manages, as main.cpp resolved it. Only main.cpp sets it. Absent, no minimum size
    // is set, View > Full Screen is disabled and no window key is written (C1, C2).
    std::optional<EditorWindowStart> managedWindow;
};

// Sleep applied when the window is not presentable (minimized) — inherited verbatim from 2.1.1.
inline constexpr std::uint32_t MINIMIZED_SLEEP_MS = 4;

// PURE pacing policy (D4), exposed for tier-0 testing. Order of precedence is load-bearing:
// minimized beats unfocused (E12).
//   !presented                         -> MINIMIZED_SLEEP_MS
//   focused, or capHz <= 0             -> 0        (vsync paces us)
//   otherwise                          -> max(0, round(1000 / capHz) - frameElapsedMs)
[[nodiscard]] std::uint32_t framePaceSleepMs(bool presented, bool focused, float unfocusedCapHz,
                                             float frameElapsedMs) noexcept;

// task E.6.3 (the code-review round, round 4): PURE and total, exposed for tier-0 testing (PC12).
//   `requested` finite and within [0.05, 0.95]  -> `requested`, bit for bit
//   anything else (NaN, an infinity, out of range) -> DEFAULT_BOTTOM_DOCK_FRACTION (panel.hpp, beside DockSlot)
// The finiteness test comes FIRST (a NaN fails both range comparisons, so the range test alone would pass it), and a
// refused value falls back to the shipping layout rather than clamping, so a typo can never build a degenerate dock.
[[nodiscard]] float resolveBottomDockFraction(float requested) noexcept;

// task 4.7.4: what the GPU tier reads of the play scripts; all zero before the first Play.
struct PlayScriptStats {
    bool live = false;               // a PlayScripts exists (playing or paused) and its system is bound
    std::size_t running = 0;         // instances Running after the last update
    std::uint64_t updates = 0;       // update calls this Play
    std::uint64_t reloads = 0;       // reload calls this Play (one per reported GUID)
    std::uint64_t reloadsOk = 0;     // of them, answered Ok
    std::size_t detachedAtStop = 0;  // the last Stop's report.detached (kept after Stop)
};

class EditorApp {
public:
    // nullopt (+ ERROR, already logged by ImGuiLayer) when the ImGui host cannot be created. The
    // device, window and ctx MUST outlive the app (the ImGuiLayer contract, D1).
    [[nodiscard]] static std::optional<EditorApp> create(rhi::Device& device, platform::Window& window,
                                                         platform::Context& ctx, const EditorAppConfig& config = {});

    // task 2.5.1: declared here, DEFINED (= default) in editor_app.cpp -- the standard pimpl-adjacent
    // fix (2.4.2 §A13's scene_snapshot.hpp precedent, applied one layer up). A destructor/move
    // defaulted IN THIS HEADER would need DialogChannel complete at every point it could be
    // instantiated (including this header's own inclusion sites), which would force
    // "file_dialog.hpp" -- an SDL-adjacent src-private header -- onto every consumer's compile line
    // (AC-32). Out-of-line, where DialogChannel is complete, is the only acceptable spelling.
    ~EditorApp();
    EditorApp(EditorApp&&) noexcept;
    EditorApp& operator=(EditorApp&&) noexcept;
    EditorApp(const EditorApp&) = delete;
    EditorApp& operator=(const EditorApp&) = delete;

    // One full editor frame: input newFrame -> event drain -> clock tick -> ImGui frame (menu bar,
    // dockspace, panels) -> present -> pace. Returns false once a quit has been requested, and is
    // idempotent after that (further calls return false without drawing — E10).
    bool tick();

    // tick() until it returns false. Returns the process exit code (0).
    int run();

    [[nodiscard]] PanelRegistry& panels() noexcept;
    [[nodiscard]] const PanelRegistry& panels() const noexcept;
    // The edited scene. EditorApp OWNS it (D6): a World is DOCUMENT state, unlike the
    // Context/Window/Device that main.cpp injects because they are process-global (2.1.3 D1).
    // While a game plays or is paused this is the copy the game runs; the World from before Play waits parked and
    // comes back, bit for bit, at Stop (task 4.7.2).
    [[nodiscard]] World& world() noexcept;
    [[nodiscard]] const World& world() const noexcept;
    // The shared entity selection: the hierarchy writes it, 2.2.2's inspector and 2.2.3's viewport
    // read it, 2.3.2's picking writes it. ONE object, never two.
    [[nodiscard]] Selection& selection() noexcept;
    [[nodiscard]] const Selection& selection() const noexcept;
    // The editor's undo/redo history (task 2.4.1). ONE object: the menu items, the two chords and
    // requestUndo()/requestRedo() all drive this same stack, and every panel reaches it through
    // PanelContext::commands. INV-6: it is only ever driven against the World this EditorApp owns --
    // 2.5.1's New/Open Scene must clear() it in the same operation that replaces that World.
    [[nodiscard]] CommandStack& commands() noexcept;
    [[nodiscard]] const CommandStack& commands() const noexcept;
    // The editor's ONE display order among root entities (task 2.4.2, D10). Moved off HierarchyPanel so
    // a structural command can restore a deleted root to the row it occupied: a command cannot reach a
    // panel's private member, and must not -- commands hold values and handles only. The Hierarchy
    // reconciles this same object every frame; with registerDefaultPanels == false nothing reconciles it
    // and it stays empty, which is a TESTED state (E5), not an assumption.
    [[nodiscard]] RootOrder& roots() noexcept;
    [[nodiscard]] const RootOrder& roots() const noexcept;
    [[nodiscard]] const FrameClock& clock() const noexcept;
    [[nodiscard]] bool focused() const noexcept;
    // True when the LAST tick() actually presented (false when the window was minimized). This is
    // what the GPU smoke test asserts — tick()'s own bool means "still running", not "presented".
    [[nodiscard]] bool presentedLastFrame() const noexcept;
    // How many log records the Console panel currently holds. 0 when no console panel is registered
    // (registerDefaultPanels == false, or registration was rejected). Exists for the same reason
    // presentedLastFrame() does (D16): without it, "records are captured while the panel is HIDDEN"
    // (AC-6) is mechanically unprovable and would fall entirely to the human pass.
    [[nodiscard]] std::size_t logRecordCount() const noexcept;
    // task E.6.1: ImGuiLayer::uiScale() -- the UI scale the live style was built at -- for I281/I288. The
    // layer is a private member, so this forwarder is the one public path to it.
    [[nodiscard]] float uiScale() const noexcept;
    // The Viewport's own camera (task 2.3.1, D6). NULL when no Viewport panel is registered
    // (registerDefaultPanels == false, or registration was rejected). Exists for the same reason
    // logRecordCount() does: without it, "the Viewport renders through the EDITOR camera and not
    // through the scene Camera" has no black-box signature at all and would fall entirely to the
    // human pass -- exactly the failure mode 2.2.3's S6 and S8 documented.
    [[nodiscard]] EditorCamera* viewportCamera() noexcept;
    [[nodiscard]] const EditorCamera* viewportCamera() const noexcept;
    // The current scene's path ("" == untitled, task 2.5.1). A VIEW into a member that lives as long
    // as the app -- a caller holding it ACROSS a scene swap would dangle; copy it first if that matters.
    [[nodiscard]] std::string_view scenePath() const noexcept;
    // == !commands().isClean() (D3): there is no second flag.
    [[nodiscard]] bool sceneDirty() const noexcept;

    // ---- task 2.6.1: the open project. The black-box signature the GPU cases need, exactly the
    // reason logRecordCount() (2.2.5 D16) and viewportCamera() (2.3.1 D6) exist. ----
    [[nodiscard]] bool projectIsOpen() const noexcept;
    [[nodiscard]] std::string_view projectRoot() const noexcept;  // "" when none
    [[nodiscard]] std::string_view projectName() const noexcept;  // "" when none
    // The Asset Browser panel's current root ("" when no Asset Browser panel is registered, i.e.
    // registerDefaultPanels == false or registration was rejected). A VIEW into a member that lives as
    // long as the app -- the scenePath() caveat applies. Exists for the same reason logRecordCount()
    // (2.2.5 D16) and viewportCamera() (2.3.1 D6) do: without it, D10's per-frame reconcile has no
    // black-box signature, AC-31 is unprovable and sabotage seed S14 would redden nothing at all.
    [[nodiscard]] std::string_view assetBrowserRoot() const noexcept;
    // task 4.4.4: the Asset Browser's selected entry, relative to its root ("" when nothing is selected or no Asset
    // Browser panel is registered) -- the GPU tier's one window onto the browser's selection. The same view caveat as
    // assetBrowserRoot().
    [[nodiscard]] std::string_view assetBrowserSelection() const noexcept;
    // How many entries the recents list currently holds. Exists for the same reason
    // assetBrowserRoot() (A9) does: without it, AC-34 ("restoreLastProject == false never reads the
    // recents file") is provable only as a downstream consequence (projectIsOpen()/projectRoot()
    // staying empty), never DIRECTLY -- and it is what makes BLOCKING-2's fix (every GPU case that can
    // dirty the recents list points recentProjectsPath at its own scratch file) testable at all: a
    // case that forgot the override would otherwise show no symptom in-process, only a polluted file
    // on disk after the run.
    [[nodiscard]] std::size_t recentProjectCount() const noexcept;

    // ---- task 3.1.1: the asset scan. The black-box signature the GPU cases need, exactly the reason
    // assetBrowserRoot() (2.6.1 A9) and recentProjectCount() (2.6.1 code review) exist. ----
    [[nodiscard]] std::size_t assetCount() const noexcept;
    [[nodiscard]] std::optional<Guid> assetGuidForPath(std::string_view relativePath) const noexcept;

    // ---- task 3.1.2: the import cache. Same black-box-signature reasoning as assetCount() /
    // assetGuidForPath() above (§D-12): without these, I31-I33 would have no way to observe the cache
    // from outside AssetDatabase. std::optional on the first two so "no record" is distinguishable from
    // "up to date" and from the empty file's legitimately all-zero hash (plan A4).
    [[nodiscard]] std::optional<ImportChange> assetImportChangeForPath(std::string_view relativePath) const noexcept;
    [[nodiscard]] std::optional<ContentHash> assetContentHashForPath(std::string_view relativePath) const noexcept;
    [[nodiscard]] std::size_t assetCacheEntryCount() const noexcept;
    [[nodiscard]] std::size_t assetImportJobCount() const noexcept;

    // ---- task 3.1.3: thumbnails. The assetCacheEntryCount() shape verbatim (A12) -- without these,
    // I36-I38 would have no way to observe the store/ledger from outside AssetBrowserPanel, which is
    // src-private. Each returns 0 when no Asset Browser panel is registered.
    // code-review finding 4: the search half's black-box observability. A GPU-tier case that drives
    // the search seams must be able to ASSERT it actually produced hits -- the List/Grid search
    // branches are entered only when there is at least one, so without this a case can drive every
    // seam, execute none of the code it names, and still pass.
    [[nodiscard]] std::size_t assetBrowserSearchHitCount() const noexcept;
    [[nodiscard]] bool assetBrowserListViewActive() const noexcept;
    // CAREFUL, AND THE NAMES ARE THE TRAP (task E.4.3's code-review round): THIS one reports the
    // ORPHAN-sidecar modal (task 3.1.3), while assetBrowserDeleteModalDrawnCount() below reports the
    // ASSET-delete modal (task E.4.3). Both are correct and I214 pins both, but a case written
    // against the pair is one word away from asserting the wrong modal. The E.4.3 pending flag is
    // assetBrowserAssetDeleteModalPending().
    [[nodiscard]] bool assetBrowserDeleteModalPending() const noexcept;
    // task E.4.4: the directory grid's observability -- the assetBrowserSearchHitCount() shape (0 / false
    // when no Asset Browser panel is registered). Both read the panel's CACHED listing for its current
    // directory and perform no I/O. Assert the count FIRST: a panel that cached nothing satisfies every
    // "does not contain".
    [[nodiscard]] std::size_t assetBrowserVisibleEntryCount() const noexcept;
    [[nodiscard]] bool assetBrowserListingContains(std::string_view leafName) const noexcept;
    // task 4.6.1: the entries the list or the grid kept after the kind filter on the last frame, classified in the
    // open project's language (0 when no Asset Browser panel is registered, and on a frame that listed none). The
    // whole-project search is counted by assetBrowserSearchHitCount() instead.
    [[nodiscard]] std::size_t assetBrowserKindFilteredCount() const noexcept;
    // task E.4.4 (validation finding 2): the panel's vertical fit, read-only (0 / default-constructed when no
    // Asset Browser panel is registered). The first counts orphan rows the Issues body really submitted on
    // its last frame -- the proof the section was open and drawing; the second is the height that body child
    // was given; the third is EXACTLY the metrics the panel fed assetBrowserLayout on that frame (the
    // recorded available height, the row height and the measured content height), so a caller can check the
    // body against the layout's answer for the geometry the panel really had, at any window size or DPI;
    // the fourth is the panel window's GetScrollMaxY() as recorded at the end of its last onDraw, so 0 means
    // the panes, Issues and footer all fit.
    [[nodiscard]] std::size_t assetBrowserIssueRowsDrawn() const noexcept;
    [[nodiscard]] float assetBrowserIssuesBodyHeight() const noexcept;
    [[nodiscard]] AssetBrowserLayoutMetrics assetBrowserLayoutMetrics() const noexcept;
    [[nodiscard]] float assetBrowserScrollMaxY() const noexcept;

    [[nodiscard]] std::size_t thumbnailReadyCount() const noexcept;
    [[nodiscard]] std::size_t thumbnailUnavailableCount() const noexcept;
    // task E.4.5's code-review round: the ledger's keys still waiting for a producer -- both producers'. Null-
    // guarded like the two above.
    [[nodiscard]] std::size_t thumbnailAbsentCount() const noexcept;
    [[nodiscard]] std::size_t thumbnailResidentCount() const noexcept;
    [[nodiscard]] std::size_t thumbnailLoadAttempts() const noexcept;
    // task E.4.5: the RENDER store, beside the four above -- which keep their meanings: resident and load
    // attempts are the DECODE store's, ready and unavailable are the ledger's (both producers). A moved-from
    // app holds a null service, so every one is null-guarded exactly like those.
    [[nodiscard]] std::size_t materialThumbnailRenderCount() const noexcept;    // produce() calls, monotonic
    [[nodiscard]] std::size_t materialThumbnailResidentCount() const noexcept;  // rendered targets alive
    [[nodiscard]] bool materialThumbnailsAvailable() const noexcept;            // device + cooked shaders + no failure
    // READ-ONLY, for the GPU tier's pixel read (the MaterialPreview::outputTarget() posture): the rendered
    // target for the record `guid` names, through its CURRENT ThumbnailKey. nullptr when there is no service,
    // no record, no key or no target yet.
    [[nodiscard]] const render::RenderTarget* materialThumbnailTargetFor(Guid guid) const noexcept;
    // The code-review round: whether a tile would BIND a thumbnail for the record `guid` names -- the service's
    // own nativeTextureFor, the one call every tile host makes, through the CURRENT key. The target accessor
    // above reads the render store directly, so it cannot see the service's routing; this can. False when there
    // is no service, no record, no key or no texture yet.
    [[nodiscard]] bool materialThumbnailBound(Guid guid) const noexcept;
    // task E.4.5: the card cache's two counters, and the ONE name observable: exactly what the Asset Browser's
    // tile shows under a material's file name for the record `guid` names -- rule 4 applied against the
    // record's CURRENT leaf, as every host applies it. "" when there is no service, no record, no key, no card
    // yet, or when the name is suppressed. A read, never a request: it queues nothing.
    [[nodiscard]] std::size_t materialCardCount() const noexcept;
    [[nodiscard]] std::size_t materialCardReadCount() const noexcept;
    [[nodiscard]] std::string materialSubtitleFor(Guid guid) const;

    // task 3.1.3, Step 12: the A12 precedent, applied to the retained scan report -- I41 needs to
    // observe the orphan-delete round trip's effect on the Issues list from outside, and there is no
    // other black-box signature for it.
    [[nodiscard]] std::size_t assetOrphanCount() const noexcept;
    // code-review SHOULD-FIX 10 (task 3.2.1): the assetOrphanCount() shape verbatim, applied to phase
    // 7.5's own capped category (report.importFailures/importFailureTotal).
    [[nodiscard]] std::size_t assetImportFailureCount() const noexcept;

    // ---- task 3.1.4 (AC-38): the watcher. The assetCount()/thumbnailReadyCount() shape verbatim --
    // AssetWatcher is a PRIVATE member and is reachable from no test target otherwise, so without
    // these the whole detect -> rescan -> refresh loop has no black-box signature at all and every
    // GPU-tier case would be unwritable. ----
    [[nodiscard]] bool assetWatchEnabled() const noexcept;
    [[nodiscard]] std::uint64_t assetWatchSweepCount() const noexcept;    // monotonic; the tick-until signal
    [[nodiscard]] std::uint64_t assetWatchTriggerCount() const noexcept;  // rescans the watcher caused
    [[nodiscard]] std::size_t assetWatchEntryCount() const noexcept;      // last completed sweep's count

    // ---- task 4.3.1: the script transpiler. The assetWatchTriggerCount() shape -- the transpiler is a PRIVATE
    // member, so without these the scan -> esbuild -> Library/Scripts loop has no black-box signature for the GPU
    // tier. ----
    [[nodiscard]] bool scriptTranspilerIdle() const noexcept;  // no queue, no child, no open pass; true if moved-from
    [[nodiscard]] std::size_t scriptTranspileRunCount() const noexcept;  // esbuild starts attempted; 0 if moved-from

    void requestQuit() noexcept;
    void requestLayoutReset() noexcept;  // same effect as View > Reset Layout, applied next frame
    // Same effect as Edit > Undo / Ctrl+Z (Cmd+Z on macOS), applied on the NEXT tick -- the
    // requestLayoutReset() shape, NOT requestQuit()'s (which takes effect immediately). This is the
    // only mechanically drivable entry point: aero_editor_imgui_test is ImGui-free at source and
    // cannot press a key (task 2.4.1 D11/F6), the same reason logRecordCount() (2.2.5 D16) and
    // viewportCamera() (2.3.1 D6) exist.
    void requestUndo() noexcept;
    void requestRedo() noexcept;

    // ---- task 2.5.1: the File menu's request hooks. Each is `fileFlow.requested = FileAction::X;`
    // (plus `.requestedPath` for the two path-taking ones), applied on the NEXT tick -- the
    // requestLayoutReset()/requestUndo() shape, not requestQuit()'s. The two path-taking hooks are
    // D15's test seam: aero_editor_imgui_test is ImGui-free at source and cannot click a native
    // dialog, so nothing about Open/Save As would be drivable through a real frame without them. ----
    void requestNewScene() noexcept;                 // guarded
    void requestOpenSceneDialog() noexcept;          // guarded, then launches the native dialog
    void requestOpenScene(std::string_view path);    // guarded, NO dialog (D15)
    void requestSaveScene() noexcept;                // Save, or Save As when untitled
    void requestSaveSceneAs(std::string_view path);  // NO dialog (D15)
    // D14: what the UI's quit paths (File > Exit, Ctrl+Q, the window [X]) call. requestQuit() below
    // stays UNCHANGED and unguarded -- 35 existing GPU-gated cases end
    // `app->requestQuit(); CHECK(app->tick() == false);` and this must not become a second thing.
    void requestGuardedQuit() noexcept;

    // ---- task 2.6.1: the project flow's request hooks. All `projectFlow`/`fileFlow` writes, applied
    // on the NEXT tick -- the requestUndo() shape, never requestQuit()'s. ----
    void requestNewProject() noexcept;               // guarded; opens the modal
    void requestOpenProjectDialog() noexcept;        // guarded; launches the folder dialog
    void requestOpenProject(std::string_view path);  // guarded, NO dialog -- the D15 test seam
    void requestClearRecentProjects() noexcept;

    // ---- task E.4.2: the containment offer's two answers, reachable without a click. The
    // requestAssetBrowserViewMode shape (3.1.3's code-review finding 4), an EIGHTH application: each
    // records the one-shot the modal's own button records, applied on the NEXT tick's step-0 drain.
    // aero_editor_imgui_test is ImGui-FREE AT SOURCE and can press no button at all.
    //
    // NOT identical to pressing the button: the buttons ALSO call ImGui::CloseCurrentPopup, which
    // these cannot reach from outside the draw walk. drawSceneContainmentModal closes the popup for
    // them -- it enters a still-open popup whose offer has been drained and closes it there. Without
    // that arm these two hooks would leave an entry in g.OpenPopupStack for ever (the code-review
    // round; shell_ui.cpp's own comment, and project_ui.cpp's drawNewProjectBody for the precedent). ----
    void requestSceneContainmentAccept() noexcept;   // "Open '<name>'"
    void requestSceneContainmentDismiss() noexcept;  // Cancel / OK / Esc

    // task 3.1.1 (AC-38): the requestUndo()/requestLayoutReset() shape -- applied on the NEXT tick,
    // drained in the SAME reconcile expression as AssetBrowserPanel::takeRescanRequest(). This is what
    // makes the request channel drivable through real frames from the ImGui-free
    // aero_editor_imgui_test, which cannot click the panel's own Refresh button (it is ImGui-free at
    // source).
    void requestAssetRescan() noexcept;

    // task 3.1.2 (AC-39): the requestAssetRescan() shape verbatim -- applied on the NEXT tick, drained
    // in the SAME reconcile expression as AssetBrowserPanel::takeReimportRequest() (F9). The only way
    // the ImGui-free GPU tier can drive Reimport All (I33) without clicking the panel's own button.
    void requestAssetReimport() noexcept;

    // task 3.1.3 (§Q Q1): the requestAssetRescan()/requestAssetReimport() shape, a THIRD instance --
    // folds into `orphanToDelete` in tick()'s reconcile block BEFORE the panel's own drain, as its own
    // statement (the identical F9 rule). The GPU tier is ImGui-free at source and cannot click the
    // modal's Delete button, so this is the only way I41 can drive the delete round trip at all.
    void requestOrphanDelete(std::string_view relativeMetaPath);

    // code-review BLOCKING-1 (task 3.1.3): drives the Asset Browser panel's OWN ActionKind::ReimportAll
    // arm -- the SAME effect a real click on the panel's Reimport All button has -- rather than
    // requestAssetReimport()'s deep-rescan path above, which never touches the panel's `pending` at
    // all and therefore cannot reproduce the same-tick draw-then-clear race that fix closed. Applied
    // IMMEDIATELY (there is no one-shot flag to drain): a no-op when no Asset Browser panel is
    // registered. No-op when called before create() returns a live app.
    void requestAssetBrowserReimportAll() noexcept;

    // code-review BLOCKING-1 test seam (task 3.1.3): the "Edit > Project Settings..." menu item's own
    // two calls (show + ImGui::SetWindowFocus), generalised to any panel id and reachable without a
    // click. Applied on the NEXT tick, BEFORE the dockspace processes tab selection that same frame
    // (ShellUiState::focusPanelId's own comment has the full ImGui-internals citation) -- the
    // requestLayoutReset()/requestUndo() shape. Exists because a panel sharing a dock slot keeps
    // whichever tab won the FIRST frame active forever afterward with no further signal (Console/Assets,
    // D3), and the ImGui-free-at-source GPU tier has no other way to make a LATER tick draw a
    // specific tabbed-behind panel again. An unknown id is a silent no-op.
    void requestPanelFocus(std::string_view panelId);

    // code-review finding 4 (task 3.1.3): the remaining Asset Browser controls the ImGui-free-at-source
    // GPU tier cannot operate -- the Grid/List radio, the search box, the kind combo, and an orphan
    // row's Delete button. Without these, drawContentsList()'s search branch (an asymmetric
    // BeginTable/EndTable pair plus a clipper), drawContentsGrid()'s search branch, and the delete
    // confirmation modal were executed by NO test at all, and defaulting the view to Grid had silently
    // removed the table-path coverage every GPU case used to give the List view for free.
    // Each queues the SAME action its widget queues, drained by the next onDraw()'s applyPending();
    // each is a no-op when no Asset Browser panel is registered. `pending` holds ONE action, so a
    // caller ticks between calls. `kind` is "all" or a single digit -- static_cast<int>(AssetKind).
    void requestAssetBrowserViewMode(AssetViewMode mode) noexcept;
    // task E.4.5 (CI run 36238862338): the Grid view's tile-size combo -- the same shape, the same one-action
    // slot. TileSize is asset_view.hpp's, included above for AssetViewMode.
    void requestAssetBrowserTileSize(TileSize size) noexcept;
    void requestAssetBrowserSearch(std::string_view query);  // "" clears, exactly as the Clear button
    void requestAssetBrowserKindFilter(std::string_view kind);
    void requestAssetBrowserDeleteOrphanClick(std::string_view relativeMetaPath);

    // task 3.1.4 (D10): the checkbox seam. The GPU tier is ImGui-free at source and cannot click a
    // widget (the requestAssetBrowserViewMode() precedent, 3.1.3's code-review finding 4). Applied
    // IMMEDIATELY -- there is no one-shot to drain, because this writes the watcher EditorApp itself
    // owns, unlike the panel-facing hooks above which must queue a `pending` action for the next
    // onDraw().
    void requestAssetWatchToggle(bool on) noexcept;

    // DEVIATION from the plan's own literal §D-9 diff, logged for the final report: without a way to
    // drive AssetBrowserPanel's real selection from THIS ImGui-free-at-source target, AC-45/AC-46/
    // AC-47/AC-50's GPU-tier proof (I53-I59 below) would be either unwritable or vacuous -- no existing
    // seam reaches `selectedEntry`, and EditorApp::tick()'s reconcile reads ONLY
    // AssetBrowserPanel::selection() (§D-9, literal, typed as given). The code-review-finding-4 shape
    // (requestAssetBrowserViewMode/-Search/-KindFilter/-DeleteOrphanClick), a FIFTH application: records
    // EXACTLY what a real single click on an Assets row/tile records (ActionKind::SelectEntry) -- ""
    // selects nothing, exactly like Navigate clearing it.
    void requestAssetBrowserSelectEntry(std::string_view relativePath);
    // task E.6.3 (D8): the crumb / tree-row seam, the requestAssetBrowserSelectEntry shape -- it queues EXACTLY the
    // ActionKind::Navigate a crumb or a tree row records, drained by the panel's onDraw in the next tick under the
    // click's own gate, and dropped when that gate refuses it or the panel does not draw (one tick, I338). A no-op
    // when no Asset Browser panel is registered.
    void requestAssetBrowserNavigate(std::string_view relativeDir);

    // task E.4.4: the `Show hidden` checkbox's seam -- the requestAssetBrowserCreateMaterial() forward
    // verbatim. It queues the SAME ActionKind::ToggleHidden the checkbox queues, drained by the next
    // onDraw()'s applyPending(); a no-op when no Asset Browser panel is registered. A TOGGLE with no
    // getter, so a caller asserts the listing it produces, never the flag.
    void requestAssetBrowserToggleHidden() noexcept;
    // task E.4.4 (validation finding 2): opens or closes the Issues section as a click on its header does,
    // landing where a click lands -- in the next frame's header, after the panes were sized -- so that frame
    // draws no body. A no-op when no Asset Browser panel is registered. Assert assetBrowserIssueRowsDrawn(),
    // never the flag.
    void requestAssetBrowserIssuesOpen(bool open) noexcept;

    // ---- task 3.2.1 black-box accessors: the ImGui-free GPU tier's only window into the session ----
    [[nodiscard]] std::size_t modelImportCount() const noexcept;
    [[nodiscard]] int modelImportState() const noexcept;  // static_cast<int>(SessionState) -- the enum
                                                          // itself stays out of this header's surface
    [[nodiscard]] std::string_view modelImportTarget() const noexcept;
    // task F.2.3: the sentence Import Details drew for a NotImportable target on its last draw ("" if it drew none).
    // A view into the panel's member: compare it, never store it.
    [[nodiscard]] std::string_view importDetailsStatusText() const noexcept;
    // ---- task 3.2.1 request hooks: drive the form and Apply without a widget ----------------------
    void requestModelImportSettings(ImportSettings s) noexcept;
    void requestModelImportApply() noexcept;

    // ---- task 3.2.4 request hooks: drive the Blender flow without a widget (the
    // requestAssetBrowserSelectEntry shape, a SIXTH application). Each records EXACTLY what the
    // corresponding panel button records, and each is applied on the NEXT tick's reconcile.
    void requestBlenderConvert() noexcept;
    void requestBlenderCancel() noexcept;
    void requestBlenderRedetect() noexcept;
    // Takes the path DIRECTLY, bypassing the native dialog -- the requestOpenProject(path) test-seam
    // shape. This is how a GPU-tier case proves setOverridePath without synthesizing a dialog, which no
    // tier in this tree can do.
    void requestBlenderLocate(std::string_view absolutePathUtf8);
    // ---- task 3.2.4 black-box accessors: the ImGui-free GPU tier's window into the Blender flow ----
    [[nodiscard]] int blenderState() const noexcept;  // static_cast<int>(BlenderState) -- the enum stays
                                                      // out of this header's surface, exactly as
                                                      // modelImportState() keeps SessionState out
    [[nodiscard]] std::size_t blenderExportRunCount() const noexcept;
    [[nodiscard]] std::size_t blenderProbeRunCount() const noexcept;
    [[nodiscard]] std::string_view blenderBinaryPath() const noexcept;
    // code-review NOTE 11: the ONE observable that makes a case driving the panel's refused-by-cap log
    // branch non-vacuous -- without it, "a frame drew" proves nothing about WHICH branch drew.
    [[nodiscard]] bool blenderLogRefusedByCap() const noexcept;

    // ---- task 3.4.2 request hooks: drive the Material panel without a widget (the
    // requestAssetBrowserSelectEntry shape, a SEVENTH application). Each records EXACTLY what the
    // panel's own control records, and each is drained by the next tick()'s reconcile block.
    // requestMaterialDocument takes the WHOLE document, which is precisely what a widget records: the
    // pending edit is one last-writer-wins slot, the house's pending-action shape.
    void requestMaterialDocument(MaterialDocument document);
    void requestMaterialApply() noexcept;
    void requestMaterialRevert() noexcept;
    // task 3.4.2 (D9/AC-5): what the Asset Browser's New Material button records, reachable without a
    // click -- the requestAssetBrowserReimportAll() forward verbatim, queueing the SAME ActionKind the
    // widget queues so the drain sees no difference between the two. A no-op when no Asset Browser
    // panel is registered.
    void requestAssetBrowserCreateMaterial() noexcept;

    // ---- task E.4.3: the seven gesture seams, plus the drop-peek one ------------------------------
    // Each is requestAssetBrowserCreateMaterial's shape verbatim: null-check the panel, forward,
    // return void. Rename and Delete each need TWO -- one that OPENS the modal and one that COMMITS
    // it -- because a single commit-seam would set the one-shot and prove nothing about whether the
    // modal ever drew, and a commit-only seam would make the modal unobservable.
    void requestAssetBrowserContextMenu(std::string path);
    void requestAssetBrowserNewFolder() noexcept;
    void requestAssetBrowserRename(std::string path);
    void requestAssetBrowserRenameCommit(std::string newLeaf);
    void requestAssetBrowserDelete(std::string path);
    void requestAssetBrowserDeleteConfirm() noexcept;
    void requestAssetBrowserMove(std::string path, std::string destinationDir);
    // The EIGHTH seam, deliberately NOT counted among the seven: it models a PAYLOAD STATE rather
    // than a user gesture, and has no applyPending arm. Nothing in tests/ can perform a real drag.
    void requestAssetBrowserDropPeek(std::string sourcePath, std::string destinationDir, bool asMovePayload);

    // ---- task E.4.3 black-box accessors -----------------------------------------------------------
    // The first two report what was REQUESTED; the counters report what ImGui DID, incremented inside
    // the body that actually ran. AssetOpRefusal stays off this surface as an int, exactly as
    // modelImportState() keeps SessionState off it.
    [[nodiscard]] bool assetBrowserRenameModalPending() const noexcept;
    // A DISTINCT NAME from the pre-existing assetBrowserDeleteModalPending() above, which forwards the
    // ORPHAN modal -- so no existing case silently changes meaning.
    [[nodiscard]] bool assetBrowserAssetDeleteModalPending() const noexcept;
    [[nodiscard]] std::size_t assetBrowserContextMenuItemsDrawn() const noexcept;
    [[nodiscard]] std::size_t assetBrowserRenameModalDrawnCount() const noexcept;
    [[nodiscard]] std::size_t assetBrowserDeleteModalDrawnCount() const noexcept;
    [[nodiscard]] std::size_t assetBrowserDropTargetsAccepted() const noexcept;
    [[nodiscard]] int assetBrowserLastDropPeekRefusal() const noexcept;
    [[nodiscard]] std::string_view assetBrowserContextMenuTarget() const noexcept;
    // ---- task 3.4.2 black-box accessors: the ImGui-free GPU tier's only window into the session.
    // MaterialSessionState itself stays out of this surface, exactly as modelImportState() keeps
    // SessionState out -- the two booleans below are what a case actually asserts.
    [[nodiscard]] std::string_view materialTargetPath() const noexcept;  // "" when untargeted
    [[nodiscard]] bool materialParseOk() const noexcept;                 // the session holds a document
    [[nodiscard]] bool materialDirty() const noexcept;
    // The SESSION copy, const. Null when untargeted or in the error state -- a caller holding it
    // ACROSS a tick would dangle after a retarget; copy what it needs.
    [[nodiscard]] const MaterialDocument* materialDocument() const noexcept;
    // ---- task 3.4.2: the live preview, as three numbers -------------------------------------------
    // materialPreviewFrameCount() is P7's NON-VACUITY WITNESS and the reason it exists: without it a
    // green tick proves the editor did not crash and says nothing at all about whether a second render
    // pass ran beside the viewport's in the same frame. It counts COMPLETED endFrame submissions on
    // the preview's own target, so it is also S25's runtime half -- a tabbed-away panel must not move
    // it. materialPreviewBlendDrawnOpaque() surfaces the renderer's own latched WARN, which is AC-30's
    // only mechanical half (a picture is the rest).
    // ---- task 3.1.5 request hooks (the EIGHTH application of the requestAssetBrowserSelectEntry
    // shape). Each records EXACTLY what the corresponding panel's drop records, and each is drained by
    // the next tick()'s reconcile block. `kind` is static_cast<std::uint8_t>(AssetKind) so AssetKind
    // stays out of this header's surface, exactly as modelImportState() keeps SessionState out.
    void requestHierarchyAssetDrop(Guid guid, std::uint8_t kind, Entity targetRow);  // Entity{} == the void
    // task 4.4.4: the Hierarchy's "Save as Prefab" item, as a seam. It writes the SAME member the menu item writes
    // (HierarchyPanel::requestSavePrefab), drained by the next tick's reconcile block. A no-op when no Hierarchy panel
    // is registered.
    void requestHierarchySavePrefab(Entity row);
    // task E.5.2: the Create pipeline's seam. Writes the SAME member the menu bar's click is copied into
    // after drawShellUi, so a seam and a click are indistinguishable downstream; the next tick's reconcile
    // block applies it (applyCreate).
    void requestCreateEntity(CreateKind kind) noexcept { pendingMenuCreate = kind; }
    // Creates refused because a modal owned the input (applyCreate's defence in depth) -- so a test can tell
    // "refused" from "never arrived".
    [[nodiscard]] std::size_t createRefusedCount() const noexcept { return createRefusals; }
    void requestViewportAssetDrop(Guid guid, std::uint8_t kind, Vec2 ndc);
    void requestMaterialSlotTextureDrop(std::size_t slot, Guid textureGuid);

    // ---- task E.3.3: the picker, driven without a mouse or a keyboard ------------------------------
    // The requestAssetBrowserSelectEntry shape, a NINTH application. Each one-shot is consumed by the
    // FIELD IT NAMES on that field's next draw; the four LIVE ones are DROPPED when no popup is open,
    // so a stale request can never commit something the user did not choose. All six are no-ops -- and
    // all three observables zero -- when `assetPicker` is null, exactly as the drains are null-guarded.
    void requestInspectorAssetPicker(std::string_view componentName, std::string_view fieldName);
    // task E.5.2: the named selector's seam and observable. `component` is the FULL registration name
    // ("engine::MeshRenderer"). Forwarded to the Inspector when one is registered, a no-op otherwise; the
    // request lives ONE tick (see InspectorPanel::requestNamedSelection).
    void requestInspectorNamedSelection(std::string_view component, std::string_view field, std::size_t index);
    // Cumulative named-selector rows the Inspector SUBMITTED; 0 without an Inspector.
    [[nodiscard]] std::size_t inspectorNamedSelectorsDrawn() const noexcept;
    void requestMaterialSlotPicker(std::size_t slot);
    // task E.3.4: the per-slot sampler disclosure. STATE, not an event, so it is a SETTER rather than
    // a one-shot: a case drives it once and reads it back on any later tick. Out-of-range is a no-op
    // and a null panel is a no-op -- the preview accessors' exact posture. This is what keeps six
    // BeginCombo calls and a DragInt executing in CI once the disclosure closes by default.
    void requestMaterialSlotDetails(std::size_t slot, bool open) noexcept;
    [[nodiscard]] bool materialSlotDetailsOpen(std::size_t slot) const noexcept;
    // Cumulative count of sampler disclosures that actually SUBMITTED their rows. materialSlotDetailsOpen
    // reads back what the seam wrote and therefore cannot see whether ImGui obeyed; this can. Seed S26
    // (ImGuiCond_Once instead of ImGuiCond_Always) is invisible to every other observable in the tree.
    [[nodiscard]] std::size_t materialSamplerRowsDrawn() const noexcept;
    // task E.3.4, the code-review round: the eight sections' collapse state. A SEAM rather than a
    // source-text pin because the regression it guards -- ImGui's per-window StateStorage re-opening
    // every collapsed section when the body's mode flips -- is only observable by CLOSING a section and
    // then crossing the boundary, and no tier in this tree can click a header. Out of range is a no-op
    // and a null panel is a no-op.
    void requestMaterialSectionOpen(std::size_t section, bool open) noexcept;
    [[nodiscard]] bool materialSectionOpen(std::size_t section) const noexcept;
    void requestAssetPickerSearch(std::string_view query);  // applied to the OPEN popup on its next draw
    // STEPS, not a single direction: a case moving to the third candidate writes ONE call rather than
    // three ticks. |delta| reductions of movePickerCursor are applied in one frame, which is exactly
    // what holding an arrow key does.
    void requestAssetPickerMove(int delta);
    void requestAssetPickerCommit() noexcept;
    void requestAssetPickerClose() noexcept;
    [[nodiscard]] bool assetPickerOpen() const noexcept;  // the LAST DRAWN frame's answer, never a live read
    [[nodiscard]] std::size_t assetPickerCandidateCount() const noexcept;
    [[nodiscard]] std::size_t assetPickerCursor() const noexcept;  // 0 == None

    // ---- task 3.1.5 black-box accessors: the scene-asset ledger, as numbers ------------------------
    [[nodiscard]] std::size_t sceneAssetEntryCount() const noexcept;   // ledger entries, any state
    [[nodiscard]] std::size_t sceneAssetReadyCount() const noexcept;   // state == Ready
    [[nodiscard]] std::size_t sceneAssetFailedCount() const noexcept;  // state == Failed (STICKY)
    // The 3.1.3 loadAttempts shape: a count climbing while Ready stays 0 is the retry loop stickiness
    // forbids, and without it "sticky" is asserted rather than assertable.
    [[nodiscard]] std::size_t sceneAssetLoadAttempts() const noexcept;
    [[nodiscard]] std::size_t sceneAssetDirectiveCount() const noexcept;  // directives EXECUTED, lifetime
    // The ONLY observable that makes the deferred-destroy ordering visible at the GPU tier at all.
    [[nodiscard]] std::size_t sceneAssetDestroyCount() const noexcept;  // GPU handles released, lifetime
    [[nodiscard]] std::size_t sceneAssetMeshBindingCount() const noexcept;
    // task F.1.1: the triangles the pick keeps, in bytes (PickGeometryLookup::retainedBytes).
    [[nodiscard]] std::size_t sceneAssetPickGeometryBytes() const noexcept;
    [[nodiscard]] std::size_t sceneAssetMaterialBindingCount() const noexcept;
    [[nodiscard]] std::string_view sceneAssetMessage(Guid guid) const noexcept;  // "" unless Failed
    // The bridge's two counts, from the LAST buildRenderView the viewport ran. Zero when no scene pass
    // has run this session. These are what make "the drop is resolved" assertable without a pixel --
    // LATCHED, not live, because buildRenderView runs inside SceneRenderer::render and its RenderView
    // does not outlive that call.
    [[nodiscard]] std::uint32_t viewportUnresolvedMeshes() const noexcept;
    [[nodiscard]] std::uint32_t viewportUnresolvedMaterials() const noexcept;

    [[nodiscard]] bool materialPreviewAvailable() const noexcept;
    [[nodiscard]] std::size_t materialPreviewFrameCount() const noexcept;
    [[nodiscard]] bool materialPreviewBlendDrawnOpaque() const noexcept;
    // The preview's texture cache: how many slot uploads are live, and how many loads have ever been
    // ATTEMPTED. The second number is what makes STICKY FAILURE observable -- a count that stays 0
    // while attempts stay 1 is a broken image refused once, and a count that stays 0 while attempts
    // climb every tick is the retry loop this cache exists to prevent (3.1.3's loadAttempts, again).
    [[nodiscard]] std::size_t materialPreviewTextureCount() const noexcept;
    [[nodiscard]] std::size_t materialPreviewTextureLoadAttempts() const noexcept;
    // ---- the code-review round's four preview observables -----------------------------------------
    // materialPreviewStaleImageCount() MUST BE ZERO on every tick of every case. It counts frames whose
    // colour texture ImGui was handed did not survive to the end of that frame -- the use-after-free
    // that the resize ordering exists to make impossible, and which is invisible to every sanitizer on
    // Metal because SDL queues the container free there and releases it immediately on Vulkan and
    // D3D12. materialPreviewImageCount() is its companion: without it, "no image was bound" and "the
    // right image was bound" look identical, and it is also what makes the error state's refusal to
    // blit the previous material's last frame observable at all. The extent pair is the NON-VACUITY
    // witness for a resize case -- textureExtent IS the allocation, so a changed value is a
    // reallocation having actually happened rather than a case that resized nothing.
    [[nodiscard]] std::size_t materialPreviewImageCount() const noexcept;
    [[nodiscard]] std::size_t materialPreviewStaleImageCount() const noexcept;
    [[nodiscard]] std::uint32_t materialPreviewTextureWidth() const noexcept;
    [[nodiscard]] std::uint32_t materialPreviewTextureHeight() const noexcept;
    // AC-22's latched WARN, as a count so "latched" is assertable rather than asserted.
    [[nodiscard]] std::size_t materialPreviewUvSetWarnCount() const noexcept;
    // ---- task E.2.4 -------------------------------------------------------------------------------
    // The preview's sky-pass draw count and the notice's latched flag. The first is what makes "the
    // preview draws the scene's sky" a runtime fact (I135); the second is the only observable for a
    // notice no tier can read off the screen (I137). Spelled "sky-pass" rather than with the type's
    // own name on purpose: INV-5's gate grep counts the FILES naming that type, and exactly two may.
    [[nodiscard]] std::size_t materialPreviewSkyDrawCount() const noexcept;
    [[nodiscard]] bool materialPreviewHasSun() const noexcept;

    // ---- task E.3.2: context routing, as booleans, an int and three counters ----------------------
    // The ImGui-free GPU tier's only window into the router. RouteSource itself stays out of this
    // surface, exactly as modelImportState() keeps SessionState out (a FOURTH application): a case
    // spells static_cast<int>(RouteSource::MaterialAsset) itself, which is what keeps the comparison
    // readable and RT27's value pin the thing that guarantees it.
    void setFocusRoutingEnabled(bool on) noexcept;  // also marks the preference file dirty
    [[nodiscard]] bool focusRoutingEnabled() const noexcept;
    [[nodiscard]] int pendingFocusRoute() const noexcept;  // static_cast<int>(RouteSource)
    // task F.2.3: the Assets panel's SelectEntry count, the router's asset-act counter. 0 with no panel.
    [[nodiscard]] std::uint64_t assetSelectActCount() const noexcept;
    // "" until the first Apply. The id of the panel the LAST applied route raised -- a string_view
    // into a member, so a caller holding it across a tick is holding a live reference to a value that
    // can be reassigned; compare it, do not store it.
    [[nodiscard]] std::string_view lastRoutedPanelId() const noexcept;
    // LIFETIME counters, never reset. A Drop of RouteSource::None -- the common case, every frame --
    // counts NOTHING, so focusRouteDropCount() is "how many real routes were refused" rather than
    // "how many frames ran".
    [[nodiscard]] std::size_t focusRouteApplyCount() const noexcept;
    [[nodiscard]] std::size_t focusRouteHoldCount() const noexcept;
    [[nodiscard]] std::size_t focusRouteDropCount() const noexcept;
    // Forwards to PanelRegistry::drawnCount -- how many frames this panel's onDraw() has run, i.e.
    // how many frames ImGui::Begin returned true for it. 0 for an unknown id AND for a registered
    // panel that has never drawn; ask panels().find(id) first if the difference matters. EVERY
    // routing assertion in this tree reads it as a DELTA across ticks, never as an absolute.
    [[nodiscard]] std::uint64_t panelDrawnCount(const char* id) const noexcept;
    // The name of the window holding ImGui's keyboard focus after the last tick's draw walk -- NavWindow's
    // ROOT, so a panel's id for a docked panel, ImGui's internal window name for a popup or a menu -- or ""
    // when nothing does. A string_view into a member, so compare it, never store it (lastRoutedPanelId's
    // contract). Exists because "the route raised the Inspector" and "the route took the keyboard" were
    // indistinguishable at every automated tier.
    [[nodiscard]] std::string_view keyboardFocusPanelId() const noexcept;
    // task F.2.3: measure this panel's dock tab after every draw ("" stops, and it persists until changed), and read
    // the last measurement as static_cast<int>(DockTabView) -- the pendingFocusRoute() posture. Exists because "the
    // raised tab is in the bar" and "the raised tab is clipped out of it" read the same at every other seam.
    void probeDockTab(std::string_view panelId);
    [[nodiscard]] int dockTabProbeView() const noexcept;
    // task F.3.1: the folder the last tick's live file drag was over (the Assets panel's drawn target), or nullopt; and
    // the drop session's phase as static_cast<int>(FileDropPhase) -- the pendingFocusRoute() posture.
    [[nodiscard]] const std::optional<std::string>& fileDropTarget() const noexcept { return lastFileDropTarget; }
    [[nodiscard]] int fileDropPhase() const noexcept { return static_cast<int>(fileDropSession.phase()); }
    // task F.3.1: a drop's copy is running or awaits its commit. Distinct names from the members behind them.
    [[nodiscard]] bool fileDropBusy() const noexcept;
    // The asset database's scan generation: one step per completed rescan, so "exactly one rescan ran" is a delta.
    [[nodiscard]] std::uint64_t assetScanGeneration() const noexcept;
    // Test seams for the copy: while held, a copy that starts waits to begin; releasing lets the running one begin.
    void setFileDropHeldForTest(bool held) noexcept { fileDropHeldForTest = held; }
    void releaseFileDropForTest() noexcept;
    // Test seam: a value replaces the platform's answer to systemMouseButtonHeld() for the drop session; nullopt (the
    // default) asks the platform.
    void setSystemMouseButtonForTest(std::optional<bool> held) noexcept { systemMouseButtonForTest = held; }

    // ---- task E.4.1: the per-project editor state's ONE observable ---------------------------------
    // SUCCESSFUL writes of <projectRoot>/Library/editor-state.json, lifetime, never reset. It is the
    // ONLY thing in the tree that can tell "the editor READ this project's state" from "it read it and
    // wrote it straight back", because those two produce BYTE-IDENTICAL files -- no assertion over the
    // file's content can see the difference (D5). Sabotage seed S3 makes a project open write, and
    // I176 is its only witness anywhere. Do not delete it.
    // A FAILED write does not move it (D13): the counter is an assertion about the DISK, not about the
    // attempt, which is what makes I182's "one WARN across ten ticks, and the count stays 0" sayable.
    [[nodiscard]] std::size_t projectStateWriteCount() const noexcept;

    // ---- task E.4.2 black-box accessors: the ImGui-free GPU tier's ONLY window into a refusal.
    // Exists for the same reason logRecordCount() (2.2.5 D16) and viewportCamera() (2.3.1 D6) do.
    [[nodiscard]] bool sceneContainmentOfferOpen() const noexcept;
    // A VIEW into the live FileFlow -- the scenePath() caveat applies; copy it before the next tick().
    [[nodiscard]] std::string_view sceneContainmentOfferProject() const noexcept;
    // MONOTONIC, per process. offerOpen() alone cannot tell "was never refused" from "was refused and
    // dismissed", so every GPU-tier claim about a refusal is a DELTA on this counter -- E.3.2's
    // panelDrawnCount lesson, verbatim. It MIRRORS the flow's own refusalSerial, absolutely: that
    // serial survives every drain (scene_session.cpp's clearContainmentOffer), so two refusals
    // separated by a dismiss inside ONE tick are two counts, not one.
    [[nodiscard]] std::size_t sceneContainmentRefusalCount() const noexcept;

    // ---- task E.6.2 -----------------------------------------------------------------------------------
    // THE transform-tool state (D3). READ-ONLY here: the toolbar and the Viewport's keys are its writers, and a
    // test drives it through the toolbar's request seams, never by writing it.
    [[nodiscard]] const TransformToolState& toolState() const noexcept { return transformTools; }
    // How many times editor_prefs.json was WRITTEN, successfully -- the projectStateWriteCount() posture: a
    // re-written file is byte-identical, so only a counter can tell "written once per commit" from "written per
    // drag frame". 0 for an instance with no preferences path.
    [[nodiscard]] std::size_t editorPrefsWriteCount() const noexcept { return editorPrefsWrites; }
    // The toolbar's click-equivalents (D21): each writes a pending member the next tick copies into ShellUiState
    // and then clears -- the requestUndo() shape. A request does exactly what a click on its control could do that
    // frame: nothing while the control is drawn disabled or an ImGui modal is open, and a refused one is DROPPED,
    // never deferred. No tier in this tree can click.
    void requestToolbarTool(TransformTool tool) noexcept { pendingToolbarTool = tool; }
    void requestToolbarSpace(GizmoSpace space) noexcept { pendingToolbarSpace = space; }
    void requestToolbarSnapToggle() noexcept { pendingToolbarSnapToggle = true; }
    void requestToolbarSnapStep(float step) noexcept { pendingToolbarSnapStep = step; }
    void requestToolbarUndo() noexcept { pendingToolbarUndo = true; }
    // What the chrome DREW last frame (shell_chrome_record.hpp) -- the GPU tier's window onto the three strips.
    [[nodiscard]] const ShellChromeRecord& shellChromeRecord() const noexcept { return chromeRecord; }
    // ---- task 4.7.1 -------------------------------------------------------------------------------------------
    // The play session (play_session.hpp): the mode, the game clock and the game's own input state. READ-ONLY here;
    // the toolbar, the chords and requestPlayControl are its only writers, through applyPlayControl.
    [[nodiscard]] const PlaySession& playSession() const noexcept { return playSessionValue; }
    // The toolbar's click-equivalent, the requestToolbarTool shape: applied on the NEXT tick through the control's own
    // gate (playControlEnabled), and DROPPED, never deferred, when refused.
    void requestPlayControl(PlayControl control) noexcept { pendingPlayControl = control; }
    // task F.1.3: Edit > Duplicate / Delete's click-equivalent, the requestToolbarTool shape: copied into the next
    // tick's ShellUiState, applied only while the items are enabled and no modal is up, DROPPED otherwise, and a
    // refusal in Play counted by playLockRefusalCount().
    void requestEditAction(EditAction action) noexcept { pendingEditAction = action; }
    // task F.2.1: View > Full Screen's click-equivalent, the same one-tick shape: copied into the next tick's
    // ShellUiState, applied only while the app manages its window and no modal is up, DROPPED otherwise.
    void requestFullScreenToggle() noexcept { pendingFullScreenToggle = true; }
    // How many toggles were applied to the window: "refused" and "never arrived" differ by this count.
    [[nodiscard]] std::size_t fullScreenToggleCount() const noexcept { return fullScreenToggles; }
    // task F.2.2: View > Viewport's click-equivalent, the same one-tick shape: copied into the next tick's
    // ShellUiState, resolved (the field of view only in Perspective, the tonemap sanitised) and applied only while a
    // Viewport panel exists and no modal is up, DROPPED otherwise -- never held to a later tick.
    void requestViewportOptions(const ViewportOptions& options) { pendingViewportOptions = options; }
    // D4: how many requests the scene lock refused while a game played -- an undo, a redo, a create, a drop, and any
    // file action but Quit. "Refused" and "never arrived" differ by this count.
    [[nodiscard]] std::size_t playLockRefusalCount() const noexcept { return playLockRefusals; }
    // task 4.7.3 (D6): how many Plays the autosave refused -- a dirty scene whose recovery copy or play record could
    // not be written. "Refused" and "never pressed" differ by this count.
    [[nodiscard]] std::size_t playAutosaveRefusalCount() const noexcept { return playAutosaveRefusals; }
    // task 4.7.3: how many Plays were refused while a modal was up -- the same-tick path the toolbar cannot see.
    // Refused before the autosave, so one writes nothing and counts nowhere in playAutosaveRefusalCount().
    [[nodiscard]] std::size_t playModalRefusalCount() const noexcept { return playModalRefusals; }
    // task 4.7.4: what the GPU tier reads of the play scripts (PlayScriptStats).
    [[nodiscard]] PlayScriptStats playScriptStats() const noexcept;
    // D4/F10: whether a file or project request still holds a target path. A request the scene lock abandoned takes its
    // path with it, so none is left for a later action to pick up.
    [[nodiscard]] bool fileRequestPathPending() const noexcept {
        return !fileFlow.requestedPath.empty() || !projectFlow.requestedPath.empty();
    }
    // True while the unsaved-changes prompt is up (the guard the file flow raises on a dirty New / Open / Quit).
    [[nodiscard]] bool unsavedChangesPromptOpen() const noexcept;
    // A platform event for the GPU tier to inject as if the window had polled it: queued, and handled on the NEXT
    // tick after the polled events, through the same handler (so the feed sees it exactly as a real one).
    void requestGameInputEvent(const platform::Event& event) { pendingGameEvents.push_back(event); }
    // ---- task E.6.4 (D27) ------------------------------------------------------------------------------------------
    // What the Welcome window and the New Project dialog DREW last frame (project_ui_view.hpp), read from ImGui.
    [[nodiscard]] const ProjectUiRecord& projectUiRecord() const noexcept { return projectUiRecordValue; }
    // The New Project dialog's click-equivalents, the requestToolbarTool shape: applied on the NEXT tick, and DROPPED,
    // never deferred, when refused. Input writes the two fields the Name widget and a ProjectLocation result write --
    // only while the form is open -- and on that tick the dialog reloads its ACTIVE Name widget from them (an active
    // InputText owns its text). An answer is resolved INSIDE the dialog by its own controls' predicates (Create only
    // while the dialog would let Create be clicked), so it closes the popup the way a click does. No tier can click.
    void requestNewProjectInput(std::string name, std::string location);
    void requestNewProjectAnswer(NewProjectAnswer answer) noexcept { pendingNewProjectAnswer = answer; }
    // task 4.7.3: the recovery offer's modal is up, and its click-equivalent: applied on the NEXT tick through the
    // modal's own predicates (Recover has none, Discard wins), dropped with that tick, never deferred.
    [[nodiscard]] bool playRecoveryOfferOpen() const noexcept { return projectFlow.recoveryOffer.open; }
    void requestPlayRecoveryAnswer(PlayRecoveryAnswer answer) noexcept { pendingPlayRecoveryAnswer = answer; }
    // task 4.6.1: a language card's click. Written to the form's language only while the form is open, on the next
    // tick, and dropped otherwise; the form's language starts at TypeScript every time the dialog opens.
    void requestNewProjectLanguage(ProjectLanguage language) noexcept;

private:
    // task 3.2.4: the two file-scope-shaped helpers §D-12 names, as members because both touch
    // importSession and toolPrefsPath. THE ONLY PLACE THIS TASK LOGS (INV-B10).
    void resolveBlender();
    void applyBlenderOverride(std::string_view absolutePathUtf8);

    // task 3.4.2 (D9/AC-5/AC-6): New Material's DRAIN, called from tick()'s reconcile block and
    // nowhere else -- never from a draw walk. `directoryRel` is the Asset Browser's own current
    // directory ("" == the assets root). Returns true iff a file was written, which the caller folds
    // into the same `refresh` the orphan delete does, so the write and the scan that mints its `.meta`
    // are ONE pass. Every failure arm -- no root, an unlistable directory, name exhaustion, a refused
    // write -- logs exactly ONE WARN and writes nothing (AC-6: no file, no partial state, nothing
    // deleted). The bytes go through material_session.cpp's saveMaterialFile, the ONE .aeromat write
    // path (D12), so this adds no writeTextFileAtomic call site at all.
    [[nodiscard]] bool createMaterialAsset(std::string_view directoryRel);

    // task 4.4.4 (D11): Save as Prefab's DRAIN, called from tick()'s reconcile block and nowhere else. `row` is the
    // Hierarchy row the item was opened on: the whole selection when it is inside it, otherwise that row alone, both
    // through topMost (reparentTargets). Every precondition is RE-DERIVED here, because a project can close and a row
    // can die between the click and the tick. Returns true iff a file was written, which the caller folds into the
    // same `refresh` the material create does, so the write and the scan that mints its `.meta` are ONE pass. A
    // refusal logs exactly ONE WARN and writes nothing. It reads the selection and the World and writes neither, and it
    // never touches the CommandStack: a file is not an edit.
    [[nodiscard]] bool savePrefabAsset(Entity row);

    // ---- task E.4.3: the five orchestrating methods -----------------------------------------------
    // Each takes createMaterialAsset's shape verbatim: the PANEL's root, refuse an empty one, list
    // with includeHidden = true, plan, execute, log exactly ONE line, and requestSelectEntry the
    // result. Called from tick()'s reconcile block and nowhere else, so nothing here runs inside a
    // draw walk.
    //
    // Each returns TRUE iff the operation PERFORMED. The drain ignores the return and sets its own
    // fileOpPerformed flag on ATTEMPT -- the two are different questions, and the asymmetry with
    // materialCreated above is deliberate (see the drain's own comment).
    //
    // Hidden entries are INCLUDED in every listing: a hidden file still owns its name, and a freeness
    // decision taken against a hidden-filtered listing would rename over one.
    [[nodiscard]] bool createAssetFolder(std::string_view parentRel);
    [[nodiscard]] bool renameAssetEntry(std::string_view rel, std::string_view newLeaf);
    [[nodiscard]] bool moveAssetEntry(std::string_view rel, std::string_view destinationDirRel);
    [[nodiscard]] bool deleteAssetEntry(std::string_view rel);

    // TRUE when `rel` IS the Material panel's open document, or is a FOLDER CONTAINING it, AND the
    // session is dirty. Refusing is the honest answer: MaterialSession is path-keyed and sticky, so
    // after a successful rename the session would FOLLOW the new path and discard unsaved edits with
    // no prompt.
    //
    // It lives in EditorApp because EditorApp owns the session. The pure planner knows nothing about
    // materials and MUST NOT: a planner that consulted a UI session would be untestable at tier 0.
    //
    // SEGMENT-WISE prefix, never a raw string prefix: "tex" must not contain "textures/a.aeromat".
    [[nodiscard]] bool assetOpBlockedByDirtyMaterial(std::string_view rel) const;

    // task F.3.1 (D18): TRUE, with one WARN, when a copy into a folder is running and `rel` IS that folder or a folder
    // above it. A sibling, a child and the assets root are not refused.
    [[nodiscard]] bool assetOpBlockedByFileDrop(std::string_view verb, std::string_view rel) const;
    // task F.3.1: the post-draw step of a Dropped session -- the verdict, the per-item checks, the copy's start.
    void startFileDrop();
    // task F.3.1: a finished copy lands (renames each staged entry to its final name, trashes what cannot land). TRUE
    // when anything moved, so the same tick rescans once. Never selects and never navigates.
    [[nodiscard]] bool commitFinishedFileDrop();
    // task F.3.1: stops a running copy, trashes what it staged in the project it started in, and drops the job.
    void cancelFileDrop();

    // task E.4.3 (D12): New Asset > Material records the SAME ActionKind::CreateMaterial the header's
    // New Material button records -- two affordances, ONE implementation, and createMaterialAsset is
    // byte-identical with a second caller.
    //
    // A NewAssetKind TABLE was built here and then DELETED in the code-review round (G4). The plan
    // mandated both it and the CreateMaterial reuse, and the two are mutually exclusive: with the
    // menu taking the reuse path nothing ever called the table, so its label/stem fields were never
    // read, its bounds-check branch was unreachable, and R19's private-member-pointer workaround --
    // a static member rather than an anonymous-namespace table -- was paid for nothing. A SECOND
    // kind is still one producer plus one arm; it does not need a dispatch table to be one edit.

    // ---- task 3.1.5: the drop drains and the ledger's service pass --------------------------------
    // The three drains run in tick()'s RECONCILE block, in surface order, AFTER the material session
    // has been reconciled to this frame's selection and BEFORE the draw walk -- so an entity created
    // by a drop is visible in the Hierarchy in the same frame the drop landed. Each re-resolves the
    // guid against the LIVE database (INV-D8) and recomputes the action from the LIVE World; neither
    // is ever trusted from the payload.
    void applyHierarchyDrop(const HierarchyAssetDrop& drop);
    // task E.5.2: the ONE place a create is placed, pushed, framed and revealed. Called only from tick()'s
    // reconcile block, after the drop drain and before the context router.
    void applyCreate(CreateKind kind);
    // task 4.7.1: one polled (or injected) platform event -- the quit, the focus pair, then the game's feed.
    void handleEvent(const platform::Event& ev);
    [[nodiscard]] bool systemMouseButtonHeld() const;
    // task 4.7.1: the ONE place a control reaches the session (PlaySession::apply), plus what a transition owes.
    void applyPlayControl(PlayControl control);
    // task 4.7.2: the ONE Stop path's body -- every Stop (the toolbar, a chord, a request, a Quit) reaches it through
    // applyPlayControl.
    void restoreAfterPlay();
    // task 4.7.3: Play from Edit writes the recovery copy and the play record BEFORE the session moves. True: Play may
    // start; false: one ERROR was logged, the refusal counted, and the mode stays Edit with nothing parked.
    [[nodiscard]] bool autosaveBeforePlay();
    // task 4.7.3: every Stop rewrites the record with `playing: false`, whether or not Play's own write succeeded.
    void finishPlayRecord();
    void applyViewportDrop(const ViewportAssetDrop& drop);
    void applySlotDrop(const MaterialSlotTextureDrop& drop);
    // The import -> plan -> command sequence. `placement` is the ROOT entity's local Transform, so the
    // same plan serves a viewport drop (a world point) and a Hierarchy drop (local identity).
    void instantiateModelDrop(const AssetRecord& record, Entity parent, const Transform& placement);
    // task 4.4.4: the same sequence for a .aeroprefab -- read, parse, one InstantiatePrefabCommand. `placement` is the
    // copy's root placement composed with the saved root's own Transform.
    void instantiatePrefabDrop(const AssetRecord& record, Entity parent, const Transform& placement);
    // A material assignment is a SetFieldCommand on MeshRenderer's "material" field -- no new command
    // type, and undo comes free.
    void pushMaterialAssign(Entity entity, Guid material);
    // Executes ONE model load for `record` and installs everything it produced: the ledger report, the
    // binding-table entry and the bounds. `preImported` is the DROP's own Full import when it has one,
    // so a dropped model does not import twice in one gesture (once to plan, once to load); null means
    // "read and import here", which is the ledger directive's own path. ONE function, so those two
    // callers can never disagree about what installing a model means.
    void loadModelIntoScene(const AssetRecord& record, const ImportedModel* preImported);
    void loadMaterialIntoScene(const AssetRecord& record);
    // The ledger's service pass: the FIFTH occupant of tick()'s post-draw slot. EVERY GPU create and
    // EVERY GPU destroy this task performs happens inside it. NEVER CALL IT FROM onDraw().
    void serviceSceneAssets();
    // Releases every handle the ledger still holds, through the viewport's own renderer, and clears
    // the binding table. Called on a project swap and at shutdown, BOTH while the panels are alive.
    void releaseSceneAssets();
    // task 4.3.1: THE ONLY PLACE THIS TASK LOGS. Moves the transpiler's pending lines out and writes each at its level.
    void drainScriptLog();

    // task E.4.1 (D4/D5/D13): the end-of-tick reconcile. Compares
    // (project.root(), projectRelativeScenePath(root, session.path())) against the baseline pair below.
    // A ROOT change adopts the baseline and writes NOTHING; a SCENE change inside ONE project writes;
    // anything else does nothing. Called from exactly one place -- tick(), between endFrame() and the
    // quitConfirmed branch -- and from nowhere else. NEVER from a draw walk, never from a destructor,
    // never from requestQuit() (which is noexcept, and a file write must not be inside one).
    //
    // IT FIRST DRAINS ProjectFlow's OUTGOING PAIR (code review), published by openProjectPath before
    // the adopt: a tick that both changed the scene and swapped the project would otherwise record
    // neither -- the reconcile above sees only the root change. Same decider, same baseline, one
    // extra write at most, and the pending fields are cleared whether or not anything was written.
    // This method stays the ONLY place in the tree that writes editor-state.json.
    void persistProjectState();
    // task F.2.1: the ONE writer of editor_prefs.json. It starts from editorPrefsDocument, assigns the keys this app
    // owns, writes when the path is non-empty and keeps the result as the document, whether or not the write held.
    void flushEditorPrefs();
    // task F.2.1: sets the window's minimum size from the UI scale now in force (A13). Only called with a tracker.
    void applyWindowMinimum();

    // BY VALUE + move (task 2.2.4): EditorAppConfig gained a std::string field, so it is no longer
    // trivially copyable and modernize-pass-by-value (--warnings-as-errors in CI) requires this shape.
    EditorApp(ImGuiLayer layer, platform::Context& ctx, EditorAppConfig config);

    ImGuiLayer layer;
    platform::Context* ctx;
    EditorAppConfig config;
    PanelRegistry registry;
    FrameClock frameClock;
    bool running = true;
    bool windowFocused = true;        // a freshly created+shown window normally has focus; a stale false
                                      // would only cost one throttled frame before the first focus event
    bool applyDefaultLayout = false;  // seeded from ImGuiLayer::wantsDefaultLayout(); also set by
                                      // View > Reset Layout / requestLayoutReset()
    // The EXACT COMPLEMENT of applyDefaultLayout, and seeded from the same call: when a layout was
    // RESTORED, buildDefaultLayout never runs, and it is the only reader of defaultDockSlot(). A panel
    // registered after the user's imgui.ini was written therefore has no settings entry at all and
    // ImGui free-floats it. This one-shot places exactly those panels on the first drawn frame.
    // Consumed like applyDefaultLayout (read back out of ShellUiState), never re-armed.
    bool placeUnplacedPanels = false;
    bool presented = false;
    bool undoRequested = false;  // consumed by the next tick(); never survives it (task 2.4.1)
    bool redoRequested = false;
    World sceneWorld;
    Selection sceneSelection;   // [stop:clear]
    CommandStack commandStack;  // F15: noexcept-movable, so EditorApp's own `noexcept = default` move
                                // stays valid. command_stack.hpp's two static_asserts hold that line.
    // [stop:clear]
    RootOrder rootOrder;          // task 2.4.2, D10 (accessor: roots()). entity_ops.hpp's two static_asserts
                                  // hold the same noexcept-move guarantee for this member.
    AssetDatabase assetDatabase;  // task 3.1.1 (D12) -- reconciled in tick(), never pushed. Own six
                                  // static_asserts (asset_database.hpp) hold the noexcept-move
                                  // guarantee this member needs.
    // task 3.1.3 (A19): the RETAINED scan report -- the Issues section reads it through
    // AssetBrowserPanel::setScanReport(), reconciled in the SAME block as assetDatabase itself (F14).
    AssetScanReport lastAssetReport;
    GuidGenerator assetGuids{0};          // task 3.1.1 -- replaced in create() by fromEntropy(); one uint64,
                                          // so this does not affect EditorApp's own `noexcept = default` move.
    bool assetRescanRequested = false;    // task 3.1.1 (AC-38) -- consumed by the next tick()'s reconcile
    bool assetReimportRequested = false;  // task 3.1.2 (AC-39) -- consumed the same way, alongside it
    // task 3.1.3 -- the requestAssetRescan()/requestAssetReimport() shape, a third instance. "" ==
    // nothing requested; consumed by the next tick()'s reconcile block, folded into `orphanToDelete`
    // alongside the panel's own one-shot.
    std::string requestedOrphanDelete;
    // task 3.1.4: the assets-tree watcher. A VALUE member, held to the SAME `noexcept = default` move
    // requirement as assetDatabase -- asset_watcher.hpp's own six static_asserts hold that line.
    AssetWatcher assetWatcher;
    // D8: the ONE downstream signal. Compared with != every tick; a change drives BOTH
    // invalidateListings() and notifyDatabaseRescanned(), for EVERY rescan trigger alike.
    std::uint64_t lastAssetGeneration = 0;
    // code-review BLOCKING-1 test seam -- "" == nothing requested; consumed by the next tick()'s
    // construction of ShellUiState (ShellUiState::focusPanelId's own comment), never re-armed.
    std::string requestedPanelFocus;
    // Non-owning; owned by `registry`, which holds panels through unique_ptr -- so the Panel object
    // is address-stable and this pointer survives an EditorApp move (F21). Null when
    // registerDefaultPanels == false (E13) or if registration was rejected (E14) -- ALWAYS null-check.
    ViewportPanel* viewportPanel = nullptr;
    // task E.6.2 (D3): THE transform-tool state -- a VALUE, so it moves with the app. The Viewport's pointer to it
    // is re-handed every tick above the draw walk; ShellUiState's is rebuilt in the designated initializer. Named
    // apart from its accessor toolState() (the frameClock / clock() precedent).
    TransformToolState transformTools;
    // Non-owning; owned by `registry` (unique_ptr -> address-stable, survives an EditorApp move --
    // F17, the same reason viewportPanel above is legal). Null when registerDefaultPanels == false or
    // if registration was rejected -- ALWAYS null-check.
    ConsolePanel* consolePanel = nullptr;
    // task 2.6.1: non-owning, the SAME precedent as viewportPanel/consolePanel above -- owned by
    // `registry` through unique_ptr, therefore address-stable, null when registerDefaultPanels ==
    // false or registration was rejected (E26), ALWAYS null-checked. D10's per-frame reconcile target.
    AssetBrowserPanel* assetBrowserPanel = nullptr;

    // ---- task 2.5.1 ---------------------------------------------------------------------------
    // Non-owning; F14: setTitle() and the dialog's parent window. The caller contract (create()'s
    // doc comment above) already requires the window to outlive the app.
    platform::Window* window = nullptr;
    SceneSession session;  // the current scene's path (D2/D3: dirtiness itself is NOT stored here)
    FileFlow fileFlow;     // the File-menu state machine's data
    // task 2.6.1: the open project and its own flow state, plus the recent-projects list.
    ProjectSession project;
    ProjectFlow projectFlow;
    RecentProjects recents;
    std::string recentsPath;  // resolved ONCE in create(): config.recentProjectsPath, else D8's default
    // task 3.2.4 (D13): resolved ONCE in create(), exactly as recentsPath above is --
    // config.toolPrefsPath, else defaultToolPrefsPath(). Resolving it at the point of USE instead
    // would give every call site its own chance to fall through to the real machine-wide file.
    std::string toolPrefsPath;
    // Created once in create(); NEVER null on a LIVE app. NULL only on a moved-from app (a defaulted
    // move leaves the source's shared_ptr empty), which is why the drain in tick() is null-guarded
    // (plan A18) rather than assumed non-null.
    std::shared_ptr<DialogChannel> dialogChannel;
    std::string lastTitle;  // D16: setTitle() only when this string CHANGES

    // ---- task 3.2.1 -----------------------------------------------------------------------------
    ModelImportSession importSession;                  // task 3.2.1 -- a VALUE member (INV-M13)
    ImportDetailsPanel* importDetailsPanel = nullptr;  // non-owning; owned by `registry` (unique_ptr ->
                                                       // address-stable, survives an EditorApp move).
                                                       // Null when registerDefaultPanels == false --
                                                       // ALWAYS null-check.
    bool importTargetIsFolder = false;  // task F.2.3: set where importSession.setTarget runs, handed to the panel
    std::optional<ImportSettings> requestedImportSettings;  // one-shot, consumed by the next tick()
    bool requestedImportApply = false;                      // one-shot, ditto

    // ---- task 3.2.4 one-shots, all consumed by the next tick()'s reconcile ------------------------
    std::string requestedBlenderLocate;  // non-empty == a path to adopt as the override
    bool requestedBlenderConvert = false;
    bool requestedBlenderCancel = false;
    bool requestedBlenderRedetect = false;
    // The PREVIOUS tick's session state, so the two Blender log lines fire on a TRANSITION rather than
    // every frame. A Converting session logging once per frame would be a hundred lines a second.
    int lastBlenderSessionState = 0;

    // ---- task 3.4.2 -------------------------------------------------------------------------------
    MaterialSession materialSession;         // a VALUE member (A-2/INV-4); material_session.hpp's own
                                             // two static_asserts hold the noexcept-move guarantee
                                             // this member needs.
    MaterialPanel* materialPanel = nullptr;  // non-owning; owned by `registry` (unique_ptr ->
                                             // address-stable, survives an EditorApp move). Null when
                                             // registerDefaultPanels == false -- ALWAYS null-check.
    // The three one-shots, all consumed by the next tick()'s reconcile block, each drained as its OWN
    // statement before it is inspected (F9).
    std::optional<MaterialDocument> requestedMaterialDocument;
    bool requestedMaterialApply = false;
    bool requestedMaterialRevert = false;

    // ---- task 3.1.5 -------------------------------------------------------------------------------
    // Declared AFTER assetDatabase and BEFORE the panel pointers, per §0.26. The ledger is PURE -- no
    // GPU, no disk -- so it is safe to destroy at any point; the loader owns no GPU object either, by
    // design, which is what makes the teardown ordering a non-question rather than a hazard. The
    // handles the ledger still holds at shutdown are released EXPLICITLY, through the viewport's own
    // renderer, while that panel is still alive.
    SceneAssetLedger sceneAssetLedger;
    std::unique_ptr<SceneAssetLoader> sceneAssetLoader;  // created in create(); never null on a live app
    // ---- task E.3.3 (D5): ONE ledger, ONE store, ONE clock, ONE budget, THREE consumers -----------
    // The sceneAssetLoader posture exactly: a unique_ptr to an incomplete type, legal because
    // ~EditorApp is defined out of line and both moves are user-declared noexcept. The pointer is
    // ADDRESS-STABLE across an EditorApp move -- the heap object does not move when the unique_ptr
    // does -- which is what lets each consumer be handed it ONCE, in create(), rather than reconciled
    // every tick. Null on a moved-from app, exactly as sceneAssetLoader is.
    std::unique_ptr<ThumbnailService> thumbnails;
    // task 4.3.1: the TypeScript transpiler (esbuild, one child at a time). The thumbnails posture: a unique_ptr to an
    // incomplete src-private type, legal because ~EditorApp and both moves are out of line. Created in create();
    // null on a moved-from app, so every use is null-checked.
    std::unique_ptr<ScriptTranspiler> scriptTranspiler;
    // task E.3.3: the picker's whole session state, one object, because ImGui allows one popup at a
    // time. The sceneAssetLoader posture again -- a unique_ptr to an incomplete src-private type, so
    // the address is stable across this app's own move and each host is handed it ONCE in create().
    std::unique_ptr<AssetPickerState> assetPicker;
    // Captured in create(); the caller's contract already requires it to outlive the app. It is what
    // the service pass destroys retired TEXTURES through -- meshes and materials go back to the
    // ForwardRenderer that minted them, and a texture belongs to the device.
    rhi::Device* sceneAssetDevice = nullptr;
    HierarchyPanel* hierarchyPanel = nullptr;  // non-owning; owned by `registry`
    InspectorPanel* inspectorPanel = nullptr;  // non-owning; owned by `registry`
    std::size_t lastMaterialWriteCount = 0;    // the Apply-nudge edge detector
    std::size_t sceneAssetDirectives = 0;      // directives EXECUTED, lifetime
    std::size_t sceneAssetDestroys = 0;        // GPU handles released, lifetime
    // The three drop one-shots, all consumed by the next tick()'s reconcile block, each drained as its
    // OWN statement before it is inspected (F9).
    // TWO, not three: requestMaterialSlotTextureDrop forwards straight to the Material panel, because
    // the seam must reach that panel's own per-frame document copy and nothing held here can. §0.4
    // states that asymmetry; this is where it shows.
    std::optional<HierarchyAssetDrop> requestedHierarchyDrop;  // [stop:clear]
    std::optional<ViewportAssetDrop> requestedViewportDrop;
    std::optional<CreateKind> pendingMenuCreate;  // task E.5.2 -- the menu bar's click and the seam's
    std::size_t createRefusals = 0;               // task E.5.2 -- member/accessor collision rule

    // ---- task E.3.2 ------------------------------------------------------------------------------
    // A VALUE member, nothrow-movable by composition (its own two static_asserts hold that), so
    // EditorApp's `noexcept` move survives it -- F15's rule, and the reason this class holds no
    // reference members at all.
    ContextRouter contextRouter;
    // Resolved ONCE in create(), exactly as recentsPath and toolPrefsPath above are -- but GATED on
    // config.persistLayout. EMPTY means this instance does not persist preferences at all: read
    // nothing, write nothing. Resolving it at the point of USE instead would give every call site its
    // own chance to fall through to the real machine-wide file.
    std::string editorPrefsPath;
    // The recentsDirty idiom (projectFlow.recentsDirty), a second instance: the file is written ONLY
    // when a value changed, never per frame.
    bool editorPrefsDirty = false;
    // task F.2.1 (C8): the preferences document as last read or written. A write starts from it, assigns the keys
    // this app owns and keeps every other one, so no writer resets a key it does not own.
    EditorPrefs editorPrefsDocument{};
    // task F.2.1: engaged only when config.managedWindow is. Follows the window from every event handleEvent sees.
    std::optional<WindowStateTracker> windowTracker;
    float windowMinimumScale = 0.0F;    // the UI scale the window's minimum was last applied at
    std::size_t editorPrefsWrites = 0;  // task E.6.2: editorPrefsWriteCount()'s value, named apart from it
    // ---- task E.6.2 -----------------------------------------------------------------------------------
    FrameTimeReadout frameReadout;  // D14: fed once per tick, on the statement after frameClock.tick()
    std::string backendLabel;       // D15: backendDisplayName(device.backendName()), read ONCE in create()
    std::string homeDirectory;      // D16: resolved ONCE in create(); "" disables the "~"
    // task E.6.3 (round 4): resolveBottomDockFraction(config.bottomDockFraction), resolved ONCE in create() and
    // carried into every tick's ShellUiState, so a default layout and every View > Reset Layout split alike.
    float bottomDockFraction = DEFAULT_BOTTOM_DOCK_FRACTION;
    std::optional<TransformTool> pendingToolbarTool;  // D21: the five seams' pending values, cleared every tick
    std::optional<GizmoSpace> pendingToolbarSpace;
    bool pendingToolbarSnapToggle = false;
    std::optional<float> pendingToolbarSnapStep;
    bool pendingToolbarUndo = false;
    // ---- task 4.7.1
    PlaySession playSessionValue;
    // task 4.7.2 (D1): the scene from before Play, parked untouched while the game runs its copy in sceneWorld.
    ParkedScene parkedScene;  // [stop:clear]
    // task 4.7.4: made at every Started, torn down at every Stopped and by ~EditorApp. It borrows sceneWorld and
    // playSessionValue's input, so an EditorApp is never moved while a game is active.
    std::unique_ptr<PlayScripts> playScripts;
    PlayScriptStats playScriptCounts;  // playScriptStats()'s base, named apart from it
    // task 4.7.3: what this Play's record says; finishPlayRecord rewrites it with `playing: false`. No handle.
    PlayRecoveryState playRecord;
    std::size_t playAutosaveRefusals = 0;  // playAutosaveRefusalCount()'s value
    std::size_t playModalRefusals = 0;     // playModalRefusalCount()'s value
    std::optional<PlayControl> pendingPlayControl;
    std::optional<EditAction> pendingEditAction;            // task F.1.3: requestEditAction's request, one tick
    bool pendingFullScreenToggle = false;                   // task F.2.1: requestFullScreenToggle's request, one tick
    std::size_t fullScreenToggles = 0;                      // fullScreenToggleCount()'s value
    std::optional<ViewportOptions> pendingViewportOptions;  // task F.2.2: requestViewportOptions' request, one tick
    bool viewportSliderHeld = false;  // task F.2.2: a View-menu slider was held in the last drawn frame
    std::vector<platform::Event> pendingGameEvents;
    std::size_t playLockRefusals = 0;                       // playLockRefusalCount()'s value
    ShellChromeRecord chromeRecord;                         // shellChromeRecord()'s value, named apart from it
    ProjectUiRecord projectUiRecordValue;                   // task E.6.4: projectUiRecord()'s value
    std::optional<NewProjectInput> pendingNewProjectInput;  // task E.6.4 (D27): applied before a draw
    NewProjectAnswer pendingNewProjectAnswer = NewProjectAnswer::None;  // copied into FileMenuContext, then cleared
    PlayRecoveryAnswer pendingPlayRecoveryAnswer = PlayRecoveryAnswer::None;  // task 4.7.3: the same, for the offer
    std::optional<ProjectLanguage> pendingNewProjectLanguage;                 // task 4.6.1: applied before a draw
    // DISTINCT NAMES from their accessors, the databasePtr/database() rule -- matching
    // ContextRouter::latches/latchCount() and sceneAssetDirectives/sceneAssetDirectiveCount() above.
    std::size_t focusRouteApplies = 0;
    std::size_t focusRouteHolds = 0;
    std::size_t focusRouteDrops = 0;
    std::string lastRoutedPanel;  // "" until the first Apply
    // keyboardFocusPanelId()'s value, copied out of ShellUiState after every drawShellUi. A distinct name
    // from its accessor (the databasePtr/database() rule); a std::string, so the noexcept move survives it.
    std::string keyboardFocusPanel;
    // task F.2.3: probeDockTab()'s panel id and the span its last measurement gave (found == false until one).
    std::string tabProbePanel;
    DockTabSpan tabProbeSpan{};
    // task F.3.1: the drag in from the file manager, folded from the pump's drop events, and the target the Assets
    // panel drew for it on the last tick (drained after every draw walk).
    FileDropSession fileDropSession;
    std::optional<std::string> lastFileDropTarget;
    std::unique_ptr<FileDropCopy> fileDropJob;     // one drop at a time; joined on every path that drops it
    bool fileDropHeldForTest = false;              // setFileDropHeldForTest(): later copies start held
    std::optional<bool> systemMouseButtonForTest;  // setSystemMouseButtonForTest(): replaces the platform's answer

    // ---- task E.4.1 ------------------------------------------------------------------------------
    // The (project root, recorded scene) pair last known to be on disk. A project CHANGE adopts them
    // WITHOUT writing -- the state was just READ, not changed (D5); only a scene change inside ONE
    // project writes. The editorPrefsDirty idiom one layer over: the file is written when a value
    // CHANGED, never per frame. Both are plain std::string, so EditorApp's `noexcept = default` move
    // survives them (every standard library's std::string move is noexcept).
    std::string projectStateRoot;
    std::string projectStateScene;
    // DISTINCT NAME from its accessor, the databasePtr/database() rule -- matching
    // ContextRouter::latches/latchCount() and focusRouteApplies/focusRouteApplyCount() above.
    std::size_t projectStateWrites = 0;

    // ---- task E.4.2 ------------------------------------------------------------------------------
    // DISTINCT NAMES from their accessor, the databasePtr/database() rule -- matching
    // projectStateWrites/projectStateWriteCount() directly above. Both are std::size_t, so
    // EditorApp's `noexcept = default` move survives them unchanged (3.1.4's INV-W9 does not come
    // into play: no node-based container).
    // Monotonic, per process: an ABSOLUTE mirror of FileFlow::containmentOffer::refusalSerial, taken
    // once per tick. Never a delta -- the serial survives every drain, so there is nothing to
    // accumulate, and the delta form it replaced lost a refusal that landed in the same tick as a
    // drain (the code-review round; I191).
    std::size_t containmentRefusals = 0;
};

}  // namespace engine::editor
