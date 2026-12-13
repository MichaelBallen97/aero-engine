// Aero Engine — the context router's pure decision and its latch (task E.3.2, RT1-RT30; task F.2.3,
// RT31-RT43). Tier 0: aero_editor_shell_test, no ImGui, no GPU, no window, no World. Every case here is
// a statement about context_router.hpp alone.
#include <aero/editor/context_router.hpp>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>  // the 0.4.1 MSVC trap: this TU CHECKs std::string_view
#include <string_view>
#include <type_traits>
#include <utility>

using engine::editor::ContextRouter;
using engine::editor::DockTabSpan;
using engine::editor::DockTabView;
using engine::editor::dockTabView;
using engine::editor::routedPanelId;
using engine::editor::RouteGuards;
using engine::editor::RouteObservation;
using engine::editor::RouteOutcome;
using engine::editor::routeOutcome;
using engine::editor::RouteRaise;
using engine::editor::routeRaise;
using engine::editor::RouteRaiseFacts;
using engine::editor::RouteSource;

namespace {

// The three frozen ids, spelled here as the test's own expectation rather than read from the router:
// a test that compared routedPanelId's output against routedPanelId's own constant would assert
// nothing (E.1.2's GR8 lesson -- read the value under test OFF the thing under test).
constexpr std::string_view INSPECTOR_ID = "Inspector";
constexpr std::string_view MATERIAL_ID = "Material";
constexpr std::string_view IMPORT_DETAILS_ID = "Import Details";

}  // namespace

TEST_CASE("editor: routedPanelId is total and names the three frozen panel ids (RT1)") {
    // Compared against the test's OWN literals, never against a second call to the function under
    // test -- E.1.2's GR8 lesson: a case that reads both sides off the same source asserts nothing.
    CHECK(std::string_view(routedPanelId(RouteSource::EntitySelection)) == INSPECTOR_ID);
    CHECK(std::string_view(routedPanelId(RouteSource::MaterialAsset)) == MATERIAL_ID);
    CHECK(std::string_view(routedPanelId(RouteSource::ImportableAsset)) == IMPORT_DETAILS_ID);
    CHECK(std::string_view(routedPanelId(RouteSource::None)).empty());
    // TOTAL: the three real sources never return "" -- which is what a missing switch arm would do.
    CHECK_FALSE(std::string_view(routedPanelId(RouteSource::EntitySelection)).empty());
    CHECK_FALSE(std::string_view(routedPanelId(RouteSource::MaterialAsset)).empty());
    CHECK_FALSE(std::string_view(routedPanelId(RouteSource::ImportableAsset)).empty());
}

TEST_CASE("editor: routedPanelId returns a STATIC-lifetime pointer, twice the same address (RT2)") {
    // The contract a caller relies on when it hands the result straight to ImGui::SetWindowFocus with
    // no copy. A std::string(...).c_str() implementation would dangle, and ASan on the Debug lane
    // would catch the read -- but the address comparison catches it on every lane.
    static_assert(noexcept(routedPanelId(RouteSource::None)));
    CHECK(routedPanelId(RouteSource::EntitySelection) == routedPanelId(RouteSource::EntitySelection));
    CHECK(routedPanelId(RouteSource::MaterialAsset) == routedPanelId(RouteSource::MaterialAsset));
    CHECK(routedPanelId(RouteSource::ImportableAsset) == routedPanelId(RouteSource::ImportableAsset));
    CHECK(routedPanelId(RouteSource::None) == routedPanelId(RouteSource::None));
    // ...and three DIFFERENT sources are three different addresses, so the check above is not
    // satisfied by everything returning one shared empty literal.
    CHECK(routedPanelId(RouteSource::EntitySelection) != routedPanelId(RouteSource::MaterialAsset));

    // SABOTAGE-FORCED. The four address comparisons above are BLIND to a
    // `return std::string("Inspector").c_str();` implementation, measured: the temporary is SSO, so it
    // lives in routedPanelId's own frame, and two calls from this same caller put that frame at the
    // same address -- the pointers compare EQUAL while both dangle. ASan does not help either, because
    // detect_stack_use_after_return is OFF by default on this lane. STATIC LIFETIME means the bytes
    // survive arbitrary intervening work, so that is what is asserted: hold the pointer, spend the
    // stack, then read it. (The seed reddens RT1 and RT13 too -- this is the case that should SAY so.)
    const char* const held = routedPanelId(RouteSource::EntitySelection);
    for (int i = 0; i < 32; ++i) {
        (void)routeOutcome(RouteSource::MaterialAsset, RouteGuards{.enabled = (i % 2) == 0});
        (void)routedPanelId(RouteSource::ImportableAsset);
    }
    CHECK(std::string_view(held) == INSPECTOR_ID);
}

