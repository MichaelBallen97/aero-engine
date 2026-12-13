// Aero Engine — the context router's out-of-line half (task E.3.2). PURE std C++ and nothing else: no
// ImGui, no SDL, no entt, no logging, no filesystem. Every function here is total.
#include <aero/editor/context_router.hpp>

namespace engine::editor {

const char* routedPanelId(RouteSource source) noexcept {
    // STRING LITERALS: static lifetime, and byte-identical to the three panels' own id() returns --
    // InspectorPanel::id() (editor/src/inspector_panel.hpp:28), MaterialPanel::id()
    // (editor/src/material_panel.hpp:54) and ImportDetailsPanel::id()
    // (editor/src/import_details_panel.hpp:23). I159 reads all four files and compares them.
    //
    // A SWITCH WITH NO default:, on purpose -- adding an enumerator is then a -Wswitch warning at this
    // exact line rather than a silent fall through to "".
    switch (source) {
        case RouteSource::EntitySelection:
            return "Inspector";
        case RouteSource::MaterialAsset:
            return "Material";
        case RouteSource::ImportableAsset:
            return "Import Details";
        case RouteSource::None:
            break;
    }
    return "";
}

RouteOutcome routeOutcome(RouteSource source, const RouteGuards& guards) noexcept {
    // ---- TERMINAL, in this order (D5). NEVER reorder a Drop below a Hold: each of these four can
    // persist indefinitely, so holding on one is holding forever. ----
    if (source == RouteSource::None) {
        return RouteOutcome::Drop;  // nothing pending -- the common case, every frame
    }
    if (!guards.enabled) {
        return RouteOutcome::Drop;  // a held route would fire the moment the preference came back on
    }
    if (!guards.sourceStillValid) {
        return RouteOutcome::Drop;  // the thing to show is gone (D6)
    }
    if (!guards.targetAvailable) {
        return RouteOutcome::Drop;  // unregistered, or hidden -- and it may stay hidden forever (D7)
    }
    if (guards.explicitFocusThisFrame) {
        return RouteOutcome::Drop;  // a command outranks an inference (D8)
    }
    // ---- TRANSIENT: every one of these ends on a mouse-up, a click-away or an Escape, so the latch
    // survives and is re-evaluated next tick rather than being discarded. ----
    if (guards.textInputActive || guards.dragPayloadLive || guards.gizmoDragActive || guards.popupOpen) {
        return RouteOutcome::Hold;
    }
    return RouteOutcome::Apply;
}

RouteRaise routeRaise(const RouteRaiseFacts& facts) noexcept {
    if (!facts.windowExists) {
        return RouteRaise::Nothing;  // SetWindowFocus's own silent no-op for an unknown name
    }
    if (!facts.docked) {
        return RouteRaise::DisplayFront;  // floating: bring it out from behind, take nothing
    }
    if (facts.soleWindowInNode) {
        // Already the visible window -- and the ONLY shape whose tab bar can be hidden, where a queued id
        // is never consumed.
        return RouteRaise::Nothing;
    }
    if (facts.keyboardInSiblingTab) {
        return RouteRaise::FocusWindow;  // imgui.cpp:19611-19613 would flip a tab-only raise back
    }
    if (facts.tabQueueable) {
        return RouteRaise::SelectTab;  // THE automatic path
    }
    return RouteRaise::FocusWindow;  // docked, no usable tab bar: frames 1-2 -- today's behaviour
}

DockTabView dockTabView(const DockTabSpan& span) noexcept {
    if (!span.found) {
        return DockTabView::Missing;
    }
    if (span.tabMinX < span.visibleMinX || span.tabMaxX > span.visibleMaxX) {
        return DockTabView::Clipped;
    }
    return DockTabView::InView;
}

void ContextRouter::setEnabled(bool on) noexcept {
    enabledValue = on;
    if (!on) {
        pendingSource = RouteSource::None;  // OFF empties the latch; it never queues behind the switch
        awaitingPath.clear();               // ...and the wait: an act made before OFF must not fire after ON
        awaiting = false;
    }
}

void ContextRouter::latch(RouteSource source) noexcept {
    pendingSource = source;
    ++latches;
}

// ---- THE BASELINES ADVANCE WHILE DISABLED; ONLY THE EFFECT IS GATED. -----------------------------------------
// Step 1 below runs before the `enabledValue` test, and that order is the whole contract. Gating the baselines
// instead leaves a STALE one behind, so the first observation after the preference is turned back on compares
// this tick's counter against one from before it was turned off, sees an "act", and raises a panel for something
// done minutes ago -- a focus steal triggered by ticking a menu item, which is the exact behaviour this task
// exists to remove. Reachable in three clicks: routing off, click an entity, tick View > Focus Follows
// Selection back on. An observation made while disabled is SEEN and FORGOTTEN, never SKIPPED. RT24 drives it.
void ContextRouter::observe(const RouteObservation& tick) {
    // 1. Both baselines advance, always.
    const bool entityAct = tick.selectionRevision != lastRevision;
    const bool assetAct = tick.assetActs != lastAssetActs;
    lastRevision = tick.selectionRevision;
    lastAssetActs = tick.assetActs;

    // 2. Disabled: seen and forgotten. setEnabled(false) already emptied the pending route and the wait.
    if (!enabledValue) {
        return;
    }

    // 3. A later act REPLACES what an earlier tick left, whatever its priority: the pending route and any wait go
    // first, then the act routes (or routes nowhere, which is itself a cancel).
    if (entityAct || assetAct) {
        pendingSource = RouteSource::None;
        awaitingPath.clear();
        awaiting = false;
        RouteSource best = RouteSource::None;
        if (entityAct && tick.selectionNonEmpty) {
            best = RouteSource::EntitySelection;  // within one tick E.3.2's priority decides: the entity first
        }
        if (assetAct && best == RouteSource::None) {
            if (!tick.assetSelection.empty() && tick.assetSelection == tick.materialTarget) {
                best = RouteSource::MaterialAsset;  // the material session's own sticky answer
            } else if (!tick.assetSelection.empty() && tick.importTarget == tick.assetSelection) {
                if (!tick.importSettled) {
                    // The verdict is one tick away (setTarget leaves Idle, service() classifies post-draw): wait
                    // for it. A wait is NOT a Hold -- nothing is pending, so the next act replaces it.
                    awaitingPath = tick.assetSelection;
                    awaiting = true;
                } else if (tick.importClaimed) {
                    best = RouteSource::ImportableAsset;
                }
            }
        }
        if (best != RouteSource::None) {
            latch(best);
        }
        return;  // an act that routes nowhere has already cancelled
    }

    // 4. No act this tick: resolve a waiting one.
    if (awaiting) {
        if (tick.assetSelection != awaitingPath) {
            awaiting = false;  // the selection left the path with no act (a rename carry, a root change)
            awaitingPath.clear();
        } else if (tick.importSettled && tick.importTarget == awaitingPath) {
            awaiting = false;
            awaitingPath.clear();
            if (tick.importClaimed) {
                latch(RouteSource::ImportableAsset);
            }
        }
    }
}

}  // namespace engine::editor
