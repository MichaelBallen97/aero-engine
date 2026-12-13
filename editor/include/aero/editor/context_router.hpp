#pragma once
// Aero Engine — the editor's context router (task E.3.2). PUBLIC, PURE, ImGui-FREE, World-FREE and
// session-FREE: it names no panel class, no World, no AssetDatabase and no ImGui type, which is what
// lets the tier-0 shell test drive the whole matrix with no window and no GPU.
//
// THE SPLIT, and it is the design (D13): EditorApp DETECTS (it owns the Selection and both sessions,
// and it is ImGui-free by rule -- 2.1.3 D1), shell_ui.cpp APPLIES (it is the ImGui frame-composition
// TU and owns the one focus slot), and the two pure functions below DECIDE. Nothing here derives which
// panel a PATH belongs to: the router reads the answer each session already wrote (D1). In particular
// it spells NEITHER isImportableModelName NOR isBlendFileName -- it reads ModelImportSession's own
// SessionState, one tick later, and that one tick is the whole price of having no second copy of a
// predicate that would go stale the day a ninth extension lands. routeRaise decides HOW an applied
// route raises its target; shell_ui.cpp gathers the facts.
//
// NO toString, EVER. doctest's DOCTEST_STRINGIFY expands to an UNQUALIFIED toString(...), so a
// toString on a type declared here would be found by ADL, beat doctest's own template and hard-error
// inside doctest.h. A label function, if one is ever wanted, is named anything else
// (audioClipLoadStatusLabel is the precedent) -- and nothing wants one: neither enum below is logged
// or serialized.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>