TEST_CASE("editor: a None source is ALWAYS Drop, whatever the guards say (RT3)") {
    CHECK((routeOutcome(RouteSource::None, RouteGuards{}) == RouteOutcome::Drop));
    // ...including with every transient guard live, which would be a Hold for any real source.
    const RouteGuards allTransient{
        .textInputActive = true, .dragPayloadLive = true, .gizmoDragActive = true, .popupOpen = true};
    CHECK((routeOutcome(RouteSource::None, allTransient) == RouteOutcome::Drop));
    // ...and with every guard at its most permissive, which would be an Apply for any real source.
    CHECK((routeOutcome(RouteSource::None, RouteGuards{}) != RouteOutcome::Apply));
}

TEST_CASE("editor: the preference being off DROPS, for every source (RT4)") {
    const RouteGuards off{.enabled = false};
    CHECK((routeOutcome(RouteSource::EntitySelection, off) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, off) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, off) == RouteOutcome::Drop));
    // ANTI-VACUITY: the same three sources Apply with the default guards, so `off` is what did it.
    CHECK((routeOutcome(RouteSource::EntitySelection, RouteGuards{}) == RouteOutcome::Apply));
}

TEST_CASE("editor: an invalidated source DROPS (RT5)") {
    const RouteGuards gone{.sourceStillValid = false};
    CHECK((routeOutcome(RouteSource::EntitySelection, gone) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, gone) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, gone) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{}) == RouteOutcome::Apply));
}

TEST_CASE("editor: an unavailable target DROPS -- never HOLDS, because it may stay hidden (RT6)") {
    const RouteGuards hidden{.targetAvailable = false};
    CHECK((routeOutcome(RouteSource::EntitySelection, hidden) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, hidden) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, hidden) == RouteOutcome::Drop));
    // The DISTINCTION this case exists for: it is a Drop, and it is NOT a Hold.
    CHECK((routeOutcome(RouteSource::MaterialAsset, hidden) != RouteOutcome::Hold));
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{}) == RouteOutcome::Apply));
}

TEST_CASE("editor: an explicit focus this frame DROPS the route -- a command outranks an inference (RT7)") {
    const RouteGuards explicitWon{.explicitFocusThisFrame = true};
    CHECK((routeOutcome(RouteSource::EntitySelection, explicitWon) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, explicitWon) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, explicitWon) == RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, explicitWon) != RouteOutcome::Hold));
    CHECK((routeOutcome(RouteSource::ImportableAsset, RouteGuards{}) == RouteOutcome::Apply));
}

TEST_CASE("editor: each transient guard ALONE is a HOLD, never a Drop (RT8)") {
    SUBCASE("a text field has the keyboard") {
        const RouteGuards g{.textInputActive = true};
        CHECK((routeOutcome(RouteSource::EntitySelection, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::MaterialAsset, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::ImportableAsset, g) == RouteOutcome::Hold));
    }
    SUBCASE("a drag payload is live") {
        const RouteGuards g{.dragPayloadLive = true};
        CHECK((routeOutcome(RouteSource::EntitySelection, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::MaterialAsset, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::ImportableAsset, g) == RouteOutcome::Hold));
    }
    SUBCASE("an ImGuizmo drag is in flight") {
        const RouteGuards g{.gizmoDragActive = true};
        CHECK((routeOutcome(RouteSource::EntitySelection, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::MaterialAsset, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::ImportableAsset, g) == RouteOutcome::Hold));
    }
    SUBCASE("a popup is open") {
        const RouteGuards g{.popupOpen = true};
        CHECK((routeOutcome(RouteSource::EntitySelection, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::MaterialAsset, g) == RouteOutcome::Hold));
        CHECK((routeOutcome(RouteSource::ImportableAsset, g) == RouteOutcome::Hold));
    }
    SUBCASE("all four at once is still exactly one Hold") {
        const RouteGuards g{
            .textInputActive = true, .dragPayloadLive = true, .gizmoDragActive = true, .popupOpen = true};
        CHECK((routeOutcome(RouteSource::EntitySelection, g) == RouteOutcome::Hold));
    }
}

