#pragma once
// Aero Engine — src-private (F14/D9): the shell UI's state struct + entry point. ImGui appears only
// in shell_ui.cpp; this header stays ImGui-free so editor_app.cpp (which includes it) never needs to
// see ImGui either.
#include <aero/editor/context_router.hpp>  // task E.3.2: RouteSource / RouteOutcome, BY VALUE below.
                                           // PURE and ImGui-free, so this header's own ImGui-free
                                           // contract (which editor_app.cpp depends on) is intact.
#include <aero/editor/create_menu.hpp>     // task E.5.2: CreateKind, BY VALUE below -- PUBLIC and PURE
#include <aero/editor/edit_actions.hpp>    // task F.1.3: EditAction, BY VALUE below
#include <aero/editor/gizmo.hpp>           // task E.6.2: TransformTool, GizmoSpace, TransformToolState -- PURE
#include <aero/editor/panel_registry.hpp>
#include <aero/editor/play_session.hpp>         // task 4.7.1: PlayMode, PlayControl, PlayChord -- PURE
#include <aero/editor/project_ui_view.hpp>      // task E.6.4: ProjectUiRecord, NewProjectAnswer -- PURE
#include <aero/editor/scene_session.hpp>        // task 2.5.1: FileMenuContext names FileFlow/FileDialogHost
#include <aero/editor/shell_chrome_record.hpp>  // task E.6.2: the OUT target -- PURE
#include <aero/editor/status_bar.hpp>           // task E.6.2: StatusBarText, by pointer below -- PURE
#include <aero/editor/viewport_options.hpp>     // task F.2.2: ViewportOptions, BY VALUE below -- PUBLIC and PURE
#include <aero/scene/entity.hpp>                // task F.1.3: Entity, BY VALUE below

#include <optional>  // task E.5.2: ShellUiState::createRequest
#include <string>    // code-review BLOCKING-1: ShellUiState::focusPanelId

