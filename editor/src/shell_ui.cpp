// Aero Engine — the ONE new ImGui TU this task adds besides placeholder_panel.cpp (task 2.1.3, D9):
// menu bar, dockspace, the data-driven default layout, and the balanced Begin/End around every
// Panel::onDraw(). editor_app.cpp includes this header but never ImGui itself.
#include "shell_ui.hpp"

#include <aero/editor/command_stack.hpp>
#include <aero/editor/edit_actions.hpp>
#include <aero/editor/editor_camera.hpp>  // ProjectionMode
#include <aero/editor/editor_glyphs.hpp>  // AERO_GLYPH_DEGREE
#include <aero/editor/panel.hpp>
#include <aero/editor/project_settings.hpp>
#include <aero/editor/scene_session.hpp>
#include <aero/editor/selection.hpp>      // task E.3.2: the focus slot's sourceStillValid guard calls
                                          // context.selection.empty(), and panel_context.hpp only
                                          // FORWARD-DECLARES Selection. PUBLIC and ImGui-free.
#include <aero/editor/shortcut_hint.hpp>  // task E.6.2: chordHint + currentHostOs -- every menu hint's ONE spelling
#include <aero/render/tonemap.hpp>        // task F.2.2: TONEMAP_OPERATOR_COUNT, MIN/MAX_EXPOSURE

#include "create_menu_ui.hpp"   // tasks E.5.2, E.6.1: drawCreateMenuItems, drawCreateKindItem
#include "project_ui.hpp"       // task 2.6.1: drawWelcomeWindow / drawNewProjectModal
#include "shell_chrome_ui.hpp"  // task E.6.2: the toolbar, the status bar, the breadcrumb

#include <array>
#include <cstddef>
#include <imgui.h>
#include <imgui_internal.h>  // DockBuilder* (2.1.1 precedent)
#include <optional>
#include <string>
#include <utility>  // code-review BLOCKING-1: std::move(state.focusPanelId)

// <ImGuizmo.h> deliberately follows <imgui.h> and lives in its own trailing include block: it does
// NOT include imgui.h (it forward-declares ImGuiWindow, then names ImDrawList / ImVec2 / ImU32 /
// ImGuiContext), and SortIncludes: CaseSensitive would hoist 'I' above 'i'. The ordering is held
// STRUCTURALLY by .clang-format's ImGuizmo category (Priority 5), not by this comment.
#include <ImGuizmo.h>

namespace engine::editor {

namespace {

// SCREAMING_SNAKE and file-scope, NOT a `constexpr` local named historyFlags: .clang-tidy's
// readability-identifier-naming.ConstexprVariableCase is UPPER_CASE and applies to LOCALS too, so the
// camelBack spelling fails --warnings-as-errors on the Linux lane (the same class of trap as 2.3.3's
// `const bool using_`, which failed VariableCase: camelBack). File scope because both chords share it.
constexpr ImGuiInputFlags HISTORY_SHORTCUT_FLAGS = ImGuiInputFlags_RouteGlobal | ImGuiInputFlags_Repeat;

// The File menu's own shortcut flags. RouteGlobal, exactly like Ctrl+Q/Ctrl+Z above -- a focused
// InputText must be able to win them back. NO Repeat, UNLIKE the history chords (AC-3): holding
// Ctrl+S must write ONCE, not once per frame. ImGuiMod_Ctrl already maps to Cmd on macOS
// automatically (F8) -- no platform-conditional compilation appears anywhere in this file.
constexpr ImGuiInputFlags FILE_SHORTCUT_FLAGS = ImGuiInputFlags_RouteGlobal;

// D18/AC-6. Called after EACH of the three tools-gated items -- a single trailing call would only
// ever tooltip the LAST one, because IsItemHovered answers about the PREVIOUS item only. That is the
// shape the now-deleted disabled-stub helper already got right, and the same trap
// viewport_panel.cpp:539 records.
void ioTooltip(bool available) {
    if (!available && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Scene I/O needs AERO_REFLECT_TOOLS");
    }
}

// task F.2.2: View > Viewport. It edits state.viewportOptions (EditorApp's snapshot, taken before the draw) in draw
// order, so Field of View reads the projection the radios above it left; EditorApp applies the copy after the draw.
void drawViewportOptionsMenu(ShellUiState& state) {
    ViewportOptions& options = state.viewportOptions;
    bool edited = false;
    if (ImGui::MenuItem("Perspective", nullptr, options.projection == ProjectionMode::Perspective)) {
        options.projection = ProjectionMode::Perspective;
        edited = true;
    }
    if (ImGui::MenuItem("Orthographic", nullptr, options.projection == ProjectionMode::Orthographic)) {
        options.projection = ProjectionMode::Orthographic;
        edited = true;
    }
    const bool ortho = options.projection == ProjectionMode::Orthographic;
    ImGui::BeginDisabled(ortho);
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * VIEW_OPTIONS_SLIDER_FONT_MULTIPLE);
    const bool fovMoved =
        ImGui::SliderInt("Field of View", &options.fovDegrees, VIEWPORT_FOV_MIN_DEGREES, VIEWPORT_FOV_MAX_DEGREES,
                         "%d" AERO_GLYPH_DEGREE, ImGuiSliderFlags_AlwaysClamp);
    state.viewportSliderActive |= ImGui::IsItemActive();
    ImGui::EndDisabled();
    edited = edited || fovMoved;
    if (ortho && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("Field of View applies to Perspective");
    }
    ImGui::Separator();
    if (ImGui::BeginMenu("Tonemap")) {  // EndMenu only when this returned true
        for (std::size_t i = 0; i < render::TONEMAP_OPERATOR_COUNT; ++i) {
            const auto candidate = static_cast<render::TonemapOperator>(i);
            if (ImGui::MenuItem(tonemapOperatorMenuLabel(candidate), nullptr, candidate == options.tonemap.curve)) {
                options.tonemap.curve = candidate;
                edited = true;
            }
        }
        ImGui::EndMenu();
    }
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * VIEW_OPTIONS_SLIDER_FONT_MULTIPLE);
    const bool exposureMoved =
        ImGui::SliderFloat("Exposure", &options.tonemap.exposure, render::MIN_EXPOSURE, render::MAX_EXPOSURE, "%.3f",
                           ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);
    state.viewportSliderActive |= ImGui::IsItemActive();
    edited = edited || exposureMoved;
    ImGui::Separator();
    edited = ImGui::MenuItem("Grid", nullptr, &options.grid) || edited;
    edited = ImGui::MenuItem("Gizmos", nullptr, &options.gizmos) || edited;
    edited = ImGui::MenuItem("View Axis", nullptr, &options.viewAxis) || edited;
    edited = ImGui::MenuItem("Stats", nullptr, &options.stats) || edited;
    if (edited) {
        state.viewportOptionsEdited = true;
    }
}