TEST_CASE("editor: EVERY Drop is tested BEFORE every Hold -- the ordering IS the contract (RT9)") {
    // THE case that catches a reordered routeOutcome. Each pair below is one terminal condition and
    // one transient condition together: if a Hold were tested first, each would read Hold, and a
    // route that can never become valid would be held forever.
    CHECK((routeOutcome(RouteSource::EntitySelection, RouteGuards{.enabled = false, .dragPayloadLive = true}) ==
           RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{.targetAvailable = false, .textInputActive = true}) ==
           RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::ImportableAsset, RouteGuards{.sourceStillValid = false, .popupOpen = true}) ==
           RouteOutcome::Drop));
    CHECK((routeOutcome(RouteSource::EntitySelection,
                        RouteGuards{.explicitFocusThisFrame = true, .gizmoDragActive = true}) == RouteOutcome::Drop));
    // ...and the maximal case: every terminal AND every transient guard live at once.
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{.enabled = false,
                                                                .sourceStillValid = false,
                                                                .targetAvailable = false,
                                                                .explicitFocusThisFrame = true,
                                                                .textInputActive = true,
                                                                .dragPayloadLive = true,
                                                                .gizmoDragActive = true,
                                                                .popupOpen = true}) == RouteOutcome::Drop));
    // ANTI-VACUITY, and the half that makes the four pairs above statements about ORDER rather than
    // about Drop winning everywhere: each transient guard ALONE, on the same source, is a Hold.
    CHECK((routeOutcome(RouteSource::EntitySelection, RouteGuards{.dragPayloadLive = true}) == RouteOutcome::Hold));
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{.textInputActive = true}) == RouteOutcome::Hold));
    CHECK((routeOutcome(RouteSource::ImportableAsset, RouteGuards{.popupOpen = true}) == RouteOutcome::Hold));
    CHECK((routeOutcome(RouteSource::EntitySelection, RouteGuards{.gizmoDragActive = true}) == RouteOutcome::Hold));
}

TEST_CASE("editor: all guards permissive APPLIES, for each of the three real sources (RT10)") {
    CHECK((routeOutcome(RouteSource::EntitySelection, RouteGuards{}) == RouteOutcome::Apply));
    CHECK((routeOutcome(RouteSource::MaterialAsset, RouteGuards{}) == RouteOutcome::Apply));
    CHECK((routeOutcome(RouteSource::ImportableAsset, RouteGuards{}) == RouteOutcome::Apply));
    // The DEFAULTS are the permissive reading -- which is what lets every case above name only the
    // one guard it is about. A default that meant "refuse" would make all of them vacuous.
    const RouteGuards defaults;
    CHECK(defaults.enabled);
    CHECK(defaults.sourceStillValid);
    CHECK(defaults.targetAvailable);
    CHECK_FALSE(defaults.explicitFocusThisFrame);
    CHECK_FALSE(defaults.textInputActive);
    CHECK_FALSE(defaults.dragPayloadLive);
    CHECK_FALSE(defaults.gizmoDragActive);
    CHECK_FALSE(defaults.popupOpen);
}

TEST_CASE("editor: a fresh ContextRouter is enabled, pending nothing, having latched nothing (RT11)") {
    const ContextRouter router;
    CHECK(router.enabled());  // TRUE is the shipping behaviour and therefore the default
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
}

TEST_CASE("editor: the entity baseline starts where Selection::revision starts, so tick 1 is silent (RT12)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 0, .selectionNonEmpty = true});  // == the baseline
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
    // ANTI-VACUITY: the very next revision DOES latch, so the silence above is about the baseline.
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    CHECK((router.pending() == RouteSource::EntitySelection));
}

TEST_CASE("editor: a revision bump with a non-empty selection latches EntitySelection (RT13)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    CHECK((router.pending() == RouteSource::EntitySelection));
    CHECK(router.latchCount() == 1U);
    CHECK(std::string_view(routedPanelId(router.pending())) == INSPECTOR_ID);
}

TEST_CASE("editor: a bump with an EMPTY selection advances the baseline and cancels an earlier route (RT14)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = false});  // clear(), or a pick
    CHECK((router.pending() == RouteSource::None));                                        // on empty space
    CHECK(router.latchCount() == 0U);
    // The BASELINE moved: re-observing revision 1 is not an act, even with a selection now...
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    CHECK((router.pending() == RouteSource::None));
    // ...and the NEXT revision latches.
    router.observe(RouteObservation{.selectionRevision = 2, .selectionNonEmpty = true});
    CHECK((router.pending() == RouteSource::EntitySelection));
    CHECK(router.latchCount() == 1U);
    // An EMPTY act made after a route was latched in an earlier tick REPLACES it: the thing to show is gone.
    router.observe(RouteObservation{.selectionRevision = 3, .selectionNonEmpty = false});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 1U);
}