namespace engine::editor {

struct ShellUiState {
    bool applyDefaultLayout = false;  // in: build the default layout this frame; out: cleared once
                                      // consumed, or re-set to true by View > Reset Layout
    // In: this frame, dock any panel the restored imgui.ini has never heard of. Out: cleared once
    // consumed, and NEVER re-armed -- unlike applyDefaultLayout there is no menu item that re-sets it.
    // Mutually exclusive with applyDefaultLayout by construction (EditorApp seeds one as the other's
    // negation): a default layout places every panel already, so there is nothing left unplaced.
    bool placeUnplacedPanels = false;
    // task E.6.3 (the code-review round, round 4) -- IN: the Bottom split every default layout builds, View > Reset
    // Layout's included: EditorApp's member, resolved once in create() (resolveBottomDockFraction). The default is
    // the shipping value, so a state built without it lays out exactly as the editor ships.
    float bottomDockFraction = DEFAULT_BOTTOM_DOCK_FRACTION;
    // `quitRequested` is DELETED (task 2.5.1, plan A10/A15): after D1, both Ctrl+Q and File > Exit
    // are FileAction::Quit, routed through FileMenuContext's flow -- nothing writes this field any
    // more, and a field nobody writes is a trap. The confirmed OUTPUT of a GUARDED quit is
    // FileFlow::quitConfirmed.
    // Task 2.4.1. IN: seeded by EditorApp::requestUndo()/requestRedo() (D11); also set INSIDE
    // drawShellUi by Ctrl+Z / Ctrl+Shift+Z and by the Edit menu items. Cleared the moment they are
    // applied, in the SAME drawShellUi call (D19) -- unlike applyDefaultLayout these are NEVER read
    // back by tick(), because reading them back would re-arm the request every frame.
    bool undoRequested = false;
    bool redoRequested = false;
    // code-review BLOCKING-1 test seam (task 3.1.3): IN, consumed by drawShellUi -- selects (and
    // shows) the panel named here as the active TAB in its dock node, the "Edit > Project
    // Settings..." click's OWN two calls (panels.setVisible + ImGui::SetWindowFocus) applied
    // generically instead of to one hardcoded id. Needed because the ImGui-free-at-source GPU tier
    // cannot click a tab, and the Asset Browser shares its dock slot with Console (D3) -- ImGui keeps
    // whichever tab won the FIRST frame active forever afterward, with no further per-frame signal,
    // so a test that needs the SAME panel drawn on a LATER tick has no other way to ask for it. "" (the
    // default) does nothing. Cleared once consumed, never re-armed -- the identical
    // undoRequested/redoRequested posture above.
    std::string focusPanelId;
    // ---- task E.3.2 ------------------------------------------------------------------------------
    // IN: this tick's pending context route, latched by EditorApp's ContextRouter in the reconcile
    // block -- which runs BEFORE this struct is built, so a route detected this tick is applied this
    // tick. RouteSource::None means nothing is pending, which is the common case on every frame.
    RouteSource routeSource = RouteSource::None;
    // IN **and** OUT, and the only field in this struct that is both.
    // IN: the user preference, so the focus slot can refuse a route in the SAME frame the View menu
    // turns it off -- drawMenuBar runs first and flips THIS field in place through ImGui::MenuItem's
    // bool* overload, and the focus slot ~20 lines below reads the new value at guard 2.
    // OUT: EditorApp reads it back and adopts it, but ONLY when routeToggleRequested says the user
    // actually touched the checkbox.
    bool routeEnabled = true;
    // OUT, one-shot: the checkbox was flipped this frame. EditorApp adopts routeEnabled and marks the
    // preference file dirty. The undoRequested shape -- cleared by being rebuilt, never re-armed.
    bool routeToggleRequested = false;
    // OUT: what the focus slot DID with routeSource. Apply and Drop are terminal -- EditorApp clears
    // the latch; Hold keeps it for the next tick. Defaults to Drop so a caller that never reaches the
    // slot (there is none today) fails safe rather than latching forever.
    RouteOutcome routeOutcome = RouteOutcome::Drop;
    // ---- task E.5.2 ------------------------------------------------------------------------------
    // OUT, one-shot: the kind the menu bar's Create menu chose THIS frame. EditorApp copies it into its own
    // pendingMenuCreate after drawShellUi, and the NEXT tick's reconcile block applies it -- the menu bar has
    // no camera and no Hierarchy, so it only records (D1). Cleared by being rebuilt each tick, never re-armed
    // (the routeToggleRequested shape).
    std::optional<CreateKind> createRequest;
    // OUT, written as the LAST statement of drawShellUi (task E.3.2's keyboard fix): the NAME of
    // ImGui's NavWindow's ROOT window after this frame's draw walk, "" when nothing holds the keyboard.
    // For a docked panel that is its id (a docked window is its own RootWindow, imgui.cpp:7762-7766).
    // For a popup or a menu it is ImGui's internal window name. A click's focus lands in EndFrame
    // (imgui.cpp:6321-6322), i.e. AFTER this read -- so a click is seen one tick later. No tier here
    // can click, so no case depends on that.
    std::string keyboardFocusWindow;
    // ---- task E.6.2 ------------------------------------------------------------------------------
    // IN, per-tick COPIES of EditorApp's pending toolbar requests (D21): each does exactly what a click on its
    // control could do THIS frame -- nothing while the control is drawn disabled or while an ImGui modal is open --
    // and a refused one dies with the tick, as a click on a disabled button is lost. Copies, never moves: every
    // type here is trivially copyable, and EditorApp clears its own members after building this struct.
    std::optional<TransformTool> toolbarToolRequest;
    std::optional<GizmoSpace> toolbarSpaceRequest;
    bool toolbarSnapToggleRequest = false;
    std::optional<float> toolbarSnapStepRequest;
    bool toolbarUndoRequest = false;
    // OUT, one-shot: the snap toggle or step COMMITTED this frame (D7) -- EditorApp marks editor_prefs.json dirty.
    bool snapCommitted = false;
    // IN: THE transform-tool state (EditorApp's), rebuilt into this struct every tick so a move cannot strand it.
    // Null draws the tool, space and snap groups disabled -- never a crash.
    TransformToolState* tools = nullptr;
    // IN: the status bar's words, composed by the pure statusBarText every tick. Null draws an empty bar.
    const StatusBarText* statusText = nullptr;
    // OUT target: what the chrome drew (D21). Null records nothing.
    ShellChromeRecord* chromeRecord = nullptr;
    // ---- task 4.7.1 (appended LAST: a designated initialiser follows declaration order) -------------------------
    // IN: the session's mode and the project's availability, read by every play control's predicate this frame.
    PlayMode playMode = PlayMode::Edit;
    PlayAvailability playAvailability = PlayAvailability::NoProject;
    // IN, a per-tick COPY of EditorApp's pending request (the toolbarToolRequest shape): it does what a click on the
    // control could do THIS frame -- nothing while the control is drawn disabled or a modal is open.
    std::optional<PlayControl> playControlRequest;
    // OUT, one-shot: the chord the menu bar saw this frame. It only records; the toolbar resolves it through the
    // control's own gate (playControlEnabled), so a chord can never do more than a click.
    std::optional<PlayChord> playChord;
    // OUT, one-shot: the control the toolbar accepted this frame (a click, a request or a chord). EditorApp applies
    // it after drawShellUi.
    std::optional<PlayControl> playControlPressed;
    // OUT, one-shot: a Quit (the chord or File > Exit) pressed while a game plays. It sets no FileFlow request:
    // EditorApp raises the guarded quit after the draw walk, and the next tick stops the game before the guard runs,
    // so the guard judges the edit-mode document.
    bool guardedQuitRequested = false;
    // ---- task F.1.3 (appended LAST: a designated initialiser follows declaration order) -------------------------
    // IN, a per-tick COPY of EditorApp's pending request (the playControlRequest shape): what a click on an Edit item
    // could do THIS frame -- only while the items are enabled and no modal is up, dropped otherwise.
    std::optional<EditAction> editActionRequest;
    // The action accepted this frame (an item's click or the request), consumed by applyEditRequests before the dock
    // space and the panels. Never read back by EditorApp.
    std::optional<EditAction> editAction;
    // OUT, one-shot: the primary copy an accepted Duplicate selected, for EditorApp's revealPicked; Entity{} otherwise.
    Entity editReveal{};  // [stop:frame]
    // ---- task F.2.1 (appended LAST: a designated initialiser follows declaration order) -------------------------
    bool windowManaged = false;        // IN: EditorApp manages its window (C2); the item's enabled state
    bool windowFullScreen = false;     // IN: window->fullScreen(), the item's check mark, whichever path changed it
    bool fullScreenRequested = false;  // IN: requestFullScreenToggle()'s copy, resolved before BeginMainMenuBar
    bool fullScreenToggle = false;     // OUT: the item, F11 or an accepted request; EditorApp applies it after the draw
    // ---- task F.2.2 (appended LAST: a designated initialiser follows declaration order) -------------------------
    bool viewportOptionsAvailable = false;  // IN: a Viewport panel exists (registerDefaultPanels)
    ViewportOptions viewportOptions{};      // IN: viewportOptions() before the draw; OUT: the menu's edit
    std::optional<ViewportOptions> viewportOptionsRequest;  // IN: requestViewportOptions()'s copy
    bool viewportOptionsEdited = false;                     // OUT: the seam or the menu changed viewportOptions
    bool viewportSliderActive = false;                      // OUT: a View-menu slider is held this frame
    // ---- task F.2.3 (appended LAST: a designated initialiser follows declaration order) -------------------------
    // IN: the panel id whose dock tab drawShellUi measures after the draw walk; "" measures nothing. A view into
    // EditorApp's own string, valid for the call.
    std::string_view tabProbeId;
    // OUT: the probed tab as ImGui laid it out this frame (found == false when it has no tab bar entry).
    DockTabSpan tabProbe{};
};

// task 2.5.1 (plan A14): everything the File menu needs that PanelContext deliberately does NOT
// carry (D17). Built fresh each frame in tick(), exactly like PanelContext, and for the same reason.
struct FileMenuContext {
    SceneSession& session;
    FileFlow& flow;
    FileDialogHost dialogs;  // BY VALUE: two pointers and a string_view
    // task 2.6.1: a REFERENCE, not a value -- ProjectContext already holds references, and copying
    // it per frame would be a second object with the same referents.
    ProjectContext& project;
    // task E.6.4 (D25, D27): the user's home for the two windows' "~" (EditorApp::homeDirectory -- "" disables it),
    // what they DREW (null records nothing), the GPU tier's answer for the New Project dialog, which the dialog
    // resolves through its own controls' predicates, and whether THIS tick applied the GPU tier's typed input -- the
    // one tick the dialog reloads its live Name widget from form.name. Set at the ONE construction site,
    // EditorApp::tick(), and never carried past it.
    std::string_view homeDirectory;
    ProjectUiRecord* projectUiRecord = nullptr;
    NewProjectAnswer newProjectAnswer = NewProjectAnswer::None;
    bool newProjectInputApplied = false;
    // task 4.7.3: the GPU tier's answer to the recovery offer, resolved inside the modal by its own predicates.
    PlayRecoveryAnswer playRecoveryAnswer = PlayRecoveryAnswer::None;
};

// Draws the menu bar, the full-viewport dockspace, and every visible panel (Begin/End around
// onDraw()). `context` is forwarded to every panel unchanged (task 2.2.1). See editor_app.cpp's
// tick() for the frame this runs inside. `fileMenu` is task 2.5.1's fourth parameter (plan A14).
void drawShellUi(PanelRegistry& panels, PanelContext& context, ShellUiState& state, FileMenuContext& fileMenu);

}  // namespace engine::editor