namespace engine::editor {

// WHAT RAISED A PANEL. THE NUMERIC ORDER **IS** THE PRIORITY (D17): when more than one act is observed
// in a single tick the HIGHEST value wins, so the outcome does not depend on how EditorApp gathers the
// observation. Across ticks the LATER act wins, whatever its priority (task F.2.3).
//
// This enum is NEVER serialized and NEVER logged numerically, so -- unlike AssetBrowserPanel's
// ActionKind and ModelImportSession's SessionState, which are both APPEND-ONLY -- a new source is
// INSERTED at the position its priority demands, not appended. Re-read this sentence before adding
// one, and re-read RT27, which pins every value.
// performance-enum-size: the explicit underlying type is mandatory, like every engine enum.
enum class RouteSource : std::uint8_t {
    None = 0,
    ImportableAsset,  // the browser's selection settled on a file some importer claims
    MaterialAsset,    // the material session retargeted (its OWN sticky rule, never re-derived)
    EntitySelection,  // the scene selection was operated on and is non-empty
};

// The roadmap's "source of selection -> panel id", and the whole of it. TOTAL and PURE.
// Returns a STRING LITERAL: static lifetime, exactly Panel::id()'s own contract, so a caller may hand
// it straight to ImGui::SetWindowFocus with no allocation and no lifetime question. "" for None.
//
// Each id is FROZEN, because it is the ImGui window name AND the imgui.ini settings key
// (panel.hpp:46-48, "RENAMING AN ID ORPHANS EVERY USER'S SAVED LAYOUT FOR THAT PANEL") -- these three
// strings must stay byte-identical to InspectorPanel::id(), MaterialPanel::id() and
// ImportDetailsPanel::id() forever. I159 pins that they do, by reading those three files' source text.
[[nodiscard]] const char* routedPanelId(RouteSource source) noexcept;

// Everything that can stop a latched route from being applied. NAMED BOOLEANS, never an ImGui flag --
// an ImGui type here would make every consumer of this header ImGui-aware (panel.hpp's PanelOptions
// rule, stated in those words at panel.hpp:25-26). Defaults are the PERMISSIVE reading, so a
// partially-filled aggregate in a test says "allow" and each case names only the guard it is about.
struct RouteGuards {
    bool enabled = true;                  // the user preference (View > Focus Follows Selection)
    bool sourceStillValid = true;         // the thing to show still exists (D6)
    bool targetAvailable = true;          // the panel is registered AND visible (D7)
    bool explicitFocusThisFrame = false;  // requestPanelFocus won this frame (D8)
    bool textInputActive = false;         // io.WantTextInput -- FocusWindow STEALS the active widget,
                                          // and a raise that HIDES a tab ends that tab's active widget
                                          // (imgui.cpp:5795-5798)
    bool dragPayloadLive = false;         // GetDragDropPayload() != nullptr (the PUBLIC drag signal)
    bool gizmoDragActive = false;         // ImGuizmo::IsUsing()
    bool popupOpen = false;               // IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup), or the
                                          // keyboard still in a popup that just closed, or in a child
                                          // window of one -- NavWindow's ROOT is the popup (one frame)
};

enum class RouteOutcome : std::uint8_t {
    Drop = 0,  // terminal: the caller CLEARS the latch
    Hold,      // transient: the caller KEEPS the latch and re-evaluates next tick
    Apply,     // raise the panel, then clear the latch
};

// THE ORDER OF THE TESTS IS PART OF THE CONTRACT (D5): every DROP condition is tested BEFORE every
// HOLD condition, so a route that can never become valid is never held forever. RT9 pins it -- a
// DISABLED route with a live drag is Drop, not Hold. Each of the four HOLD conditions is a transient
// ImGui state that ends on a mouse-up, a click-away or an Escape; each of the four non-trivial DROP
// conditions can persist indefinitely.
//
// NAME SHADOWING, deliberate and safe: ShellUiState has a `routeOutcome` MEMBER carrying this
// function's result. `state.routeOutcome = routeOutcome(state.routeSource, guards);` is well-formed --
// the unqualified name finds this function, the member is reachable only through `state.`. Never call
// this from a member function of a type that has a routeOutcome member: member lookup would win.
[[nodiscard]] RouteOutcome routeOutcome(RouteSource source, const RouteGuards& guards) noexcept;

// HOW an Applied route raises its target. Decided by routeRaise below, applied by shell_ui.cpp's focus
// slot. NEVER serialized and NEVER logged; the explicit type is mandatory, like every engine enum.
enum class RouteRaise : std::uint8_t {
    Nothing = 0,   // no window by that name yet, or the only window in a node that hides its tab bar
    SelectTab,     // TabBarQueueFocus on the node's tab bar -- the keyboard stays where it is
    DisplayFront,  // a floating, undocked target: z-order only, FocusWindow's display step and nothing else
    FocusWindow,   // SetWindowFocus, today's behaviour: the keyboard is in a tab this raise hides, or the
                   // node's tab bar does not exist yet
};

// What shell_ui.cpp reads off ImGui for the target, as NAMED BOOLEANS (the RouteGuards rule: an ImGui type
// here would make every consumer of this header ImGui-aware). Defaults describe the common case -- a
// docked target in a node that shows its tabs -- so a partially-filled aggregate says SelectTab.
struct RouteRaiseFacts {
    bool windowExists = true;           // FindWindowByName(id) != nullptr
    bool docked = true;                 // W->DockIsActive
    bool soleWindowInNode = false;      // W->DockNode->Windows.Size == 1: W is the node's visible window already
    bool keyboardInSiblingTab = false;  // NavWindow's root is ANOTHER window docked in W's node
    bool tabQueueable = true;           // node->TabBar exists and holds W's tab
};

// THE ORDER IS THE CONTRACT, as it is for routeOutcome: missing, floating, sole, sibling, queueable, and
// the fall-back last. RT29 pins every adjacent pair.
[[nodiscard]] RouteRaise routeRaise(const RouteRaiseFacts& facts) noexcept;

// What a dock tab looks like after layout (task F.2.3): ImGui's own clip rule for a central-section tab
// (imgui_widgets.cpp:10761, :10768). Named floats, never an ImGui type.
struct DockTabSpan {
    bool found = false;        // the window, its dock node's tab bar and its tab all exist
    float tabMinX = 0.0F;      // BarRect.Min.x + trunc(tab->Offset - tab_bar->ScrollingAnim)
    float tabMaxX = 0.0F;      // tabMinX + tab->Width
    float visibleMinX = 0.0F;  // tab_bar->ScrollingRectMinX
    float visibleMaxX = 0.0F;  // tab_bar->ScrollingRectMaxX
};
// performance-enum-size: the explicit underlying type is mandatory, like every engine enum.
enum class DockTabView : std::uint8_t { Missing = 0, Clipped, InView };
// Clipped iff the tab starts before the visible span or ends after it; a tab exactly on an edge is InView.
[[nodiscard]] DockTabView dockTabView(const DockTabSpan& span) noexcept;

// What EditorApp reads off the selection and the two sessions each tick, as VALUES (task F.2.3). Every
// default is inert, so a partially-filled aggregate says "nothing happened", and a case names only what it
// is about. The string_views point into the sessions and live only for the observe call.
struct RouteObservation {
    std::uint64_t selectionRevision = 0;  // Selection::revision()
    bool selectionNonEmpty = false;       // !Selection::empty()
    std::uint64_t assetActs = 0;          // AssetBrowserPanel::selectActCount(); 0 with no panel
    std::string_view assetSelection;      // AssetBrowserPanel::selection(); "" with no panel
    std::string_view materialTarget;      // MaterialSession::targetPath(), after this tick's reconcile
    std::string_view importTarget;        // ModelImportSession::target()
    bool importSettled = false;           // state() != SessionState::Idle
    bool importClaimed = false;           // state() != SessionState::NotImportable
};

// THE LATCH. One slot, replaced by a later act, cleared by the caller once it has applied or dropped it.
// Holds VALUES ONLY: no World, no session, no AssetDatabase, no filesystem -- so EditorApp's own noexcept
// move survives it (F15), which the two static_asserts below hold structurally.
class ContextRouter {
public:
    // OFF drops any pending route and any waiting act immediately: a held route that fired the moment
    // the preference came back on would be the exact focus-steal this switch exists to prevent.
    void setEnabled(bool on) noexcept;
    [[nodiscard]] bool enabled() const noexcept { return enabledValue; }