TEST_CASE("editor: OFF latches nothing, and re-enabling resurrects NOTHING the user did while off (RT24)") {
    // While off, an observation is SEEN and FORGOTTEN: both baselines advance, only the latch is gated.
    // A baseline left stale would make the first observation after re-enabling see an act minutes old.
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    REQUIRE((router.pending() == RouteSource::EntitySelection));

    router.setEnabled(false);
    CHECK_FALSE(router.enabled());
    CHECK((router.pending() == RouteSource::None));  // OFF DROPS a pending route immediately
    const std::size_t latchesWhenDisabled = router.latchCount();

    // Real acts, performed while the preference is off: an entity act, a material act, an import act.
    router.observe(RouteObservation{.selectionRevision = 2, .selectionNonEmpty = true});
    router.observe(RouteObservation{.selectionRevision = 2,
                                    .selectionNonEmpty = true,
                                    .assetActs = 1,
                                    .assetSelection = "materials/brick.aeromat",
                                    .materialTarget = "materials/brick.aeromat"});
    router.observe(RouteObservation{.selectionRevision = 2,
                                    .selectionNonEmpty = true,
                                    .assetActs = 2,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = false});
    CHECK((router.pending() == RouteSource::None));
    CHECK_FALSE(router.awaitingVerdict());  // no wait is created while off
    CHECK(router.latchCount() == latchesWhenDisabled);

    router.setEnabled(true);
    CHECK(router.enabled());
    CHECK((router.pending() == RouteSource::None));  // nothing is resurrected by the switch itself
    CHECK(router.latchCount() == latchesWhenDisabled);

    // The model's verdict lands AFTER the re-enable, with both counters unchanged since: no act, no wait.
    const RouteObservation unchanged{.selectionRevision = 2,
                                     .selectionNonEmpty = true,
                                     .assetActs = 2,
                                     .assetSelection = "models/a.gltf",
                                     .importTarget = "models/a.gltf",
                                     .importSettled = true,
                                     .importClaimed = true};
    router.observe(unchanged);
    router.observe(unchanged);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == latchesWhenDisabled);

    SUBCASE("ANTI-VACUITY: a genuinely FRESH act after re-enabling does latch, on every arm") {
        router.observe(RouteObservation{.selectionRevision = 3, .selectionNonEmpty = true, .assetActs = 2});
        CHECK((router.pending() == RouteSource::EntitySelection));
        CHECK(router.latchCount() == latchesWhenDisabled + 1U);
        router.clearPending();

        router.observe(RouteObservation{.selectionRevision = 3,
                                        .selectionNonEmpty = true,
                                        .assetActs = 3,
                                        .assetSelection = "materials/stone.aeromat",
                                        .materialTarget = "materials/stone.aeromat"});
        CHECK((router.pending() == RouteSource::MaterialAsset));
        CHECK(router.latchCount() == latchesWhenDisabled + 2U);
        router.clearPending();

        router.observe(RouteObservation{.selectionRevision = 3,
                                        .selectionNonEmpty = true,
                                        .assetActs = 4,
                                        .assetSelection = "models/b.gltf",
                                        .importTarget = "models/b.gltf",
                                        .importSettled = true,
                                        .importClaimed = true});
        CHECK((router.pending() == RouteSource::ImportableAsset));
        CHECK(router.latchCount() == latchesWhenDisabled + 3U);
    }
}

TEST_CASE("editor: clearPending returns to None and leaves every baseline intact (RT25)") {
    ContextRouter router;
    const RouteObservation brick{
        .assetActs = 1, .assetSelection = "materials/brick.aeromat", .materialTarget = "materials/brick.aeromat"};
    router.observe(brick);
    REQUIRE((router.pending() == RouteSource::MaterialAsset));

    router.clearPending();
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.enabled());  // clearing a latch is not turning the feature off

    // The BASELINES survived: the same counters are not an act, so nothing re-latches next tick. This is
    // what keeps a raised panel from being raised again on every subsequent frame.
    router.observe(brick);
    CHECK((router.pending() == RouteSource::None));
    // ...and a real act still latches.
    router.observe(RouteObservation{
        .assetActs = 2, .assetSelection = "materials/stone.aeromat", .materialTarget = "materials/stone.aeromat"});
    CHECK((router.pending() == RouteSource::MaterialAsset));
}

TEST_CASE("editor: latchCount is a LIFETIME counter across clearPending and setEnabled (RT26)") {
    ContextRouter router;
    router.observe(RouteObservation{.assetActs = 1, .assetSelection = "a.aeromat", .materialTarget = "a.aeromat"});
    router.clearPending();
    router.observe(RouteObservation{.assetActs = 2, .assetSelection = "b.aeromat", .materialTarget = "b.aeromat"});
    router.clearPending();
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = true,
                                    .assetActs = 2,
                                    .assetSelection = "b.aeromat",
                                    .materialTarget = "b.aeromat"});
    CHECK(router.latchCount() == 3U);
    CHECK((router.pending() == RouteSource::EntitySelection));
    router.clearPending();
    CHECK(router.latchCount() == 3U);  // clearing the slot never rewinds the count
    router.setEnabled(false);
    router.setEnabled(true);
    CHECK(router.latchCount() == 3U);  // nor does the switch
}

TEST_CASE("editor: a re-click on the material already targeted latches MaterialAsset (task F.2.3, RT31)") {
    // The selection and the target are unchanged from the previous tick: only the ACT counter moved.
    ContextRouter router;
    const RouteObservation first{
        .assetActs = 1, .assetSelection = "materials/brick.aeromat", .materialTarget = "materials/brick.aeromat"};
    router.observe(first);
    CHECK((router.pending() == RouteSource::MaterialAsset));
    CHECK(std::string_view(routedPanelId(router.pending())) == MATERIAL_ID);
    router.clearPending();

    RouteObservation again = first;
    again.assetActs = 2;
    router.observe(again);
    CHECK((router.pending() == RouteSource::MaterialAsset));
    CHECK(router.latchCount() == 2U);
}