void drawMenuBar(PanelRegistry& panels, PanelContext& context, ShellUiState& state, FileMenuContext& fileMenu,
                 bool fileEnabled) {
    // Editor shortcuts go through ImGui's routing, NEVER ctx.input() (D7/E9): a focused InputText
    // must be able to swallow the chord. ImGuiMod_Ctrl is Cmd on macOS automatically (F8).
    //
    // task 4.7.1 (D4): `editEnabled` is `fileEnabled` with the scene lock folded in -- every chord and item that
    // would change the scene or the document takes it. Quit keeps `fileEnabled`: it is never refused, it only
    // stops the game first (EditorApp), so while a game plays it records a guarded-quit request instead.
    const bool editEnabled = fileEnabled && !sceneLocked(state.playMode);
    const bool canEditSelection = selectionEditEnabled(editEnabled, !context.selection.empty());
    if (fileEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, FILE_SHORTCUT_FLAGS)) {
        if (sceneLocked(state.playMode)) {
            state.guardedQuitRequested = true;
        } else {
            fileMenu.flow.requested = FileAction::Quit;  // D1: the GUARDED quit
        }
    }

    // Task 2.4.1. RouteGlobal, exactly like Ctrl+Q above -- which is what makes a focused InputText
    // win these chords back: InputTextEx binds Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z on the ACTIVE ITEM's own
    // id with the default RouteFocused (imgui_widgets.cpp:5130-5131), and plain RouteGlobal is LAST in
    // the documented priority list (imgui.h:1758). Repeat: ImGui's own text undo repeats, and
    // RepeatUntilKeyModsChange is applied automatically (imgui.cpp:11457-11460), so RELEASING the
    // modifier stops the repeat instead of leaving a stuck auto-repeat on Z. ImGuiMod_Ctrl is Cmd on
    // macOS (imgui.h:1735 + the AddKeyEvent swap at imgui.cpp:1894). The two chords cannot cross-fire:
    // a chord requires an EXACT 4-bit mod match (imgui.cpp:11386, `g.IO.KeyMods != mods`), so this
    // order is documentation, not arbitration.
    //
    // `fileEnabled` gates these too (Phase 2 audit). RouteGlobal is granted with NO modal test at all
    // -- `CalcRoutingScore` (imgui.cpp:10326), the same fact 2.5.1's BLOCKING-2 turned on for the File
    // chords -- and an ungated Ctrl+Z mutates the World behind a modal that is still asking about the
    // PRE-undo document. Answer that modal "Save" and the editor writes a scene the user never saw;
    // the same leak lets Ctrl+Shift+Z re-create content behind the New Project form after its guard
    // was already answered. History is not File, but it discards and rewrites work just the same, so
    // it takes the same gate.
    if (editEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Z, HISTORY_SHORTCUT_FLAGS)) {
        state.undoRequested = true;
    }
    if (editEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, HISTORY_SHORTCUT_FLAGS)) {
        state.redoRequested = true;
    }
    // Ctrl+Y is DELIBERATELY NOT bound (D13): ImGuiMod_Ctrl is Cmd on macOS, so a global Ctrl+Y would
    // bind ⌘Y, which is redo on no platform. InputText keeps its own local Ctrl+Y and is unaffected.

    // task 4.7.1 (D8): Play / Stop, Pause / Resume and Step. RouteGlobal and no Repeat, so a held chord acts once and
    // a focused InputText wins it back. Each one only RECORDS: the toolbar resolves it through the control's own gate
    // (playControlEnabled's inputFree), so these are deliberately not gated on `fileEnabled` here. The exact
    // modifier match keeps the three from crossing, and Ctrl+Shift+P is not Ctrl+P.
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_P, FILE_SHORTCUT_FLAGS)) {
        state.playChord = PlayChord::PlayOrStop;
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_P, FILE_SHORTCUT_FLAGS)) {
        state.playChord = PlayChord::PauseOrResume;
    }
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Alt | ImGuiKey_P, FILE_SHORTCUT_FLAGS)) {
        state.playChord = PlayChord::Step;
    }
    // task F.2.1 (C10): View > Full Screen's chord where the app owns it. macOS's own Ctrl+Cmd+F belongs to SDL's menu
    // item, so it is not bound here. No modal term: full screen touches no document, and the chord works under a
    // modal on macOS too, so the two hosts behave alike.
    if (state.windowManaged && fullScreenChordBound(currentHostOs()) &&
        ImGui::Shortcut(ImGuiKey_F11, FILE_SHORTCUT_FLAGS)) {
        state.fullScreenToggle = true;
    }

    // The three I/O chords additionally require sceneIoAvailable() (D18/AC-6) -- New Scene does not,
    // because it needs no serialization at all.
    const bool io = editEnabled && sceneIoAvailable();
    if (editEnabled && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N, FILE_SHORTCUT_FLAGS)) {
        fileMenu.flow.requested = FileAction::NewScene;
    }
    if (io && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, FILE_SHORTCUT_FLAGS)) {
        fileMenu.flow.requested = FileAction::OpenScene;
    }
    if (io && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, FILE_SHORTCUT_FLAGS)) {
        fileMenu.flow.requested = FileAction::SaveScene;
    }
    if (io && ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_S, FILE_SHORTCUT_FLAGS)) {
        fileMenu.flow.requested = FileAction::SaveSceneAs;
    }

    // task F.1.3: the Edit items' request seam. It sits before the menu bar's early return and outside
    // BeginMenu("Edit"), which no test can open, and it obeys its items' predicate and an open modal, so a request
    // does only what a click on an enabled item could do this frame and is dropped otherwise.
    const bool noModal = ImGui::GetTopMostPopupModal() == nullptr;
    if (state.editActionRequest.has_value() && canEditSelection && noModal) {
        state.editAction = state.editActionRequest;
    }
    // task F.2.1: View > Full Screen's request seam, outside BeginMenu("View") for the same reason, and obeying the
    // item's predicate and an open modal.
    if (state.fullScreenRequested && state.windowManaged && noModal) {
        state.fullScreenToggle = true;
    }
    // task F.2.2: View > Viewport's request seam, on its own line for the same reason, obeying the submenu's
    // availability and an open modal. A refused request is dropped; it is never held to a later tick.
    if (state.viewportOptionsRequest.has_value() && state.viewportOptionsAvailable && noModal) {
        state.viewportOptions = resolveViewportOptionsRequest(state.viewportOptions, *state.viewportOptionsRequest);
        state.viewportOptionsEdited = true;
    }
    if (!ImGui::BeginMainMenuBar()) {
        return;  // F7: End only when Begin returned true
    }
    // task E.6.2 (D10): every hint for an ImGuiMod_Ctrl chord reads the HOST's spelling -- Cmd on macOS, Ctrl
    // elsewhere -- because ImGuiMod_Ctrl binds Cmd there. A runtime call, never a platform branch in this file.
    const HostOs host = currentHostOs();
    if (ImGui::BeginMenu("File")) {
        // task 2.6.1: New/Open Project, Open Recent, then a separator, before the existing scene
        // items. NONE of the four is ever disabled for sceneIoAvailable() -- the project flow is
        // gate-free (D4), so ioTooltip is not called for any of them.
        if (ImGui::MenuItem("New Project...", nullptr, false, editEnabled)) {
            fileMenu.flow.requested = FileAction::NewProject;
        }
        if (ImGui::MenuItem("Open Project...", nullptr, false, editEnabled)) {
            fileMenu.flow.requested = FileAction::OpenProject;
        }
        // BeginMenu obeys the OPPOSITE balance rule from Begin: EndMenu() ONLY when BeginMenu()
        // returned true (.claude/rules/editor.md). An unbalanced call is an IM_ASSERT ABORT in Debug,
        // not a glitch.
        const bool recentsEnabled = editEnabled && !fileMenu.project.recents.paths.empty();
        if (ImGui::BeginMenu("Open Recent", recentsEnabled)) {
            for (std::size_t i = 0; i < fileMenu.project.recents.paths.size(); ++i) {
                const std::string& path = fileMenu.project.recents.paths[i];
                ImGui::PushID(static_cast<int>(i));  // two entries whose LABELS collide would
                                                     // otherwise MERGE into one item -- ImGui derives
                                                     // the ID from the label. MenuItem's `label` is
                                                     // NOT a format string, so a '%' in a path is
                                                     // safe HERE (unlike ImGui::Text).
                if (ImGui::MenuItem(path.c_str())) {
                    fileMenu.project.flow.requestedPath = path;
                    fileMenu.flow.requested = FileAction::OpenProject;
                }
                ImGui::PopID();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Clear Recent Projects")) {
                fileMenu.project.flow.clearRecentsRequested = true;
            }
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("New Scene", chordHint(host, {.ctrl = true}, "N").c_str(), false, editEnabled)) {
            fileMenu.flow.requested = FileAction::NewScene;
        }
        if (ImGui::MenuItem("Open Scene...", chordHint(host, {.ctrl = true}, "O").c_str(), false, io)) {
            fileMenu.flow.requested = FileAction::OpenScene;
        }
        // D18/AC-6: the tooltip names ONLY the AERO_REFLECT_TOOLS reason (finding 8 of the 2.5.1
        // code-review round -- `io` also folds in `fileEnabled`, so with reflect tools ON and a dialog
        // in flight or the modal up, `ioTooltip(io)` would falsely claim "Scene I/O needs
        // AERO_REFLECT_TOOLS". `sceneIoAvailable()` alone is the ONLY thing this tooltip is about, at
        // all three call sites below.
        ioTooltip(sceneIoAvailable());
        // AC-4: nothing to write when the document is clean AND has a path.
        const bool canSave = io && (!context.commands.isClean() || fileMenu.session.untitled());
        if (ImGui::MenuItem("Save Scene", chordHint(host, {.ctrl = true}, "S").c_str(), false, canSave)) {
            fileMenu.flow.requested = FileAction::SaveScene;
        }
        ioTooltip(sceneIoAvailable());
        const std::string saveAsHint = chordHint(host, {.ctrl = true, .shift = true}, "S");
        if (ImGui::MenuItem("Save Scene As...", saveAsHint.c_str(), false, io)) {
            fileMenu.flow.requested = FileAction::SaveSceneAs;
        }
        ioTooltip(sceneIoAvailable());
        ImGui::Separator();
        if (ImGui::MenuItem("Exit", chordHint(host, {.ctrl = true}, "Q").c_str(), false, fileEnabled)) {
            if (sceneLocked(state.playMode)) {
                state.guardedQuitRequested = true;
            } else {
                fileMenu.flow.requested = FileAction::Quit;  // D1: the GUARDED quit
            }
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit")) {
        // Task 2.4.1: these are IMPLEMENTED now, so the disabled-stub helper's "owned by task N"
        // tooltip would be a lie. Built only while the menu is OPEN, so the allocation happens on the
        // frames a human is looking at it. No std::format and no snprintf: += over a string_view is
        // the whole operation.
        const CommandStack& commands = context.commands;
        std::string undoText = "Undo";
        if (const std::string_view label = commands.undoLabel(); !label.empty()) {
            undoText += ' ';
            undoText += label;
        }
        const std::string undoHint = chordHint(host, {.ctrl = true}, "Z");
        // `fileEnabled` for the same reason the chords take it (Phase 2 audit): a modal owns the
        // input, so the history must not move underneath it. Drawn disabled rather than hidden.
        if (ImGui::MenuItem(undoText.c_str(), undoHint.c_str(), false, editEnabled && commands.canUndo())) {
            state.undoRequested = true;
        }
        std::string redoText = "Redo";
        if (const std::string_view label = commands.redoLabel(); !label.empty()) {
            redoText += ' ';
            redoText += label;
        }
        const std::string redoHint = chordHint(host, {.ctrl = true, .shift = true}, "Z");
        if (ImGui::MenuItem(redoText.c_str(), redoHint.c_str(), false, editEnabled && commands.canRedo())) {
            state.redoRequested = true;
        }
        ImGui::Separator();
        // task F.1.3: these two act on the scene's selection whichever panel holds the keyboard (this menu's Undo
        // and Redo are scene history too), and never on an asset.
        if (ImGui::MenuItem("Duplicate", chordHint(host, {.ctrl = true}, "D").c_str(), false, canEditSelection)) {
            state.editAction = EditAction::Duplicate;
        }
        if (ImGui::MenuItem("Delete", DELETE_KEY_HINT, false, canEditSelection)) {
            state.editAction = EditAction::Delete;
        }
        ImGui::Separator();
        // task 2.6.2 (D13): the View toggle can SHOW a hidden panel but cannot REACH a visible one
        // tabbed behind Inspector, which is the state this panel ships in. Disabled -- never a dead
        // handler -- when the panel is not registered (registerDefaultPanels == false, or registration
        // was rejected): setVisible on an unknown id is a LOGGED no-op that would fire an ERROR on
        // every click.
        //
        // SetWindowFocus is what selects the dock TAB, and NOT the way FocusWindow's own "Select in
        // dock node" block suggests -- that block is COMMENTED OUT in 1.92.8 (imgui.cpp:13763-13766,
        // for issue #2304). The selection happens in DockNodeUpdateTabBar instead
        // (imgui.cpp:19611-19613), and for a DOCKED window RootWindow is the window itself (the
        // !window->DockIsActive guard, imgui.cpp:7766). Dock nodes update inside DockSpaceOverViewport,
        // which runs LATER THIS FRAME (line 428), so the click lands with no one-frame lag; MenuItem
        // has already closed its popup by the time it returns true (imgui_widgets.cpp:7533-7535), so
        // this is the frame's last focus write. An unknown name is a silent no-op.
        const bool settingsPanelExists = panels.find(PROJECT_SETTINGS_PANEL_ID) != nullptr;
        if (ImGui::MenuItem("Project Settings...", nullptr, false, settingsPanelExists)) {
            panels.setVisible(PROJECT_SETTINGS_PANEL_ID, true);
            ImGui::SetWindowFocus(PROJECT_SETTINGS_PANEL_ID);
        }
        ImGui::EndMenu();
    }
    // task E.5.2: Create, between Edit and View. Every item is gated on `fileEnabled` for the history items'
    // own reason (above): a modal owns the input, and a create behind the unsaved-changes modal would change
    // the very document the modal is asking about. The drain re-checks (defence in depth) and counts a
    // refusal. The menu RECORDS a kind and applies nothing: EditorApp::applyCreate places, pushes, frames
    // and reveals (D1).
    if (ImGui::BeginMenu("Create")) {  // EndMenu ONLY when BeginMenu returned true
        // task E.6.1: through drawCreateKindItem, like the Hierarchy's two Create Empty items, so Empty
        // carries its icon here too (I285).
        if (drawCreateKindItem("Empty", CreateKind::Empty, editEnabled)) {
            state.createRequest = CreateKind::Empty;
        }
        ImGui::Separator();
        if (const std::optional<CreateKind> typed = drawCreateMenuItems(editEnabled); typed.has_value()) {
            state.createRequest = typed;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        for (std::size_t i = 0; i < panels.count(); ++i) {
            bool shown = panels.visibleAt(i);
            if (ImGui::MenuItem(panels.panelAt(i).title(), nullptr, &shown)) {
                panels.setVisibleAt(i, shown);
            }
        }
        ImGui::Separator();
        // The panel item above is also "Viewport": the suffix gives this submenu an ImGui ID of its own, so hovering
        // one neither opens nor flags the other. EndMenu only when this returned true.
        if (ImGui::BeginMenu("Viewport##viewportOptions", state.viewportOptionsAvailable)) {
            drawViewportOptionsMenu(state);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        // task E.3.2 (D11). The LABEL says what the behaviour DOES -- focus follows the selection --
        // which is the INVERSE reading of the task's own name ("selection-follows-focus router").
        // Recorded here so nobody "corrects" one to match the other: the task number and title are
        // referenced and numbering is append-only, while the user-facing string has to be true.
        //
        // The bool* overload flips state.routeEnabled IN PLACE and returns true on the click -- the
        // panel-toggle loop directly above depends on exactly that -- which is what makes an un-tick
        // take effect in THIS frame: drawMenuBar runs at the top of drawShellUi and the focus slot
        // below reads the new value at guard 2 (D12).
        //
        // In the View menu rather than Edit: this menu is already the panel menu, it is where Reset
        // Layout lives, and the preference is about panels.
        if (ImGui::MenuItem("Focus Follows Selection", nullptr, &state.routeEnabled)) {
            state.routeToggleRequested = true;
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Reset Layout")) {
            state.applyDefaultLayout = true;
        }
        ImGui::Separator();
        const std::string fullScreenHint = fullScreenChordHint(host);
        if (ImGui::MenuItem("Full Screen", fullScreenHint.c_str(), state.windowFullScreen, state.windowManaged)) {
            state.fullScreenToggle = true;
        }
        ImGui::EndMenu();
    }
    // task E.6.2 (D11): `Project / scene` and the dirty dot, in the menu bar's free span -- after the last menu, so
    // its end is the cursor, and before EndMainMenuBar, so it never runs when BeginMainMenuBar returned false.
    drawBreadcrumb(fileMenu.project.session, fileMenu.session, context.commands, state.chromeRecord);
    ImGui::EndMainMenuBar();
}

// The shortcut labels above are DISPLAY STRINGS ONLY -- MenuItem's `shortcut` argument draws text and
// binds nothing. The live bindings are the seven explicit chord registrations at the top of
// drawMenuBar (Ctrl+Q, Ctrl+Z, Ctrl+Shift+Z, Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S) -- every File menu
// item and chord is now LIVE; no disabled stub remains anywhere in the editor (G5).

// The unsaved-changes confirmation modal. A file-local static, drawn in the SAME slot as
// applyHistoryRequests below -- after drawMenuBar returned (EndMainMenuBar has run, so the ID stack
// is clean and OpenPopup is legal, F13) and before the dockspace/panel walk.
constexpr const char* UNSAVED_MODAL_ID = "Unsaved Changes###aero_unsaved";
// The ### form makes the ID stable even though the visible label never changes -- ImHashStr restarts
// the hash at "###" (imgui.cpp:2539-2545), so IsPopupOpen and BeginPopupModal agree by construction.

void drawUnsavedChangesModal(FileMenuContext& fileMenu) {
    if (fileMenu.flow.confirmOpen && !ImGui::IsPopupOpen(UNSAVED_MODAL_ID)) {
        ImGui::OpenPopup(UNSAVED_MODAL_ID);
    }
    if (!fileMenu.flow.confirmOpen) {
        return;
    }
    // F13: EndPopup ONLY when BeginPopupModal returned true -- the BeginMenu family, not the Begin one.
    if (ImGui::BeginPopupModal(UNSAVED_MODAL_ID, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        const std::string name = fileMenu.session.documentName();  // built only while the modal is up
        ImGui::Text("Save changes to \"%s\"?", name.c_str());      // %s, NEVER name.c_str() bare -- a
                                                                   // document name containing '%'
                                                                   // would otherwise be a format bug
        ImGui::TextDisabled("Your changes will be lost if you don't save them.");
        ImGui::Separator();
        if (ImGui::Button("Save")) {
            fileMenu.flow.choice = ConfirmChoice::Save;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();  // Enter == Save
        ImGui::SameLine();
        if (ImGui::Button("Don't Save")) {
            fileMenu.flow.choice = ConfirmChoice::Discard;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) {
            fileMenu.flow.choice = ConfirmChoice::Cancel;
            ImGui::CloseCurrentPopup();
        }
        // ImGui CANNOT dismiss a MODAL with Escape: NavUpdateCancelRequest's popup branch excludes
        // ImGuiWindowFlags_Modal (imgui.cpp:15032) and BeginPopupModal always sets it (imgui.cpp:13232)
        // -- and the editor does not enable ImGuiConfigFlags_NavEnableKeyboard at all
        // (imgui_layer.cpp:79), so that path is doubly dead. Esc is the universal DISMISS key
        // (.claude/rules/editor.md), so we bind it OURSELVES, HERE, inside the body -- repeat=false,
        // one press = one Cancel. Deliberately NOT the global-route chord mechanism used above: the
        // editor-chord rule exists so a focused InputText can win a chord back, but a modal already
        // blocks every other window, and a global Escape route would also fire on the frames the
        // modal is NOT up.
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            fileMenu.flow.choice = ConfirmChoice::Cancel;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else {
        // A SAFETY NET, not the Esc mechanism above: in 1.92.8 the only thing that can reach here is a
        // PROGRAMMATIC close, because a modal also swallows outside clicks. Treating it as Cancel keeps
        // the flow from wedging with confirmOpen stuck true.
        fileMenu.flow.choice = ConfirmChoice::Cancel;
    }
}

// task E.4.2: the THIRD modal, in the SAME post-menu-bar slot as the other two -- drawMenuBar has
// returned, EndMainMenuBar has run, the ID stack is clean and OpenPopup is legal here (2.5.1's F13).
// The ### form makes the ID stable (imgui.cpp:2539-2545), exactly as UNSAVED_MODAL_ID does above.
constexpr const char* CONTAINMENT_MODAL_ID = "Scene Outside Project###aero_scene_containment";
// fix 2.5.1: a SAVE refusal -- containment OR one of D13's name refusals -- under a title that is true of
// both. The SAME ###aero_scene_containment suffix, so it is the SAME popup: ImHashStr restarts at "###"
// (imgui.cpp:2539-2545), BeginPopupModal looks the popup up by that id and Begin finds the window by the
// same hash, while the title bar draws the label handed to Begin this frame (:8640). OpenPopup and
// IsPopupOpen keep using CONTAINMENT_MODAL_ID. A different suffix would make BeginPopupModal look for a
// popup nobody opened and draw nothing at all -- I270 pins both spellings.
constexpr const char* SAVE_REFUSED_MODAL_LABEL = "Scene Not Saved###aero_scene_containment";

void drawSceneContainmentModal(FileMenuContext& fileMenu) {
    ContainmentOffer& offer = fileMenu.flow.containmentOffer;
    if (offer.open && !ImGui::IsPopupOpen(CONTAINMENT_MODAL_ID)) {
        ImGui::OpenPopup(CONTAINMENT_MODAL_ID);
    }
    if (!offer.open) {
        // 2.6.1's BLOCKING-1 FROM THE OTHER SIDE (the code-review round), and it is a real hole rather
        // than belt-and-braces: EditorApp::requestSceneContainmentAccept/Dismiss record the one-shot
        // and NOTHING ELSE -- unlike the buttons below, which also call CloseCurrentPopup. The step-0
        // drain then clears `open`, and from the next frame the bare early return meant this popup was
        // never submitted again and therefore never closed. ImGui owns g.OpenPopupStack and NEVER GCs
        // an entry for a popup that simply stops being submitted: GetTopMostPopupModal
        // (imgui.cpp:12894-12902) tests only the Modal flag -- not Active, not WasActive -- and
        // UpdateHoveredWindowAndCaptureFlags (:5621-5623) then sets g.HoveredWindow = NULL for ever
        // after, which makes every menu, panel, button and dock tab unclickable. project_ui.cpp's
        // drawNewProjectBody records the identical failure for the New Project modal, above its one resolution.
        //
        // Entering the popup is the only way to close it -- CloseCurrentPopup closes the popup at the
        // CURRENT BeginPopupStack level, so it has to be called from inside one. The body is empty by
        // construction (the offer it described is gone), so this costs one frame of an auto-resized
        // empty modal, exactly as any button-driven close does (the popup DOES draw on its closing
        // frame -- E.2.4's latch measurement).
        if (ImGui::IsPopupOpen(CONTAINMENT_MODAL_ID)) {
            if (ImGui::BeginPopupModal(CONTAINMENT_MODAL_ID, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::CloseCurrentPopup();
                ImGui::EndPopup();  // F13: paired ONLY because BeginPopupModal returned true
            }
        }
        return;
    }
    // F13: EndPopup ONLY when BeginPopupModal returned true -- the BeginMenu family, not the Begin one.
    // The LABEL follows the offer's shape and the popup does not (SAVE_REFUSED_MODAL_LABEL's comment).
    if (ImGui::BeginPopupModal(offer.forSave ? SAVE_REFUSED_MODAL_LABEL : CONTAINMENT_MODAL_ID, nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
        // A NAMED std::string, never fileNameOf(...).data(): fileNameOf returns a view INTO its
        // argument (scene_session.cpp:124-134), and a string_view carries no terminator guarantee at
        // all -- THIS IS THE SHAPE, not a fix for an overrun observed here. Measured for this call
        // site (the code-review round, S15): `offer.scenePath` is an OWNING std::string and
        // fileNameOf returns a SUFFIX of it, so .data() happens to be NUL-terminated at the leaf's
        // end and the seed produced byte-identical output with no ASan report. It is the caller-side
        // property that makes it safe, not the function's contract, and a future producer handing
        // this field a non-owning slice would turn it into a real read past the end. The
        // documentName() precedent above is the same construction for the same reason.
        const std::string leaf(fileNameOf(offer.scenePath));
        // %s ALWAYS, NEVER Text(leaf.c_str()) bare -- a file named "100%s.scene.json" is otherwise a
        // format bug, and E.3.4's validation pass confirmed that trap live for "100%s.aeromat".
        ImGui::Text(offer.forSave ? "Cannot save \"%s\" here." : "Cannot open \"%s\".", leaf.c_str());
        ImGui::TextDisabled("%s", offer.reason.c_str());  // the ERROR's OWN bytes (D6/AC-20)
        ImGui::Separator();
        // D9: a refused SAVE never offers a project, because accepting one routes through
        // adoptProject -> newScene -> World::clear() + CommandStack::clear() and would discard the
        // very work the user pressed Save to preserve. The resolver does not even perform the walk
        // for a save, so projectRoot is empty there anyway -- BOTH terms are spelled, because a
        // future resolver change must not silently grow a button.
        const bool offerable = !offer.forSave && !offer.projectRoot.empty();
        // The asset browser's modal recipe (#109): every button and key only RECORDS an answer here, and
        // ONE resolution below acts on it -- so dismiss can win over accept, and every path closes the
        // popup the same way.
        bool accept = false;
        if (offerable) {
            const std::string label =
                offer.projectName.empty() ? std::string("Open That Project") : ("Open \"" + offer.projectName + "\"");
            accept = ImGui::Button(label.c_str());  // a Button's label is NOT a format string
            // The DEFAULT button when a project is offered. SetItemDefaultFocus only marks it: with nav
            // off it carries NO key (asset_browser_panel.cpp's drawRenameModal cites why), so Return is
            // bound by hand below.
            ImGui::SetItemDefaultFocus();
            ImGui::SameLine();
        }
        bool dismiss = ImGui::Button(offerable ? "Cancel" : "OK");
        if (!offerable) {
            ImGui::SetItemDefaultFocus();  // the DEFAULT button when dismissing is the only answer
        }
        // Esc is HAND-BOUND, and that is deliberate rather than a workaround: NavUpdateCancelRequest's
        // popup branch EXCLUDES ImGuiWindowFlags_Modal (imgui.cpp:15032) and the editor never sets
        // ImGuiConfigFlags_NavEnableKeyboard (imgui_layer.cpp:79), so that path is doubly dead -- the
        // unsaved-changes modal above states the identical reasoning. repeat=false: one press, one
        // dismiss. NO TIER IN THIS TREE CAN PRESS A KEY; validation row 9 is its only witness
        // anywhere.
        dismiss = ImGui::IsKeyPressed(ImGuiKey_Escape, false) || dismiss;
        // RETURN is hand-bound for the SAME reason (fix 2.5.1's code-review round: the save refusal makes
        // this modal an everyday path), and answers the DEFAULT button: "Open that project" when one is
        // offered, the dismiss otherwise. KeypadEnter is a DISTINCT key (imgui.h:1678). Gated on the SAME
        // `offerable` that draws the Open button, so Return can never accept an offer the modal does not
        // show -- the step-0 drain re-tests it anyway (SS48). I270 pins this as source text; rows 12 and 13
        // of editor/validation/2.5.1-fix-save-as-scene-suffix.md are its only behavioural witnesses.
        const bool enterPressed =
            ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
        accept = (enterPressed && offerable) || accept;
        dismiss = (enterPressed && !offerable) || dismiss;
        // Dismiss WINS over accept in a frame carrying both: the safe answer opens nothing. And 2.6.1's
        // BLOCKING-1 on EVERY path: ImGui owns g.OpenPopupStack and never GCs an entry for a popup that
        // simply stops being submitted, so an answer without CloseCurrentPopup sets g.HoveredWindow =
        // NULL FOREVER AFTER and every menu, panel and dock tab becomes unclickable
        // (project_ui.cpp's drawNewProjectBody, above its one resolution). S16, and validation row 11 is its
        // only witness.
        if (dismiss) {
            offer.dismissRequested = true;
            ImGui::CloseCurrentPopup();
        } else if (accept) {
            offer.acceptRequested = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    } else {
        // A SAFETY NET, not the Esc mechanism above: in 1.92.8 the only thing that can reach here is
        // a PROGRAMMATIC close, because a modal also swallows outside clicks. Treating it as a
        // dismiss keeps the flow from wedging with `open` stuck true.
        offer.dismissRequested = true;
    }
}

// Applied HERE -- after drawMenuBar returned (EndMainMenuBar has run) and BEFORE the dockspace and the
// panel walk. That is the precondition .claude/rules/editor.md's "never mutate the World during a draw
// walk" actually protects: no ImGui tree is open and no eachChild walk is in flight
// (viewport_panel.cpp:264-266 records the same reasoning for the selection write). Applying here rather
// than back in tick() is what makes THIS frame's panels show post-undo state, with no lag (D19/AC-21).
//
// Undo before redo when both are set in one frame: the two chords cannot both fire (an exact mod match,
// imgui.cpp:11386), but requestUndo() and requestRedo() can both be called before one tick. A fixed
// order makes that deterministic and testable; the net effect is a no-op plus two DEBUG lines (E12).
void applyHistoryRequests(PanelContext& context, ShellUiState& state) {
    if (sceneLocked(state.playMode)) {  // task 4.7.1 (D4): a request that arrived with the lock is dropped, not kept
        state.undoRequested = false;
        state.redoRequested = false;
        return;
    }
    CommandContext cmd = toCommandContext(context);
    if (state.undoRequested) {
        state.undoRequested = false;
        context.commands.undo(cmd);
    }
    if (state.redoRequested) {
        state.redoRequested = false;
        context.commands.redo(cmd);
    }
}

// task F.1.3: Edit > Duplicate and Edit > Delete, applied in Undo's slot so this frame's panels draw the result. The
// shared path refuses an empty selection and a locked scene itself, before any command exists.
void applyEditRequests(PanelContext& context, ShellUiState& state) {
    const std::optional<EditAction> action = std::exchange(state.editAction, std::nullopt);
    if (!action.has_value()) {
        return;
    }
    switch (*action) {  // no default: a third EditAction must be a -Wswitch error
        case EditAction::Delete:
            pushDeleteEntities(context, context.selection.entities());
            break;
        case EditAction::Duplicate:
            if (pushDuplicateEntities(context, context.selection.entities())) {
                state.editReveal = context.selection.primary();
            }
            break;
    }
}

// The balanced-End core (E1). Hidden panels `continue` before Begin, so they never call End either;
// a visible panel's End() is unconditional — Begin's return value only gates onDraw().
void drawPanels(PanelRegistry& panels, PanelContext& context) {
    for (std::size_t i = 0; i < panels.count(); ++i) {
        bool open = panels.visibleAt(i);
        if (!open) {
            continue;  // hidden: no Begin, therefore no End (E1)
        }
        Panel& panel = panels.panelAt(i);
        const PanelOptions opts = panel.options();

        ImGuiWindowFlags flags = 0;
        if (opts.noScrollbar) {
            flags |= ImGuiWindowFlags_NoScrollbar;
        }
        if (opts.hasMenuBar) {
            flags |= ImGuiWindowFlags_MenuBar;
        }
        if (opts.noScrollWithMouse) {
            flags |= ImGuiWindowFlags_NoScrollWithMouse;
        }

        if (opts.noPadding) {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0F, 0.0F));
        }
        const bool contentVisible = ImGui::Begin(panel.id(), &open, flags);
        if (opts.noPadding) {
            ImGui::PopStyleVar();  // pop right after Begin: applies to the window frame, not the
                                   // panel's widgets
        }
        if (contentVisible) {
            // task E.3.2: Begin's own answer, RECORDED. For a docked panel `contentVisible` is exactly
            // "this panel is the selected tab right now", and nothing in this tree could read that
            // before. FIRST in the branch, so the count reflects Begin rather than anything onDraw
            // does -- and INSIDE it, because a count taken outside would tick for a tabbed-away panel
            // and make every routing assertion in I149-I158 vacuous.
            panels.noteDrawn(i);
            panel.onDraw(context);
        }
        ImGui::End();                  // ALWAYS — Begin's return value never gates it
        panels.setVisibleAt(i, open);  // the close-'X' wrote through `open` (E2)
    }
}

// C4: the DockSlot enumerator count, kept in lockstep with panel.hpp by the static_assert below —
// this is what keeps a future 5th slot from silently writing out of bounds into `used`.
constexpr std::size_t DOCK_SLOT_COUNT = 4;
static_assert(static_cast<std::size_t>(DockSlot::Bottom) + 1U == DOCK_SLOT_COUNT,
              "DockSlot gained an enumerator -- widen DOCK_SLOT_COUNT and add its split below");

constexpr std::size_t slotIndex(DockSlot slot) noexcept { return static_cast<std::size_t>(slot); }

// buildDefaultLayout below is the ONLY reader of defaultDockSlot(), and it runs only when there is no
// imgui.ini to restore. So a panel added to the editor AFTER a user's layout was written has no
// settings entry at all, and ImGui falls back to a free-floating window at a default position —
// which is exactly what shipping the Project Settings panel did to every existing install: a sliver
// of a window over the Hierarchy panel, narrow enough to render "Format version" one letter per line.
// It is not specific to that panel; without this, every panel any later task adds lands the same way.
//
// The test is "IS THIS PANEL DOCKED", not "has the ini heard of it". That distinction is the whole
// bug fix: the first shipped version asked the second question and helped nobody who mattered.
// A panel born floating writes a settings entry on quit -- Pos, Size, Collapsed, and NO DockId line
// at all (ImGui omits it when DockId == 0) -- so on the next launch the ini HAS heard of it, the
// narrow predicate skipped it, and the bad placement was preserved forever. That is exactly what
// happened on the machine this was found on: an 81px-wide sliver, faithfully restored every launch.
// Reading DockId covers both populations in one test -- never-seen panels and born-floating ones.
//
// A panel that IS docked is never touched, wherever the user dragged it. That is the promise this
// keeps, and it is the one that matters: an arrangement of docked panels survives exactly.
//
// The accepted cost, stated rather than discovered later: a panel the user deliberately drags OUT of
// the dock is re-docked on the next launch, because ImGui records a deliberate float and a
// never-placed panel identically (no DockId either way) and nothing in the ini can separate them.
// That is a real limitation and it is the right trade here -- viewports are OFF, so a floating panel
// is trapped inside the main window overlapping its neighbours, which is strictly worse than docked
// and is what this fix exists to stop. Persistent floating, if it is ever wanted, needs its own
// design (an explicit Detach affordance and somewhere to record the intent), not a looser predicate.
//
// An unknown panel joins the node that already hosts a panel declaring the SAME defaultDockSlot(),
// rather than re-splitting the dockspace. Two reasons, and the first is the important one: a split
// would resize the arrangement the user built, which is the thing we are trying not to disturb. The
// second is that a slot-mate's CURRENT node is a better reading of "where this belongs" than a fresh
// layout's would be — if the user moved Inspector to the bottom, Project Settings belongs beside it
// there, not on the right where a default layout would have put it. Falls back to the dockspace root
// when no slot-mate is placed (every slot-mate is itself new, or the ini predates all of them).
//
// The ini's settings ID is ImHashStr(name) (imgui.cpp's CreateNewWindowSettings), and our panel ids
// carry no "###" suffix, so ImHashSkipUncontributingPrefix is the identity on them and the hash
// matches. Reading SETTINGS rather than the live window is mandatory here: on the first frame no
// panel has been submitted yet, so FindWindowByName would return null for every one of them and this
// would "place" panels the user had already positioned.
void placeUnplacedPanels(ImGuiID dockId, PanelRegistry& panels) {
    bool placedAny = false;
    for (std::size_t i = 0; i < panels.count(); ++i) {
        const Panel& panel = panels.panelAt(i);
        const ImGuiWindowSettings* const own = ImGui::FindWindowSettingsByID(ImHashStr(panel.id()));
        if (own != nullptr && own->DockId != 0) {
            continue;  // already docked: leave it exactly where the user has it
        }
        ImGuiID target = dockId;
        for (std::size_t j = 0; j < panels.count(); ++j) {
            if (j == i) {
                continue;
            }
            const Panel& sibling = panels.panelAt(j);
            if (sibling.defaultDockSlot() != panel.defaultDockSlot()) {
                continue;
            }
            const ImGuiWindowSettings* const settings = ImGui::FindWindowSettingsByID(ImHashStr(sibling.id()));
            if (settings != nullptr && settings->DockId != 0) {
                target = settings->DockId;
                break;
            }
        }
        ImGui::DockBuilderDockWindow(panel.id(), target);
        placedAny = true;
    }
    // Only when something actually moved: finishing an untouched tree is pure waste.
    if (placedAny) {
        ImGui::DockBuilderFinish(dockId);
    }
}

// D3 + F10: the default/reset dock layout. Only splits a slot at least one registered panel asks
// for — an empty ImGui dock node is not pruned, it renders as a dead grey rectangle.
// task E.6.3 (the code-review round, round 4): `bottomFraction` is NON-DEFAULTED -- EditorApp's resolved value
// (DEFAULT_BOTTOM_DOCK_FRACTION unless a test's config set another), so no call site can build a different Bottom
// split from the one the app resolved.
void buildDefaultLayout(ImGuiID dockId, PanelRegistry& panels, float bottomFraction) {
    std::array<bool, DOCK_SLOT_COUNT> used{};  // value-initialised: all false
    for (std::size_t i = 0; i < panels.count(); ++i) {
        used[slotIndex(panels.panelAt(i).defaultDockSlot())] = true;
    }

    ImGui::DockBuilderRemoveNode(dockId);
    ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockId, ImGui::GetMainViewport()->WorkSize);  // F9/F11

    ImGuiID center = dockId;
    ImGuiID left = 0;
    ImGuiID right = 0;
    ImGuiID bottom = 0;
    if (used[slotIndex(DockSlot::Left)]) {
        left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.20F, nullptr, &center);
    }
    if (used[slotIndex(DockSlot::Right)]) {
        // task E.6.3 (D5): 0.30 -- the mock's measured proportion (a 344-dp Inspector beside the ~1150 dp the 0.20
        // left dock leaves). At the 1280-wide launch it builds a 307-wide dock (content 291), which holds a three-
        // decimal axis value whole for the Cube and the Main Camera; an existing imgui.ini keeps its own split until
        // View > Reset Layout.
        right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.30F, nullptr, &center);
    }
    if (used[slotIndex(DockSlot::Bottom)]) {
        bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, bottomFraction, nullptr, &center);
    }

    for (std::size_t i = 0; i < panels.count(); ++i) {
        const Panel& panel = panels.panelAt(i);
        ImGuiID node = center;
        switch (panel.defaultDockSlot()) {
            case DockSlot::Left:
                node = left;
                break;
            case DockSlot::Right:
                node = right;
                break;
            case DockSlot::Bottom:
                node = bottom;
                break;
            case DockSlot::Center:
                node = center;
                break;
        }
        ImGui::DockBuilderDockWindow(panel.id(), node);  // by NAME — works for never-submitted and
                                                         // currently-hidden panels alike (F11/E13)
    }
    ImGui::DockBuilderFinish(dockId);
}

// FocusWindow's DISPLAY step and nothing else (imgui.cpp:13745-13746, :13770-13771): no SetNavWindow, no
// ClosePopupsOverWindow, no ClearActiveID, no BringWindowToFocusFront. For a window docked in the main
// dockspace RootWindowDockTree is the DockSpaceOverViewport host, which carries NoBringToFrontOnFocus
// (imgui.cpp:20692), so this is a no-op there by the same gate FocusWindow uses.
void bringToDisplayFrontOnly(ImGuiWindow* window) {
    ImGuiWindow* const root = window->RootWindow;
    ImGuiWindow* const display = window->RootWindowDockTree;
    if (((window->Flags | root->Flags | display->Flags) & ImGuiWindowFlags_NoBringToFrontOnFocus) == 0) {
        ImGui::BringWindowToDisplayFront(display);
    }
}

}  // namespace

void drawShellUi(PanelRegistry& panels, PanelContext& context, ShellUiState& state, FileMenuContext& fileMenu) {
    // Task 2.3.3 (D17): FIRST, before anything else submits a window. This call is MANDATORY, not
    // optional: gContext.mbOverGizmoHotspot is reset in exactly ONE place in the whole library
    // (ImGuizmo.cpp:1016, inside BeginFrame), and every operation handler does
    // `type = mbOverGizmoHotspot ? MT_NONE : Get*Type(...)` followed by `mbOverGizmoHotspot |= ...`
    // (ImGuizmo.cpp:2258, :2308, :2431). Skip it and the flag latches true the first time the cursor
    // crosses a handle, after which the gizmo DRAWS but can never be GRABBED again -- a latching,
    // one-way failure no smoke test can see (human validation row 6).
    //
    // It submits a fully transparent, NoInputs, NoBringToFrontOnFocus, NoSavedSettings full-screen
    // window named "gizmo". NoSavedSettings is what keeps it out of aero_editor.ini (AC-15), and
    // NoInputs (=> NoMouseInputs) is what keeps it out of g.HoveredWindow, which is what makes
    // ImGuizmo's own IsHoveringWindow() resolve to "Viewport" (F6). It is HERE rather than in
    // editor_app.cpp (ImGui-FREE by design, 2.1.3 D1) or imgui_layer.cpp (backend lifetime,
    // byte-identical for eight tasks) because THIS is the ImGui frame-composition TU.
    ImGuizmo::BeginFrame();

    // D8/AC-5, widened by BLOCKING-2 (the 2.5.1 code-review round) and again by task 2.6.1:
    // `fileEnabled` gates every File chord AND every File menu item below -- while a native dialog is
    // in flight, the unsaved-changes modal is up, OR the New Project modal is up, the whole menu
    // behaves as disabled at the input layer too, not only visually. Before BLOCKING-2 widened this,
    // the modal being up alone did not stop a chord (e.g. Ctrl+S) from reaching AskWhereToSave and
    // launching a SECOND, native dialog on top of the still-open modal -- `scene_session.cpp`'s
    // `applyFileRequests` mirrors this exact same widening for the request path itself (defence in
    // depth: the chords stay quiet AND the state machine refuses the request even if something else
    // got past this check, e.g. a raw `request*()` call). The 2.5.1 code-review round's BLOCKING-2 is
    // the standing evidence of what a disagreement between the two definitions costs.
    // task E.6.2 (D9): HOISTED, so the menu bar and the toolbar read ONE value -- it cannot change between the two
    // calls (a menu click sets only flow.requested or undoRequested, which modalInputActive does not read).
    const bool fileEnabled = !modalInputActive(fileMenu.flow, fileMenu.project.flow);
    drawMenuBar(panels, context, state, fileMenu, fileEnabled);  // reserves the viewport work area (F9) and is
                                                                 // where Reset Layout can still affect THIS frame
                                                                 // -- the first REAL window, after the
                                                                 // transparent, NoInputs "gizmo" window
    // task E.6.2 (D1): the toolbar, an Up side bar, AFTER the menu bar (Up bars stack in submission order) and
    // BEFORE applyHistoryRequests (an Undo click applies this frame), DockSpaceOverViewport and drawPanels (a tool
    // click reaches updateGizmo this frame). The status bar's place beside it is a convention with no behavioural
    // consequence -- an inset lands next frame either way, and it is the only Down bar -- kept for drift's sake.
    drawToolbar(state, context.commands, fileEnabled);
    drawStatusBar(state);
    drawUnsavedChangesModal(fileMenu);    // may set fileMenu.flow.choice
    drawNewProjectModal(fileMenu);        // the SAME slot as the unsaved-changes modal: drawMenuBar has
                                          // returned, EndMainMenuBar has run, the ID stack is clean and
                                          // OpenPopup is legal here (2.5.1's F13)
    drawSceneContainmentModal(fileMenu);  // task E.4.2 -- the THIRD modal, same slot, same rules (D11)
    drawPlayRecoveryModal(fileMenu);      // task 4.7.3 -- the FOURTH, before the drain that answers it
    {
        // applyFileRequests runs BEFORE applyHistoryRequests, on purpose (plan A32/E22): if one frame
        // carries both a scene swap and an undo request, the undo must be evaluated against the stack
        // that exists AFTER the swap -- which, being freshly cleared, has nothing to undo and takes
        // the ordinary "nothing to undo" path rather than driving a command against the wrong World.
        // toCommandContext's return is a PRVALUE and push()/undo()/redo() take CommandContext&, so the
        // named local `cmd` is mandatory (2.4.2 §A10's rule).
        CommandContext cmd = toCommandContext(context);
        applyFileRequests(cmd, context.commands, fileMenu.session, fileMenu.flow, fileMenu.dialogs, fileMenu.project);
    }
    applyHistoryRequests(context, state);  // task 2.4.1, D19/AC-21
    applyEditRequests(context, state);     // task F.1.3: after the undo, before the panels draw
    // ---- task E.3.2: THE editor's ONE focus slot. -------------------------------------------------
    // Both paths resolve here, in this order, and ImGui::SetWindowFocus is called AT MOST ONCE per
    // frame from this block. Its SIDE EFFECTS are not idempotent: FocusWindow closes every popup above
    // the focused window (imgui.cpp:13740) and STEALS the active widget (imgui.cpp:13754-13756, whose
    // own comment at :13751 names this very slot -- "Focus a window while an InputText in another
    // window is active, if focus happens before the old InputText can run"). Two calls would pay both
    // costs twice for one visible result.
    //
    // POSITION IS LOAD-BEARING and unchanged from 3.1.3's: BEFORE DockSpaceOverViewport, which runs
    // immediately below, because dock nodes update INSIDE it -- so a raise lands with no one-frame lag.
    //
    // THE EXPLICIT PATH WINS (D8), and it MOVES THE KEYBOARD: it is a COMMAND -- Edit > Project
    // Settings..., and the requestPanelFocus seam -- so it keeps SetWindowFocus, which selects the dock
    // tab through DockNodeUpdateTabBar's NavWindow reselect (imgui.cpp:19611-19613), NOT through
    // FocusWindow's own "Select in dock node" block, commented out in 1.92.8 (imgui.cpp:13763-13766,
    // for issue #2304). An unknown id is a silent no-op. Holding the route for the next tick was
    // rejected: the user asked for a specific panel, and popping a different one 16 ms later is
    // exactly the behaviour E.3.2 exists to remove.
    //
    // THE ROUTE SHOWS ITS TARGET AND LEAVES THE KEYBOARD ALONE (the E.3.2 keyboard fix), so a click on
    // a Hierarchy row keeps its focus-scoped Delete / Ctrl+D / F2 working. The pure routeRaise decides
    // HOW: normally it SELECTS THE TAB with TabBarQueueFocus, which TabBarLayout consumes and zeroes
    // (imgui_widgets.cpp:10002-10005) BEFORE DockNodeUpdateTabBar's focus block reads NextSelectedTabId
    // (imgui.cpp:19740-19751) -- the whole reason the keyboard stays. A tab CLICK queues after layout,
    // which is why a click does focus. It falls back to SetWindowFocus where the tab and the keyboard
    // cannot be separated: a keyboard in a SIBLING tab of the target's node, which ImGui re-selects
    // every frame (:19611-19613), and a node whose tab bar does not exist yet (frames 1-2). A floating
    // target is only brought to the display front.
    //
    // RE-READ AT EVERY ImGui BUMP: imgui.cpp:13740, :13754-13756, :19611-19613 and :19740-19751;
    // imgui_widgets.cpp:10002-10005 and :10384-10389 (the const char* TabBarQueueFocus overload
    // IM_ASSERTs on a dock node's tab bar -- only the ImGuiTabItem* one is legal here).
    const bool explicitFocus = !state.focusPanelId.empty();
    if (explicitFocus) {
        const std::string requestedId = std::move(state.focusPanelId);
        state.focusPanelId.clear();
        if (panels.find(requestedId.c_str()) != nullptr) {
            panels.setVisible(requestedId.c_str(), true);  // an EXPLICIT request may re-show a panel
            ImGui::SetWindowFocus(requestedId.c_str());    // an automatic route may NOT (E.3.2 D7)
        }
    }
    {
        const char* const routeTarget = routedPanelId(state.routeSource);
        const ImGuiIO& io = ImGui::GetIO();
        const ImGuiContext* const g = ImGui::GetCurrentContext();  // read once: the guards and the gather
        const RouteGuards guards{
            .enabled = state.routeEnabled,
            // Only the ENTITY arm can be invalidated between the reconcile block and here:
            // applyFileRequests (above) can load a scene, which clears the selection (D6). The asset
            // arms' one-tick window is ACCEPTED and stated -- a vanished target draws a correct EMPTY
            // panel, not a wrong one, and closing it would need a second ShellUiState field for
            // nothing.
            .sourceStillValid = state.routeSource != RouteSource::EntitySelection || !context.selection.empty(),
            // REGISTERED **and** VISIBLE. A route never re-opens a panel the user closed (D7), and a
            // hidden panel is a DROP rather than a HOLD because it could stay hidden forever. This is
            // also the user's second, coarser off switch: close the panel, and the route for it stops.
            // panels.find("") is nullptr (the registry rejects empty ids at add), so a None source is
            // already gone at guard 1 and never reaches a lookup that could matter.
            .targetAvailable = panels.find(routeTarget) != nullptr && panels.visible(routeTarget),
            .explicitFocusThisFrame = explicitFocus,
            .textInputActive = io.WantTextInput,
            // GetDragDropPayload(), not IsDragDropActive(): the latter is internal-only, declared in
            // imgui_internal.h (hierarchy_panel.cpp:265-268 records why a TU may not reach for it).
            .dragPayloadLive = ImGui::GetDragDropPayload() != nullptr,
            // Describes the LAST Manipulate call -- which is the RIGHT frame here, because the route
            // being applied was detected from the previous frame's events (E.1.3's F8, read forwards).
            .gizmoDragActive = ImGuizmo::IsUsing(),
            // nullptr is SAFE and the flag combination is mandatory: with AnyPopupId set, IsPopupOpen
            // never evaluates g.CurrentWindow->GetID(str_id) (imgui.cpp:12887). A real string id with
            // AnyPopupLevel IM_ASSERTs (:12889) and would abort the Debug lanes. Covers a menu left
            // open in the menu bar -- an open BeginMenu popup persists in g.OpenPopupStack across
            // frames -- and a View-menu submenu alike.
            //
            // ...OR THE KEYBOARD IS STILL IN A POPUP WINDOW THAT HAS ALREADY CLOSED (the E.3.2 keyboard
            // fix, measured on row 8 of its validation pass). A menu item's click closes its popup, so on
            // the tick the create lands IsPopupOpen is false while NavWindow is still the closed menu
            // (`Create###Menu_00`; menus and popups alike carry ImGuiWindowFlags_Popup, imgui.cpp:13156,
            // :13186). That window is no dock sibling, so the route would select the tab only -- and the
            // NEXT frame's NewFrame hands the keyboard back to the top-most active window
            // (imgui.cpp:5949-5950), the Material tab the user was in, whose tab ImGui then re-selects
            // (:19611-19613): the Inspector shows for one frame and Material takes the node back. A HOLD,
            // not a Drop, because ImGui ends it by its own rule on the very next frame; the route then
            // decides against the window that really holds the keyboard (Material, a sibling:
            // SetWindowFocus; the Hierarchy: the tab, and the keyboard stays). NavWindow's ROOT, so a
            // keyboard in a CHILD window of the closed popup holds too: a child takes its parent's
            // RootWindow unless it is docked or its parent is a dock host (imgui.cpp:7761-7766, linked by
            // Begin at :7937), and a popup is never a child window, so it is its own root
            // (imgui_internal.h:2979). A docked panel is its own root as well, so nothing else moves.
            .popupOpen = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) ||
                         (g->NavWindow != nullptr &&  // in a closed popup, or in a child window of one
                          (g->NavWindow->RootWindow->Flags & ImGuiWindowFlags_Popup) != 0)};
        state.routeOutcome = routeOutcome(state.routeSource, guards);
        if (state.routeOutcome == RouteOutcome::Apply) {
            // The facts routeRaise decides on, read off ImGui as NAMED BOOLEANS (context_router.hpp keeps
            // every ImGui type out of its public surface). NavWindow's ROOT, never NavWindow itself: a
            // child window holding the keyboard is docked in no node, its root is.
            ImGuiWindow* const target = ImGui::FindWindowByName(routeTarget);
            const ImGuiWindow* const navRoot = (g->NavWindow != nullptr) ? g->NavWindow->RootWindow : nullptr;
            ImGuiDockNode* const node = (target != nullptr) ? target->DockNode : nullptr;
            ImGuiTabItem* const tab = (node != nullptr && node->TabBar != nullptr)
                                          ? ImGui::TabBarFindTabByID(node->TabBar, target->TabId)
                                          : nullptr;
            const RouteRaiseFacts facts{.windowExists = target != nullptr,
                                        .docked = target != nullptr && target->DockIsActive,
                                        .soleWindowInNode = node != nullptr && node->Windows.Size == 1,
                                        .keyboardInSiblingTab = node != nullptr && navRoot != nullptr &&
                                                                navRoot != target && navRoot->DockNode == node,
                                        .tabQueueable = tab != nullptr};
            // NO default: -- a fifth enumerator is a clang-diagnostic-switch failure on the lint lane.
            // SelectTab is returned only when tabQueueable, so `tab`, `node` and `target` are non-null
            // there; DisplayFront only when windowExists.
            bool queueRaisedTab = false;  // task F.2.3: both arms that select a tab end at the ONE queue line below
            switch (routeRaise(facts)) {
                case RouteRaise::Nothing:
                    break;
                case RouteRaise::SelectTab:
                    // The ImGuiTabItem* overload ONLY -- the const char* one asserts on a dock node's bar
                    // (imgui_widgets.cpp:10386). The display step raises a FLOATING dock node's host and is
                    // a no-op inside the main dockspace (bringToDisplayFrontOnly's own comment).
                    queueRaisedTab = true;
                    bringToDisplayFrontOnly(target);
                    break;
                case RouteRaise::DisplayFront:
                    bringToDisplayFrontOnly(target);
                    break;
                case RouteRaise::FocusWindow:
                    ImGui::SetWindowFocus(routeTarget);  // the fall-back: I159(a)'s count stays three
                    // SetWindowFocus only sets SelectedTabId (imgui.cpp:19611-19613), which TabBarLayout never
                    // scrolls to; a queued tab is a scroll target (imgui_widgets.cpp:9997-10006). With no tab bar
                    // yet there is nothing to scroll.
                    queueRaisedTab = tab != nullptr;
                    break;
            }
            if (queueRaisedTab) {
                // A non-null `tab` implies that `node` and its TabBar are non-null too.
                ImGui::TabBarQueueFocus(node->TabBar, tab);
            }
        }
    }
    const ImGuiID dockId = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());
    if (state.applyDefaultLayout) {
        state.applyDefaultLayout = false;
        // Must run AFTER the dockspace exists this frame (E17), with the app's resolved Bottom split.
        buildDefaultLayout(dockId, panels, state.bottomDockFraction);
    } else if (state.placeUnplacedPanels) {
        // `else if`, not a second `if`: a default layout has just placed every panel by definition,
        // so there is nothing unplaced left and running both would be redundant work on the same
        // frame. Same E17 ordering requirement -- the dockspace must exist first. Both flags are
        // one-shot, and this one is never re-armed.
        state.placeUnplacedPanels = false;
        placeUnplacedPanels(dockId, panels);
    }
    drawPanels(panels, context);
    drawWelcomeWindow(fileMenu);  // AFTER the dockspace and the panels, so it FLOATS above them
    // task E.3.2's keyboard fix: which window holds ImGui's keyboard after the WHOLE draw walk -- the
    // ROOT of NavWindow, so a docked panel reads as its own id. LAST on purpose: every focus write of
    // this frame has run by now (I159(h) pins the ordering).
    const ImGuiWindow* const nav = ImGui::GetCurrentContext()->NavWindow;
    state.keyboardFocusWindow = (nav != nullptr) ? std::string(nav->RootWindow->Name) : std::string();
    // task F.2.3: the probed panel's tab, read after every panel drew so this frame's tab bars are laid out.
    state.tabProbe = DockTabSpan{};
    if (!state.tabProbeId.empty()) {
        const std::string probeName(state.tabProbeId);
        ImGuiWindow* const probed = ImGui::FindWindowByName(probeName.c_str());
        ImGuiDockNode* const probedNode = (probed != nullptr) ? probed->DockNode : nullptr;
        ImGuiTabBar* const bar = (probedNode != nullptr) ? probedNode->TabBar : nullptr;
        const ImGuiTabItem* const probedTab = (bar != nullptr) ? ImGui::TabBarFindTabByID(bar, probed->TabId) : nullptr;
        if (probedTab != nullptr) {
            const float tabMin = bar->BarRect.Min.x + ImTrunc(probedTab->Offset - bar->ScrollingAnim);
            state.tabProbe = {.found = true,
                              .tabMinX = tabMin,
                              .tabMaxX = tabMin + probedTab->Width,
                              .visibleMinX = bar->ScrollingRectMinX,
                              .visibleMaxX = bar->ScrollingRectMaxX};
        }
    }
}

}  // namespace engine::editor