    // ---- the observation (task F.2.3). ONE call per tick, from EditorApp's reconcile block, after every
    // session has written. A route follows an ACT, never a change of target: an entity act is a change of
    // Selection::revision(), an asset act is a change of AssetBrowserPanel::selectActCount(), and a click
    // on what is already selected moves the counter with the selection unchanged. The VERDICT -- is the
    // asset the material session's target, is it a model some importer claims -- is read off the sessions
    // each tick; the router derives nothing.
    //
    // THE ORDER OF ITS STEPS IS THE CONTRACT (context_router.cpp numbers them):
    //   1. both baselines ALWAYS advance, enabled or not (a preference suppresses the effect, never the
    //      observation: a baseline left stale would fire an act minutes old on re-enable);
    //   2. while disabled, nothing more happens;
    //   3. an act REPLACES whatever an earlier tick left -- the pending route and any wait -- and then
    //      routes: an entity act first (E.3.2's priority decides within one tick), else the asset act by
    //      the sessions' verdicts. An act that routes nowhere has already cancelled;
    //   4. with no act this tick, a waiting asset act resolves: it ends if the selection left its path,
    //      latches when the import session settles on it claimed, and ends when it settles unclaimed.
    // A waiting act is NOT a Hold: nothing is pending while it waits, so a later act simply replaces it.
    void observe(const RouteObservation& tick);

    // True while an asset act on a model is waiting for the import session's verdict (one tick on a first
    // selection; none on a re-click, where the session is already settled on the path). Tests read it.
    [[nodiscard]] bool awaitingVerdict() const noexcept { return awaiting; }

    [[nodiscard]] RouteSource pending() const noexcept { return pendingSource; }
    void clearPending() noexcept { pendingSource = RouteSource::None; }

    // A LIFETIME counter, deliberately never reset: without it "no route was latched" and "the router
    // did nothing observable" are indistinguishable (MaterialSession::writeCount()'s own reasoning).
    // It counts LATCHES, not observe calls: one observation latches at most once.
    [[nodiscard]] std::size_t latchCount() const noexcept { return latches; }

private:
    void latch(RouteSource source) noexcept;  // sets the one slot and counts; observe() compares

    bool enabledValue = true;
    // Both baselines start at the value their source starts at -- Selection::revision() and the browser's
    // act counter both start at 0 -- so the FIRST tick observes no act and latches nothing. That is also
    // what makes startup silent: EditorApp::create can open a project, which runs newScene ->
    // resetSceneState -> selection.clear(), and an empty selection latches nothing anyway.
    std::uint64_t lastRevision = 0;
    std::uint64_t lastAssetActs = 0;
    std::string awaitingPath;  // the model path of a waiting asset act; meaningful only while `awaiting`
    bool awaiting = false;
    RouteSource pendingSource = RouteSource::None;
    std::size_t latches = 0;
};

static_assert(std::is_nothrow_move_constructible_v<ContextRouter>);
static_assert(std::is_nothrow_move_assignable_v<ContextRouter>);

}  // namespace engine::editor