TEST_CASE("editor: the material target changing with no act latches nothing (task F.2.3, RT32)") {
    ContextRouter router;
    router.observe(RouteObservation{.materialTarget = "materials/brick.aeromat"});
    CHECK((router.pending() == RouteSource::None));
    router.observe(RouteObservation{
        .assetActs = 0, .assetSelection = "materials/stone.aeromat", .materialTarget = "materials/stone.aeromat"});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
    // ANTI-VACUITY: the same observation with the act counter moved does latch.
    router.observe(RouteObservation{
        .assetActs = 1, .assetSelection = "materials/stone.aeromat", .materialTarget = "materials/stone.aeromat"});
    CHECK((router.pending() == RouteSource::MaterialAsset));
}

TEST_CASE(
    "editor: an act on a settled, claimed import target latches at once; unclaimed latches nothing "
    "(task F.2.3, RT33)") {
    ContextRouter router;
    router.observe(RouteObservation{.assetActs = 1,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = true,
                                    .importClaimed = true});
    CHECK((router.pending() == RouteSource::ImportableAsset));
    CHECK(std::string_view(routedPanelId(router.pending())) == IMPORT_DETAILS_ID);
    CHECK_FALSE(router.awaitingVerdict());

    ContextRouter unclaimed;
    unclaimed.observe(RouteObservation{.assetActs = 1,
                                       .assetSelection = "textures/a.png",
                                       .importTarget = "textures/a.png",
                                       .importSettled = true,
                                       .importClaimed = false});
    CHECK((unclaimed.pending() == RouteSource::None));
    CHECK_FALSE(unclaimed.awaitingVerdict());
    CHECK(unclaimed.latchCount() == 0U);
}

TEST_CASE("editor: an act on an unsettled import target waits, latches once on the verdict (task F.2.3, RT34)") {
    ContextRouter router;
    const RouteObservation idle{.assetActs = 1,
                                .assetSelection = "models/a.blend",
                                .importTarget = "models/a.blend",
                                .importSettled = false,
                                .importClaimed = true};
    router.observe(idle);
    CHECK((router.pending() == RouteSource::None));  // the wait is NOT a Hold
    CHECK(router.awaitingVerdict());

    RouteObservation settled = idle;
    settled.importSettled = true;
    router.observe(settled);
    CHECK((router.pending() == RouteSource::ImportableAsset));
    CHECK(router.latchCount() == 1U);
    CHECK_FALSE(router.awaitingVerdict());
    router.clearPending();

    router.observe(settled);  // a further settled tick of the same path, no act
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 1U);
}

TEST_CASE("editor: a waiting act that settles unclaimed latches nothing and stops waiting (task F.2.3, RT35)") {
    ContextRouter router;
    RouteObservation tick{.assetActs = 1,
                          .assetSelection = "models/bad.gltf",
                          .importTarget = "models/bad.gltf",
                          .importSettled = false,
                          .importClaimed = true};
    router.observe(tick);
    REQUIRE(router.awaitingVerdict());

    tick.importSettled = true;
    tick.importClaimed = false;
    router.observe(tick);
    CHECK((router.pending() == RouteSource::None));
    CHECK_FALSE(router.awaitingVerdict());

    // A later CLAIMED observation of the same path with no act does not resurrect the wait.
    tick.importClaimed = true;
    router.observe(tick);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
}

TEST_CASE("editor: an act that routes nowhere cancels a route held from an earlier tick (task F.2.3, RT36)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    REQUIRE((router.pending() == RouteSource::EntitySelection));

    // A texture click: settled, unclaimed, not the material target.
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = true,
                                    .assetActs = 1,
                                    .assetSelection = "textures/a.png",
                                    .importTarget = "textures/a.png",
                                    .importSettled = true,
                                    .importClaimed = false});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 1U);
}

TEST_CASE(
    "editor: an entity act and an asset act in one observation route to the Inspector "
    "(task F.2.3, RT37)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = true,
                                    .assetActs = 1,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = false,
                                    .importClaimed = true});
    CHECK((router.pending() == RouteSource::EntitySelection));
    CHECK_FALSE(router.awaitingVerdict());
    // The verdict that follows raises nothing more.
    router.clearPending();
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = true,
                                    .assetActs = 1,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = true,
                                    .importClaimed = true});
    CHECK((router.pending() == RouteSource::None));
}

TEST_CASE("editor: a later asset act replaces an entity route pending from an earlier tick (task F.2.3, RT38)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    REQUIRE((router.pending() == RouteSource::EntitySelection));
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = true,
                                    .assetActs = 1,
                                    .assetSelection = "materials/brick.aeromat",
                                    .materialTarget = "materials/brick.aeromat"});
    CHECK((router.pending() == RouteSource::MaterialAsset));  // lower priority, but LATER
    CHECK(router.latchCount() == 2U);
}

TEST_CASE("editor: a later entity act replaces a waiting asset act (task F.2.3, RT39)") {
    ContextRouter router;
    RouteObservation tick{.assetActs = 1,
                          .assetSelection = "models/a.gltf",
                          .importTarget = "models/a.gltf",
                          .importSettled = false,
                          .importClaimed = true};
    router.observe(tick);
    REQUIRE(router.awaitingVerdict());

    // The entity act and the claimed verdict arrive in the same observation: the Inspector wins and the
    // wait is gone, so the verdict raises nothing.
    tick.selectionRevision = 1;
    tick.selectionNonEmpty = true;
    tick.importSettled = true;
    router.observe(tick);
    CHECK((router.pending() == RouteSource::EntitySelection));
    CHECK_FALSE(router.awaitingVerdict());
    router.clearPending();
    router.observe(tick);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 1U);
}

TEST_CASE("editor: a waiting act ends when the selection leaves its path with no act (task F.2.3, RT40)") {
    ContextRouter router;
    RouteObservation tick{.assetActs = 1,
                          .assetSelection = "models/a.gltf",
                          .importTarget = "models/a.gltf",
                          .importSettled = false,
                          .importClaimed = true};
    router.observe(tick);
    REQUIRE(router.awaitingVerdict());

    tick.assetSelection = "models/b.gltf";  // a rename carry, or a root change: no act
    router.observe(tick);
    CHECK_FALSE(router.awaitingVerdict());

    tick.assetSelection = "models/a.gltf";
    tick.importSettled = true;
    router.observe(tick);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
}

TEST_CASE(
    "editor: an asset act with an empty selection routes nowhere and clears a pending route "
    "(task F.2.3, RT41)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true});
    REQUIRE((router.pending() == RouteSource::EntitySelection));
    // "" equals an untargeted session's "": it must not read as a Material route.
    router.observe(RouteObservation{.selectionRevision = 1, .selectionNonEmpty = true, .assetActs = 1});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 1U);
    CHECK_FALSE(router.awaitingVerdict());
}

TEST_CASE("editor: an empty RouteObservation latches nothing; the types keep their shape (task F.2.3, RT42)") {
    static_assert(std::is_aggregate_v<RouteObservation>);
    static_assert(std::is_nothrow_move_constructible_v<ContextRouter>);
    static_assert(std::is_nothrow_move_assignable_v<ContextRouter>);
    ContextRouter router;
    router.observe(RouteObservation{});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
    CHECK_FALSE(router.awaitingVerdict());

    // A router that is waiting moves with its wait.
    router.observe(RouteObservation{.assetActs = 1,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = false,
                                    .importClaimed = true});
    REQUIRE(router.awaitingVerdict());
    ContextRouter moved = std::move(router);
    CHECK(moved.awaitingVerdict());
    ContextRouter assigned;
    assigned = std::move(moved);
    CHECK(assigned.awaitingVerdict());
}

TEST_CASE("editor: an empty entity act does not cancel an asset act of the same tick (task F.2.3, RT43)") {
    ContextRouter router;
    router.observe(RouteObservation{.selectionRevision = 1,
                                    .selectionNonEmpty = false,
                                    .assetActs = 1,
                                    .assetSelection = "models/a.gltf",
                                    .importTarget = "models/a.gltf",
                                    .importSettled = false,
                                    .importClaimed = true});
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.awaitingVerdict());
}

TEST_CASE("editor: turning routing OFF ends a waiting act, so ON again resolves nothing (task F.2.3, RT45)") {
    ContextRouter router;
    const RouteObservation unsettled{.assetActs = 1,
                                     .assetSelection = "models/a.gltf",
                                     .importTarget = "models/a.gltf",
                                     .importSettled = false,
                                     .importClaimed = true};
    router.observe(unsettled);
    REQUIRE(router.awaitingVerdict());  // the wait exists BEFORE the switch goes off

    router.setEnabled(false);
    CHECK_FALSE(router.awaitingVerdict());
    router.setEnabled(true);
    CHECK_FALSE(router.awaitingVerdict());

    // The session settles claimed on the very path the act named, with no new act: a wait that survived the
    // switch would fire a raise for a click made before it went off.
    RouteObservation settled = unsettled;
    settled.importSettled = true;
    router.observe(settled);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
}

TEST_CASE("editor: a waiting act ignores a verdict the import session gives for another path (task F.2.3, RT46)") {
    ContextRouter router;
    RouteObservation tick{.assetActs = 1,
                          .assetSelection = "models/a.gltf",
                          .importTarget = "models/a.gltf",
                          .importSettled = false,
                          .importClaimed = true};
    router.observe(tick);
    REQUIRE(router.awaitingVerdict());

    // The selection still names a.gltf, but the settled verdict is about b.gltf: it says nothing of a.gltf.
    tick.importTarget = "models/b.gltf";
    tick.importSettled = true;
    router.observe(tick);
    CHECK((router.pending() == RouteSource::None));
    CHECK(router.latchCount() == 0U);
    CHECK(router.awaitingVerdict());  // still waiting for a.gltf's own verdict

    tick.importTarget = "models/a.gltf";  // now the verdict is a.gltf's
    router.observe(tick);
    CHECK((router.pending() == RouteSource::ImportableAsset));
    CHECK(router.latchCount() == 1U);
    CHECK_FALSE(router.awaitingVerdict());
}

TEST_CASE(
    "editor: the asset baseline starts at 0, so a first tick over a selected asset is silent (task F.2.3, RT47)") {
    // A project that opens with the browser already naming an asset (nothing clicked yet: act count 0) must not
    // raise a panel. RT12 pins the entity baseline; this pins the asset one, on each of its two routes.
    ContextRouter material;
    material.observe(RouteObservation{.assetActs = 0, .assetSelection = "a.aeromat", .materialTarget = "a.aeromat"});
    CHECK((material.pending() == RouteSource::None));
    CHECK(material.latchCount() == 0U);

    ContextRouter model;
    model.observe(RouteObservation{.assetActs = 0,
                                   .assetSelection = "models/a.gltf",
                                   .importTarget = "models/a.gltf",
                                   .importSettled = false,
                                   .importClaimed = true});
    CHECK_FALSE(model.awaitingVerdict());

    // ...and the first real act is then seen as one.
    material.observe(RouteObservation{.assetActs = 1, .assetSelection = "a.aeromat", .materialTarget = "a.aeromat"});
    CHECK((material.pending() == RouteSource::MaterialAsset));
}

TEST_CASE("editor: the routing types' shape, priority values and noexcept contract (RT27)") {
    // THE VALUE PIN. RouteSource's numeric order IS its priority, so an enumerator reordered for
    // "readability" is a behaviour change, and this is where it stops.
    static_assert(std::is_same_v<std::underlying_type_t<RouteSource>, std::uint8_t>);
    static_assert(std::is_same_v<std::underlying_type_t<RouteOutcome>, std::uint8_t>);
    static_assert(static_cast<std::uint8_t>(RouteSource::None) == 0U);
    static_assert(static_cast<std::uint8_t>(RouteSource::ImportableAsset) == 1U);
    static_assert(static_cast<std::uint8_t>(RouteSource::MaterialAsset) == 2U);
    static_assert(static_cast<std::uint8_t>(RouteSource::EntitySelection) == 3U);
    static_assert(static_cast<std::uint8_t>(RouteOutcome::Drop) == 0U);
    static_assert(static_cast<std::uint8_t>(RouteOutcome::Hold) == 1U);
    static_assert(static_cast<std::uint8_t>(RouteOutcome::Apply) == 2U);
    // The ORDER stated as the relation the router relies on, not just as four constants.
    static_assert(static_cast<std::uint8_t>(RouteSource::None) <
                  static_cast<std::uint8_t>(RouteSource::ImportableAsset));
    static_assert(static_cast<std::uint8_t>(RouteSource::ImportableAsset) <
                  static_cast<std::uint8_t>(RouteSource::MaterialAsset));
    static_assert(static_cast<std::uint8_t>(RouteSource::MaterialAsset) <
                  static_cast<std::uint8_t>(RouteSource::EntitySelection));

    static_assert(noexcept(routeOutcome(RouteSource::None, RouteGuards{})));
    static_assert(std::is_nothrow_move_constructible_v<ContextRouter>);
    static_assert(std::is_nothrow_move_assignable_v<ContextRouter>);
    static_assert(std::is_default_constructible_v<ContextRouter>);
    const ContextRouter router;
    static_assert(noexcept(router.enabled()));
    static_assert(noexcept(router.pending()));
    static_assert(noexcept(router.latchCount()));

    // A MOVED router carries its baselines and its count with it -- EditorApp is movable and
    // create() returns an optional, so this is the shape the app's own move relies on.
    ContextRouter source;
    source.observe(RouteObservation{.assetActs = 1, .assetSelection = "a.aeromat", .materialTarget = "a.aeromat"});
    const ContextRouter moved = std::move(source);
    CHECK(moved.latchCount() == 1U);
    CHECK((moved.pending() == RouteSource::MaterialAsset));
}

TEST_CASE("editor: routeRaise, each arm from the smallest facts that reach it (RT28)") {
    CHECK((routeRaise(RouteRaiseFacts{.windowExists = false}) == RouteRaise::Nothing));
    CHECK((routeRaise(RouteRaiseFacts{.docked = false}) == RouteRaise::DisplayFront));
    CHECK((routeRaise(RouteRaiseFacts{.soleWindowInNode = true}) == RouteRaise::Nothing));
    CHECK((routeRaise(RouteRaiseFacts{.keyboardInSiblingTab = true}) == RouteRaise::FocusWindow));
    CHECK((routeRaise(RouteRaiseFacts{}) == RouteRaise::SelectTab));  // THE automatic path
    CHECK((routeRaise(RouteRaiseFacts{.tabQueueable = false}) == RouteRaise::FocusWindow));
}

TEST_CASE("editor: routeRaise, every earlier row beats every later one (RT29)") {
    // Each row sets EVERY later fact to the value that would win on its own, so a reordered chain answers
    // differently. Written as hand-picked rows -- an exhaustive loop against an oracle would restate the
    // chain and falsify nothing (E.3.2's RT24 lesson).
    // Named locals rather than inline braced lists: the wide rows would otherwise sit on a ~120-column
    // wrap, where the Homebrew and Ubuntu clang-format builds disagree.
    const RouteRaiseFacts missingRow{.windowExists = false,
                                     .docked = false,
                                     .soleWindowInNode = true,
                                     .keyboardInSiblingTab = true,
                                     .tabQueueable = false};
    CHECK((routeRaise(missingRow) == RouteRaise::Nothing));
    const RouteRaiseFacts floatingRow{
        .docked = false, .soleWindowInNode = true, .keyboardInSiblingTab = true, .tabQueueable = false};
    CHECK((routeRaise(floatingRow) == RouteRaise::DisplayFront));
    const RouteRaiseFacts soleRow{.soleWindowInNode = true, .keyboardInSiblingTab = true, .tabQueueable = false};
    CHECK((routeRaise(soleRow) == RouteRaise::Nothing));
    // THE FLICKER ROW: a queueable tab must NOT win while the keyboard is in a sibling tab, or
    // imgui.cpp:19611-19613 flips the node back to that sibling on the very next frame.
    CHECK((routeRaise({.keyboardInSiblingTab = true, .tabQueueable = true}) == RouteRaise::FocusWindow));
    CHECK((routeRaise({.tabQueueable = true}) == RouteRaise::SelectTab));
}

TEST_CASE("editor: RouteRaise's shape, and RouteRaiseFacts' defaults describe the common case (RT30)") {
    static_assert(std::is_same_v<std::underlying_type_t<RouteRaise>, std::uint8_t>);
    static_assert(noexcept(routeRaise(RouteRaiseFacts{})));
    const RouteRaiseFacts facts{};
    CHECK(facts.windowExists);  // spelled one by one: a default flipped "for symmetry" changes what a
    CHECK(facts.docked);        // partially-filled aggregate in RT28 means, and this is where it stops
    CHECK_FALSE(facts.soleWindowInNode);
    CHECK_FALSE(facts.keyboardInSiblingTab);
    CHECK(facts.tabQueueable);
}

namespace {

// A span over [minX, maxX] in a visible range of [0, 100], found.
DockTabSpan spanAt(float minX, float maxX) {
    return {.found = true, .tabMinX = minX, .tabMaxX = maxX, .visibleMinX = 0.0F, .visibleMaxX = 100.0F};
}

}  // namespace

TEST_CASE("editor: dockTabView reads ImGui's own clip rule, edge-aligned is in view (task F.2.3, RT44)") {
    static_assert(std::is_same_v<std::underlying_type_t<DockTabView>, std::uint8_t>);
    static_assert(noexcept(dockTabView(DockTabSpan{})));
    static_assert(static_cast<int>(DockTabView::Missing) == 0);

    // The tab, its bar and its window must all exist: anything else is Missing, whatever the numbers say.
    CHECK((dockTabView(DockTabSpan{}) == DockTabView::Missing));
    DockTabSpan notFound = spanAt(10.0F, 20.0F);
    notFound.found = false;
    CHECK((dockTabView(notFound) == DockTabView::Missing));

    // A tab exactly at both edges is IN view: ImGui clips on `<` and `>`, never `<=` and `>=`.
    CHECK((dockTabView(spanAt(0.0F, 100.0F)) == DockTabView::InView));
    CHECK((dockTabView(spanAt(40.0F, 60.0F)) == DockTabView::InView));

    // 0.5 past either edge is clipped.
    CHECK((dockTabView(spanAt(-0.5F, 50.0F)) == DockTabView::Clipped));
    CHECK((dockTabView(spanAt(50.0F, 100.5F)) == DockTabView::Clipped));

    // A tab wider than the visible span is clipped at both edges at once.
    CHECK((dockTabView(spanAt(-10.0F, 110.0F)) == DockTabView::Clipped));
}
