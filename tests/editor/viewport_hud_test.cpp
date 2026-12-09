// tests/editor/viewport_hud_test.cpp -- task E.6.3 (D9): the Viewport HUD model, VO1-VO14, VO23. A TU of
// aero_editor_shell_test. Tier 0, every configuration, no #if. Metrics are RESTATED: inset 14, gap 8, stats 209 wide
// and 129 high at six rows (110 at five).
#include <aero/editor/editor_glyphs.hpp>
#include <aero/editor/view_axis_gizmo.hpp>
#include <aero/editor/viewport_hud.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <ostream>  // the 0.4.1 MSVC trap
#include <string>
#include <string_view>
#include <vector>

namespace {

namespace ed = engine::editor;
using engine::Vec2;

constexpr Vec2 IMAGE_MIN{37.0F, 91.0F};
constexpr Vec2 IMAGE_MAX{837.0F, 691.0F};  // 800 x 600

[[nodiscard]] ed::ViewportHudInputs inputs() {
    ed::ViewportHudInputs in;
    in.statsContentSize = Vec2{180.0F, 0.0F};
    in.hintSizes = {Vec2{112.0F, 24.0F}, Vec2{80.0F, 24.0F}};
    in.flyChipSize = Vec2{90.0F, 24.0F};
    in.statsVisible = true;
    in.flying = false;
    in.viewAxisVisible = true;
    in.statsRows = 6;
    return in;
}

[[nodiscard]] Vec2 imageMaxOf(float width, float height) { return Vec2{IMAGE_MIN.x + width, IMAGE_MIN.y + height}; }

[[nodiscard]] bool overlap(const ed::HudRect& a, const ed::HudRect& b) {
    return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}

}  // namespace

TEST_CASE("viewport hud: an 800 x 600 image -- stats and hints in their corners, 14 in (task E.6.3, VO1)") {
    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, inputs(), 1.0F);
    REQUIRE(l.stats.shown);
    REQUIRE(l.hints[0].shown);
    REQUIRE(l.hints[1].shown);
    CHECK(l.stats.max.x == 837.0F - 14.0F);  // top-right, 14 in
    CHECK(l.stats.min.y == 91.0F + 14.0F);
    CHECK(l.stats.max.x - l.stats.min.x == 209.0F);  // the content (180) is narrower: the card's own width
    CHECK(l.stats.max.y - l.stats.min.y == 129.0F);  // six rows: 2 x 10 + 5 x 19 + 14
    CHECK(l.hints[0].min.x == 51.0F);                // bottom-left, 14 in
    CHECK(l.hints[0].max.y == 691.0F - 14.0F);
    CHECK(l.hints[1].min.x == l.hints[0].max.x + 8.0F);  // hudGap apart
    CHECK(l.hints[1].max.y == l.hints[0].max.y);
    CHECK_FALSE(l.flyChip.shown);
}

TEST_CASE("viewport hud: flying swaps the hints for the fly chip; Stats off hides the card (task E.6.3, VO2)") {
    ed::ViewportHudInputs in = inputs();
    in.flying = true;
    const ed::ViewportHudLayout flying = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK(flying.flyChip.shown);
    CHECK_FALSE(flying.hints[0].shown);
    CHECK_FALSE(flying.hints[1].shown);
    CHECK(flying.flyChip.min.x == 51.0F);
    CHECK(flying.flyChip.max.y == 677.0F);
    in.flying = false;
    in.statsVisible = false;
    const ed::ViewportHudLayout quiet = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK_FALSE(quiet.stats.shown);
    CHECK(quiet.hints[0].shown);
}

TEST_CASE("viewport hud: shrinking drops the stats, then the hints; no overlap (task E.6.3, VO3)") {
    // The stats card is dropped first, the hints next, and the camera inset -- placed first -- is dropped last.
    ed::ViewportHudInputs in = inputs();
    for (const bool withInset : {false, true}) {
        CAPTURE(withInset);
        if (withInset) {
            in.cameraPreview = true;
            in.cameraPreviewAspect = 2.0F;
        }
        int statsGoneAt = -1;
        int hintsGoneAt = -1;
        int insetGoneAt = -1;
        for (int side = 800; side >= 0; side -= 2) {
            CAPTURE(side);
            const auto w = static_cast<float>(side);  // auto: a bare cast (modernize-use-auto)
            const float h = 0.75F * w;
            const Vec2 max = imageMaxOf(w, h);
            const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, max, in, 1.0F);
            Vec2 axisMin{};
            Vec2 axisMax{};
            // The view-axis CIRCLE's box (the code-review round): the circle reaches five past viewAxisRect and
            // draws last.
            ed::viewAxisCircleRect(IMAGE_MIN, Vec2{w, h}, 1.0F, axisMin, axisMax);
            const ed::HudRect axis{axisMin, axisMax, axisMax.x > axisMin.x};
            const std::array<const ed::HudRect*, 4> kept{&l.cameraPreview, &l.stats, &l.hints[0], &l.hints[1]};
            for (std::size_t i = 0; i < kept.size(); ++i) {
                if (!kept[i]->shown) {
                    continue;
                }
                CHECK(kept[i]->min.x >= IMAGE_MIN.x + 14.0F);  // inside the inset image
                CHECK(kept[i]->max.y <= max.y - 14.0F + 1e-3F);
                if (axis.shown) {
                    CHECK_FALSE(overlap(*kept[i], axis));  // never under the view-axis widget's circle
                }
                for (std::size_t j = i + 1; j < kept.size(); ++j) {
                    if (kept[j]->shown) {
                        CHECK_FALSE(overlap(*kept[i], *kept[j]));  // never over another kept rect
                    }
                }
            }
            if (statsGoneAt < 0 && !l.stats.shown) {
                statsGoneAt = side;
            }
            if (hintsGoneAt < 0 && !l.hints[0].shown && !l.hints[1].shown) {
                hintsGoneAt = side;
            }
            if (insetGoneAt < 0 && withInset && !l.cameraPreview.shown) {
                insetGoneAt = side;
            }
        }
        REQUIRE(statsGoneAt > 0);  // ANTI-VACUITY: every rect really dropped somewhere in the sweep
        REQUIRE(hintsGoneAt > 0);
        if (withInset) {
            // The inset is placed first, so the hints and the card yield to it (and either may go before the other)
            // and it is the last of the three to be dropped.
            REQUIRE(insetGoneAt >= 0);
            CHECK(statsGoneAt > insetGoneAt);
            CHECK(hintsGoneAt > insetGoneAt);
        } else {
            CHECK(statsGoneAt > hintsGoneAt);  // the stats card first (at the widest image), the hints next
        }
    }
}

TEST_CASE("viewport hud: scale 2 doubles every inset and gap; a bad scale is 1 (task E.6.3, VO4)") {
    const ed::ViewportHudInputs one = inputs();
    ed::ViewportHudInputs two = inputs();
    two.statsContentSize = Vec2{360.0F, 0.0F};
    two.hintSizes = {Vec2{224.0F, 48.0F}, Vec2{160.0F, 48.0F}};
    const Vec2 origin{0.0F, 0.0F};
    const ed::ViewportHudLayout a = ed::viewportHudLayout(origin, Vec2{800.0F, 600.0F}, one, 1.0F);
    const ed::ViewportHudLayout b = ed::viewportHudLayout(origin, Vec2{1600.0F, 1200.0F}, two, 2.0F);
    REQUIRE(a.stats.shown);
    REQUIRE(b.stats.shown);
    REQUIRE(a.hints[0].shown);
    REQUIRE(b.hints[0].shown);
    CHECK((b.hints[0].min == Vec2{2.0F * a.hints[0].min.x, 2.0F * a.hints[0].min.y}));  // 14 -> 28
    CHECK(b.stats.min.x == 2.0F * a.stats.min.x);                                       // 209 -> 418 wide, 14 -> 28 in
    CHECK(b.stats.max.y == 2.0F * a.stats.max.y);                                       // 129 -> 258 high
    CHECK(b.hints[1].min.x - b.hints[0].max.x == 2.0F * (a.hints[1].min.x - a.hints[0].max.x));  // 8 -> 16
    for (const float bad : {std::numeric_limits<float>::quiet_NaN(), 0.0F, -1.0F}) {
        CAPTURE(bad);
        CHECK((ed::viewportHudLayout(origin, Vec2{800.0F, 600.0F}, one, bad) == a));
    }
}

TEST_CASE("viewport hud: hudOwnsPoint -- shown rects, half-open, NaN owned by nothing (task E.6.3, VO5)") {
    ed::ViewportHudInputs in = inputs();
    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    for (const ed::HudRect* r : {&l.stats, &l.hints[0], &l.hints[1]}) {
        REQUIRE(r->shown);
        CHECK(ed::hudOwnsPoint(l, Vec2{(r->min.x + r->max.x) * 0.5F, (r->min.y + r->max.y) * 0.5F}));
        CHECK(ed::hudOwnsPoint(l, r->min));        // min included
        CHECK_FALSE(ed::hudOwnsPoint(l, r->max));  // max excluded
    }
    in.statsVisible = false;
    const ed::ViewportHudLayout hidden = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    REQUIRE_FALSE(hidden.stats.shown);
    const Vec2 statsCentre{(hidden.stats.min.x + hidden.stats.max.x) * 0.5F,
                           (hidden.stats.min.y + hidden.stats.max.y) * 0.5F};
    CHECK_FALSE(ed::hudOwnsPoint(hidden, statsCentre));  // a HIDDEN rect owns nothing (its geometry is kept)
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(ed::hudOwnsPoint(l, Vec2{nan, nan}));
    CHECK_FALSE(ed::hudOwnsPoint(l, Vec2{l.stats.min.x + 1.0F, nan}));
}

TEST_CASE("viewport hud: the draw-call sum, saturating at SIZE_MAX (task E.6.3, VO6)") {
    const ed::ViewportDrawCounts counts{
        .forward = 5, .shadow = 4, .selectionMask = 1, .debug = 3, .sky = 1, .resolve = 1, .composite = 1};
    CHECK(ed::viewportDrawCalls(counts) == 16U);
    ed::ViewportDrawCounts poisoned = counts;
    poisoned.shadow = std::numeric_limits<std::size_t>::max();
    CHECK(ed::viewportDrawCalls(poisoned) == std::numeric_limits<std::size_t>::max());  // never wraps to small
    CHECK(ed::viewportDrawCalls(ed::ViewportDrawCounts{}) == 0U);
}

TEST_CASE("viewport hud: abbreviateCount, every literal of the contract (task E.6.3, VO7)") {
    struct Row {
        std::uint64_t value;
        std::string_view text;
    };
    std::string out = "stale";
    for (const Row& row :
         {Row{0U, "0"}, Row{999U, "999"}, Row{9999U, "9999"}, Row{10000U, "10 k"}, Row{184000U, "184 k"},
          Row{999499U, "999 k"}, Row{999500U, "999 k"}, Row{999999U, "999 k"}, Row{1000000U, "1.0 M"},
          Row{1200000U, "1.2 M"}, Row{9999999U, "9.9 M"}, Row{999950000U, "999 M"}, Row{999999999U, "999 M"},
          Row{1000000000U, "1.0 G"}, Row{std::numeric_limits<std::uint64_t>::max(), "18446744073 G"}}) {
        CAPTURE(row.value);
        ed::abbreviateCount(row.value, out);
        CHECK(out == row.text);
    }
}

TEST_CASE("viewport hud: the fly-speed text, and a non-finite speed (task E.6.3, VO9)") {
    std::string out;
    ed::flySpeedText(4.0F, out);
    CHECK(out == "fly 4.0 u/s");
    ed::flySpeedText(12.5F, out);
    CHECK(out == "fly 12.5 u/s");
    ed::flySpeedText(std::numeric_limits<float>::infinity(), out);
    CHECK(out == "fly -- u/s");
}

TEST_CASE("viewport hud: the six stats rows, in order, with their values (task E.6.3, VO10)") {
    std::vector<ed::ViewportStatsRow> rows{{"stale", "x"}};
    const ed::FrameTimeReadout unpublished{};
    ed::viewportStatsRows(unpublished, 16U, 184000U, 4U, 1280U, 720U, rows);
    REQUIRE(rows.size() == ed::VIEWPORT_STATS_ROW_COUNT);
    CHECK(rows[0].label == "Frame");
    CHECK(rows[0].value == "-- ms");  // frameReadoutText's ms half before publication
    CHECK(rows[1].label == "Draw calls");
    CHECK(rows[1].value == "16");
    CHECK(rows[2].label == "Triangles");
    CHECK(rows[2].value == "184 k");
    CHECK(rows[3].label == "Entities");
    CHECK(rows[3].value == "4");
    CHECK(rows[4].label == "GPU");
    CHECK(rows[4].value == AERO_GLYPH_EM_DASH);
    CHECK(rows[5].label == "Extent");
    CHECK(rows[5].value == "1280 " AERO_GLYPH_MULTIPLY " 720");
    ed::FrameTimeReadout published;
    published.add(0.6F);  // one delta longer than the window publishes at once (status_bar.hpp)
    REQUIRE(published.published());
    ed::viewportStatsRows(published, 0U, 0U, 0U, 1U, 1U, rows);
    CHECK(rows[0].value == "600.0 ms");
}

TEST_CASE("viewport hud: the hint and tooltip constants, restated, 7-bit (task E.6.3, VO11)") {
    CHECK(ed::HINT_FLY == "RMB + WASD to fly");
    CHECK(ed::HINT_FRAME == "F to frame");
    CHECK(ed::GPU_TIME_UNAVAILABLE_TOOLTIP == "GPU time is not measured: SDL_GPU exposes no timestamp queries");
    CHECK(ed::STATS_STALENESS_TOOLTIP == "Counted on the previous frame");
    for (const std::string_view text :
         {ed::HINT_FLY, ed::HINT_FRAME, ed::GPU_TIME_UNAVAILABLE_TOOLTIP, ed::STATS_STALENESS_TOOLTIP}) {
        for (const char c : text) {
            CHECK(static_cast<unsigned char>(c) < 0x80U);  // GL6's rule: an editor literal stays 7-bit
        }
    }
}

TEST_CASE("viewport hud: a default record is vacuous -- the guard every GPU case refuses (task E.6.3, VO12)") {
    const ed::ViewportHudRecord r{};
    CHECK(r.framesRecorded == 0U);
    CHECK_FALSE(r.layout.stats.shown);
    CHECK_FALSE(r.layout.hints[0].shown);
    CHECK_FALSE(r.layout.flyChip.shown);
    CHECK(r.statsRows.empty());
    CHECK(r.hintTexts.empty());
    CHECK((r.drawCounts == ed::ViewportDrawCounts{}));
    CHECK(r.viewAxisCircleRadius == 0.0F);
    ed::ViewportHudRecord opened;
    opened.layout.stats.shown = true;
    opened.statsRows.push_back(ed::ViewportStatsRow{"Frame", "1 ms"});
    // The panel only APPENDS a hint, so a missing clear grows the list by every hint drawn, every frame, with every GPU
    // case green (the code-review round's finding 13: no GPU case reads it).
    opened.hintTexts.emplace_back("x");
    opened.viewAxisCornerMin = Vec2{1.0F, 2.0F};
    opened.viewAxisCornerMax = Vec2{3.0F, 4.0F};
    opened.viewAxisCircleCenter = Vec2{2.0F, 3.0F};
    opened.viewAxisCircleRadius = 43.0F;  // a frame the widget drew, before one it does not
    ed::beginViewportHudRecordFrame(opened);
    CHECK(opened.framesRecorded == 1U);
    CHECK_FALSE(opened.layout.stats.shown);
    CHECK(opened.statsRows.empty());
    CHECK(opened.hintTexts.empty());
    CHECK(opened.viewAxisCornerMin == Vec2{});
    CHECK(opened.viewAxisCornerMax == Vec2{});
    CHECK(opened.viewAxisCircleCenter == Vec2{});
    CHECK(opened.viewAxisCircleRadius == 0.0F);  // so I329's anti-vacuity read is THIS frame's
}

TEST_CASE("viewport hud: the stats card is sized by the layout, never by its values (task E.6.3, VO13)") {
    ed::ViewportHudInputs in = inputs();
    in.statsContentSize = Vec2{150.0F, 0.0F};  // "9.9 ms" / "9999"
    const float narrowMin = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F).stats.min.x;
    in.statsContentSize = Vec2{171.0F, 0.0F};  // "10.1 ms" / "10 k"
    const ed::ViewportHudLayout wider = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK(wider.stats.min.x == narrowMin);  // IDENTICAL: the card never moves while its values fit 209
    CHECK(wider.stats.max.x - wider.stats.min.x == 209.0F);
    in.statsContentSize = Vec2{240.0F, 0.0F};  // an unexpectedly wide value: the content wins
    const ed::ViewportHudLayout widest = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK(widest.stats.max.x - widest.stats.min.x == 240.0F);
    in.statsContentSize = Vec2{150.0F, 0.0F};
    in.statsRows = 5;
    const ed::ViewportHudLayout five = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK(five.stats.max.y - five.stats.min.y == 110.0F);  // the mock's card: 2 x 10 + 4 x 19 + 14
    in.statsRows = 6;
    const ed::ViewportHudLayout six = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, in, 1.0F);
    CHECK(six.stats.max.y - six.stats.min.y == 129.0F);  // a whole-pitch-per-row card reads 134 -- red
    ed::ViewportHudInputs doubled = in;
    doubled.statsContentSize = Vec2{300.0F, 0.0F};
    const ed::ViewportHudLayout big = ed::viewportHudLayout(Vec2{0.0F, 0.0F}, Vec2{1600.0F, 1200.0F}, doubled, 2.0F);
    REQUIRE(big.stats.shown);
    CHECK(big.stats.max.y - big.stats.min.y == 258.0F);  // exactly doubled at 2
    CHECK(big.stats.max.x - big.stats.min.x == 418.0F);
}

TEST_CASE("viewport hud: the HUD keeps off the view-axis CIRCLE's box (task E.6.3, VO14)") {
    // The divider circle (viewAxisCircleRadius, 43 at 1) reaches five past viewAxisRect at the middle of each side and
    // is drawn LAST, over the HUD. At scale 1 the six-row card's bottom sits 14 + 129 = 143 below the image's top and
    // the circle's top 23 + 38 + 43 = 104 above its bottom, inside the card's x range: the card must go below a
    // 247-point image. The half-extent rect (99 above the bottom) kept it down to 242, and the arc crossed it.
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    // 1. The box: viewAxisRect grown by the gap on every side, which IS centre +- the radius (exact at 1 and 2).
    for (const float s : {1.0F, 2.0F}) {
        CAPTURE(s);
        const Vec2 size{900.0F * s, 600.0F * s};
        Vec2 rectMin{};
        Vec2 rectMax{};
        Vec2 boxMin{};
        Vec2 boxMax{};
        ed::viewAxisRect(IMAGE_MIN, size, s, rectMin, rectMax);
        ed::viewAxisCircleRect(IMAGE_MIN, size, s, boxMin, boxMax);
        REQUIRE(rectMax.x > rectMin.x);  // ANTI-VACUITY: the widget is visible at this size
        const float gap = 5.0F * s;      // viewAxisCircleGap, restated
        CHECK((boxMin == Vec2{rectMin.x - gap, rectMin.y - gap}));
        CHECK((boxMax == Vec2{rectMax.x + gap, rectMax.y + gap}));
        const Vec2 centre{(rectMin.x + rectMax.x) * 0.5F, (rectMin.y + rectMax.y) * 0.5F};
        const float radius = ed::viewAxisCircleRadius(s);
        CHECK((boxMin == Vec2{centre.x - radius, centre.y - radius}));
        CHECK((boxMax == Vec2{centre.x + radius, centre.y + radius}));
    }

    // 2. DEGENERATE exactly when viewAxisRect is: too small, non-finite, or a bad scale -- the widget draws nothing
    // there (viewAxisRect's own rule, not US11's "a bad scale is 1"), so its circle owns nothing either.
    struct Hidden {
        Vec2 origin;
        Vec2 size;
        float scale;
    };
    const Vec2 full{900.0F, 600.0F};
    const std::initializer_list<Hidden> hiddenRows{
        Hidden{IMAGE_MIN, Vec2{139.0F, 600.0F}, 1.0F},  // under VIEW_AXIS_MIN_IMAGE_POINTS wide
        Hidden{IMAGE_MIN, Vec2{900.0F, 139.0F}, 1.0F},  // ...and tall
        Hidden{Vec2{nan, 0.0F}, full, 1.0F},
        Hidden{IMAGE_MIN, Vec2{inf, 600.0F}, 1.0F},
        Hidden{IMAGE_MIN, full, nan},
        Hidden{IMAGE_MIN, full, 0.0F},
        Hidden{IMAGE_MIN, full, -1.0F},
        Hidden{IMAGE_MIN, full, inf},
    };
    for (const Hidden& row : hiddenRows) {
        CAPTURE(row.size.x);
        CAPTURE(row.scale);
        Vec2 boxMin{1.0F, 1.0F};  // stale values the call must overwrite
        Vec2 boxMax{2.0F, 2.0F};
        ed::viewAxisCircleRect(row.origin, row.size, row.scale, boxMin, boxMax);
        CHECK((boxMin == Vec2{}));
        CHECK((boxMax == Vec2{}));
    }

    // 3. The keep test at scale 1, 900 wide, across the band. Nothing but the widget can drop the card at these
    // heights (the anti-vacuity REQUIRE: with the widget hidden it is shown), and the half-extent rect clears it from
    // 242 -- so a keep test on that rect shows the card under the arc at 242..246, and 244 and 248 sit either side.
    const ed::ViewportHudInputs in = inputs();
    ed::ViewportHudInputs noWidget = in;
    noWidget.viewAxisVisible = false;
    for (int h = 240; h <= 250; ++h) {
        CAPTURE(h);
        const auto height = static_cast<float>(h);  // auto: a bare cast (modernize-use-auto)
        const Vec2 max = imageMaxOf(900.0F, height);
        REQUIRE(ed::viewportHudLayout(IMAGE_MIN, max, noWidget, 1.0F).stats.shown);
        Vec2 rectMin{};
        Vec2 rectMax{};
        ed::viewAxisRect(IMAGE_MIN, Vec2{900.0F, height}, 1.0F, rectMin, rectMax);
        REQUIRE(rectMax.x > rectMin.x);  // the widget is visible
        const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, max, in, 1.0F);
        CHECK(l.stats.shown == (h >= 247));
        if (h >= 242) {
            CHECK(l.stats.max.y <= rectMin.y);  // clear of the half-extent rect: only the circle drops it
        }
    }

    // 4. Scale 2 doubles the band: the card goes below a 494-point image.
    ed::ViewportHudInputs two = in;
    two.statsContentSize = Vec2{360.0F, 0.0F};
    two.hintSizes = {Vec2{224.0F, 48.0F}, Vec2{160.0F, 48.0F}};
    ed::ViewportHudInputs twoNoWidget = two;
    twoNoWidget.viewAxisVisible = false;
    REQUIRE(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(1800.0F, 492.0F), twoNoWidget, 2.0F).stats.shown);
    CHECK_FALSE(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(1800.0F, 492.0F), two, 2.0F).stats.shown);
    CHECK(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(1800.0F, 494.0F), two, 2.0F).stats.shown);
}

TEST_CASE("viewport hud: the record's painted widget lines are zeroed on every frame it opens (task F.1.4, VO15)") {
    const ed::ViewportHudRecord fresh{};
    CHECK(fresh.viewAxisPainted.count == 0U);
    CHECK(fresh.viewAxisLineCount == 0U);
    CHECK((fresh.viewAxisPainted == ed::ViewAxisPaintOrder{}));

    // A frame the widget drew -- two ball steps and one line step -- before a frame it does not (the toggle off, an
    // image too small): the last frame's lines must not survive into it.
    ed::ViewportHudRecord drawn;
    drawn.viewAxisPainted.steps[0] = ed::ViewAxisPaintStep{.ball = 3, .line = false};
    drawn.viewAxisPainted.steps[1] = ed::ViewAxisPaintStep{.ball = 0, .line = true};
    drawn.viewAxisPainted.steps[2] = ed::ViewAxisPaintStep{.ball = 0, .line = false};
    drawn.viewAxisPainted.count = 3U;
    drawn.viewAxisLines[0] = ed::ViewAxisLine{.startPoints = Vec2{1.0F, 2.0F},
                                              .endPoints = Vec2{3.0F, 4.0F},
                                              .thicknessPoints = 2.0F,
                                              .alpha = 1.0F,
                                              .drawn = true};
    drawn.viewAxisLineCount = 1U;
    ed::beginViewportHudRecordFrame(drawn);
    CHECK(drawn.viewAxisPainted.count == 0U);
    CHECK((drawn.viewAxisPainted == ed::ViewAxisPaintOrder{}));
    CHECK(drawn.viewAxisLineCount == 0U);
    CHECK((drawn.viewAxisLines[0] == ed::ViewAxisLine{}));
}

namespace {

// The camera inset's inputs: the file's inputs() with the inset wanted at `aspect`.
[[nodiscard]] ed::ViewportHudInputs insetInputs(float aspect) {
    ed::ViewportHudInputs in = inputs();
    in.cameraPreview = true;
    in.cameraPreviewAspect = aspect;
    return in;
}

}  // namespace

TEST_CASE("viewport hud: the camera inset sits on the bottom edge, left of the widget's box (task F.1.5, VO16)") {
    // 800 x 600 at scale 1: area (51, 105)-(823, 677); the circle box (733, 587)-(819, 673) (centre 776 x 630, +- 43).
    Vec2 boxMin{};
    Vec2 boxMax{};
    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{800.0F, 600.0F}, 1.0F, boxMin, boxMax);
    REQUIRE((boxMin == Vec2{733.0F, 587.0F}));  // ANTI-VACUITY: the literals below are derived from this box
    REQUIRE((boxMax == Vec2{819.0F, 673.0F}));

    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(2.0F), 1.0F);
    CHECK((l.cameraPreview.min == Vec2{525.0F, 577.0F}));  // 200 x 100: a quarter of 800, at aspect 2
    CHECK((l.cameraPreview.max == Vec2{725.0F, 677.0F}));  // 8 left of the box, on the area's bottom edge
    CHECK(l.cameraPreview.shown);
    CHECK(l.hints[0].shown);
    CHECK(l.hints[1].shown);
    CHECK(l.stats.shown);

    ed::ViewportHudInputs off = insetInputs(2.0F);
    off.cameraPreview = false;
    const ed::ViewportHudLayout hidden = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, off, 1.0F);
    CHECK((hidden.cameraPreview.min == l.cameraPreview.min));  // the geometry is computed whatever the flag says
    CHECK((hidden.cameraPreview.max == l.cameraPreview.max));
    CHECK_FALSE(hidden.cameraPreview.shown);
}

TEST_CASE("viewport hud: the inset's width is a quarter of the image, clamped, times the scale (task F.1.5, VO17)") {
    struct Row {
        float imageWidth;
        float imageHeight;
        float width;
        float height;
    };
    // Aspect 2 throughout: the height is half the width.
    const std::initializer_list<Row> rows{
        Row{400.0F, 600.0F, 160.0F, 80.0F},    // the floor
        Row{800.0F, 600.0F, 200.0F, 100.0F},   // a quarter
        Row{1600.0F, 900.0F, 320.0F, 160.0F},  // the ceiling
    };
    for (const Row& row : rows) {
        CAPTURE(row.imageWidth);
        const Vec2 max = imageMaxOf(row.imageWidth, row.imageHeight);
        const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, max, insetInputs(2.0F), 1.0F);
        CHECK(l.cameraPreview.max.x - l.cameraPreview.min.x == row.width);
        CHECK(l.cameraPreview.max.y - l.cameraPreview.min.y == row.height);
        CHECK(l.cameraPreview.max.y == max.y - 14.0F);
        CHECK(l.cameraPreview.shown);
    }

    // Scale 2: the floor doubled (a quarter of 800 is 200, under 2 x 160), and 16 left of the scaled box.
    Vec2 boxMin{};
    Vec2 boxMax{};
    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{800.0F, 600.0F}, 2.0F, boxMin, boxMax);
    REQUIRE(boxMax.x > boxMin.x);  // ANTI-VACUITY: the widget is visible at scale 2
    const ed::ViewportHudLayout two = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(2.0F), 2.0F);
    CHECK(two.cameraPreview.max.x - two.cameraPreview.min.x == 320.0F);
    CHECK(two.cameraPreview.max.y - two.cameraPreview.min.y == 160.0F);
    CHECK(two.cameraPreview.max.x == boxMin.x - 16.0F);
    CHECK(two.cameraPreview.max.y == IMAGE_MAX.y - 28.0F);
    CHECK(two.cameraPreview.shown);

    // Aspect 0.5: taller than wide, 200 x 400.
    const ed::ViewportHudLayout tall = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(0.5F), 1.0F);
    CHECK(tall.cameraPreview.max.x - tall.cameraPreview.min.x == 200.0F);
    CHECK(tall.cameraPreview.max.y - tall.cameraPreview.min.y == 400.0F);
}

TEST_CASE(
    "viewport hud: with no widget the inset takes its corner, never the degenerate box's edge (task F.1.5, VO18)") {
    ed::ViewportHudInputs noWidget = insetInputs(2.0F);
    noWidget.viewAxisVisible = false;
    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, noWidget, 1.0F);
    CHECK((l.cameraPreview.min == Vec2{623.0F, 577.0F}));
    CHECK((l.cameraPreview.max == Vec2{823.0F, 677.0F}));
    CHECK(l.cameraPreview.shown);

    // A 900 x 130 image is under 140 points tall: the widget is hidden by size, whatever the input says.
    Vec2 boxMin{1.0F, 1.0F};
    Vec2 boxMax{2.0F, 2.0F};
    const Vec2 max = imageMaxOf(900.0F, 130.0F);
    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{900.0F, 130.0F}, 1.0F, boxMin, boxMax);
    REQUIRE((boxMax == Vec2{}));  // ANTI-VACUITY: the box is degenerate here
    const ed::ViewportHudLayout small = ed::viewportHudLayout(IMAGE_MIN, max, insetInputs(4.0F), 1.0F);
    CHECK(small.cameraPreview.max.x == 37.0F + 900.0F - 14.0F);
    CHECK(small.cameraPreview.max.y == 91.0F + 130.0F - 14.0F);
    CHECK(small.cameraPreview.max.x - small.cameraPreview.min.x == 225.0F);
    CHECK(small.cameraPreview.shown);
}

TEST_CASE("viewport hud: the hints, fly chip and stats yield to the inset (task F.1.5, VO19)") {
    // (b) 440 x 400, aspect 2: the inset (205, 397)-(365, 477) reaches the second hint but not the first.
    {
        const ed::ViewportHudLayout l =
            ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(440.0F, 400.0F), insetInputs(2.0F), 1.0F);
        CHECK(overlap(l.cameraPreview, l.hints[1]));  // ANTI-VACUITY
        CHECK_FALSE(overlap(l.cameraPreview, l.hints[0]));
        CHECK(l.cameraPreview.shown);
        CHECK(l.hints[0].shown);
        CHECK_FALSE(l.hints[1].shown);
        // Without the inset the second hint is shown.
        ed::ViewportHudInputs off = insetInputs(2.0F);
        off.cameraPreview = false;
        CHECK(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(440.0F, 400.0F), off, 1.0F).hints[1].shown);
    }
    // (c) 800 x 480, aspect 0.5: the 200 x 400 inset reaches the stats card and wins.
    {
        const ed::ViewportHudLayout l =
            ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(800.0F, 480.0F), insetInputs(0.5F), 1.0F);
        CHECK(overlap(l.cameraPreview, l.stats));  // ANTI-VACUITY
        CHECK(l.cameraPreview.shown);
        CHECK_FALSE(l.stats.shown);
        ed::ViewportHudInputs off = insetInputs(0.5F);
        off.cameraPreview = false;
        CHECK(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(800.0F, 480.0F), off, 1.0F).stats.shown);
    }
    // (d) flying: a 200-wide fly chip at 440 x 400 reaches the inset and yields.
    {
        ed::ViewportHudInputs fly = insetInputs(2.0F);
        fly.flying = true;
        fly.flyChipSize = Vec2{200.0F, 24.0F};
        const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(440.0F, 400.0F), fly, 1.0F);
        CHECK(overlap(l.cameraPreview, l.flyChip));  // ANTI-VACUITY
        CHECK(l.cameraPreview.shown);
        CHECK_FALSE(l.flyChip.shown);
        fly.cameraPreview = false;
        CHECK(ed::viewportHudLayout(IMAGE_MIN, imageMaxOf(440.0F, 400.0F), fly, 1.0F).flyChip.shown);
    }
    // (e) the sweep: a shown inset is inside the area, misses the circle box and overlaps no other shown rect.
    std::size_t shownCount = 0;
    for (const float scale : {1.0F, 1.5F, 2.0F}) {
        for (const float aspect : {0.5F, 1.0F, 16.0F / 9.0F, 3.0F}) {
            for (float w = 200.0F; w <= 2000.0F; w += 150.0F) {
                for (float h = 150.0F; h <= 1200.0F; h += 75.0F) {
                    CAPTURE(scale);
                    CAPTURE(aspect);
                    CAPTURE(w);
                    CAPTURE(h);
                    const Vec2 max = imageMaxOf(w, h);
                    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, max, insetInputs(aspect), scale);
                    if (!l.cameraPreview.shown) {
                        continue;
                    }
                    ++shownCount;
                    const float inset = 14.0F * scale;
                    CHECK(l.cameraPreview.min.x >= IMAGE_MIN.x + inset);
                    CHECK(l.cameraPreview.min.y >= IMAGE_MIN.y + inset);
                    CHECK(l.cameraPreview.max.x <= max.x - inset);
                    CHECK(l.cameraPreview.max.y <= max.y - inset);
                    Vec2 boxMin{};
                    Vec2 boxMax{};
                    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{w, h}, scale, boxMin, boxMax);
                    if (boxMax.x > boxMin.x) {
                        const ed::HudRect box{boxMin, boxMax, true};
                        CHECK_FALSE(overlap(l.cameraPreview, box));
                    }
                    for (const ed::HudRect* other : {&l.stats, &l.hints[0], &l.hints[1], &l.flyChip}) {
                        if (other->shown) {
                            CHECK_FALSE(overlap(l.cameraPreview, *other));
                        }
                    }
                }
            }
        }
    }
    CHECK(shownCount > 100U);  // ANTI-VACUITY: the sweep reaches shown insets
}

TEST_CASE(
    "viewport hud: hudOwnsPoint claims a shown inset, half-open, and a hidden one claims nothing (task F.1.5, VO20)") {
    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(2.0F), 1.0F);
    REQUIRE(l.cameraPreview.shown);
    const Vec2 centre{(l.cameraPreview.min.x + l.cameraPreview.max.x) * 0.5F,
                      (l.cameraPreview.min.y + l.cameraPreview.max.y) * 0.5F};
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(ed::hudOwnsPoint(l, centre));
    CHECK(ed::hudOwnsPoint(l, l.cameraPreview.min));
    CHECK_FALSE(ed::hudOwnsPoint(l, l.cameraPreview.max));
    CHECK_FALSE(ed::hudOwnsPoint(l, Vec2{nan, centre.y}));

    ed::ViewportHudInputs off = insetInputs(2.0F);
    off.cameraPreview = false;
    const ed::ViewportHudLayout hidden = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, off, 1.0F);
    CHECK_FALSE(ed::hudOwnsPoint(hidden, centre));
    CHECK_FALSE(ed::hudOwnsPoint(hidden, hidden.cameraPreview.min));
}

TEST_CASE("viewport hud: a bad aspect shows no inset and moves no other rect (task F.1.5, VO21)") {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    const ed::ViewportHudLayout base = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, inputs(), 1.0F);
    for (const float aspect : {nan, inf, 0.0F, -1.0F}) {
        CAPTURE(aspect);
        const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(aspect), 1.0F);
        CHECK_FALSE(l.cameraPreview.shown);
        CHECK(l.stats == base.stats);
        CHECK(l.hints[0] == base.hints[0]);
        CHECK(l.hints[1] == base.hints[1]);
        CHECK(l.flyChip == base.flyChip);
    }
    // ANTI-VACUITY: a good aspect shows the inset on this very image.
    CHECK(ed::viewportHudLayout(IMAGE_MIN, IMAGE_MAX, insetInputs(2.0F), 1.0F).cameraPreview.shown);
    // A non-finite image shows nothing at all, the inset included.
    const ed::ViewportHudLayout none = ed::viewportHudLayout(IMAGE_MIN, Vec2{inf, 600.0F}, insetInputs(2.0F), 1.0F);
    CHECK((none == ed::ViewportHudLayout{}));
}

TEST_CASE("viewport hud: the record's inset fields are zeroed on every frame it opens (task F.1.5, VO22)") {
    const ed::ViewportHudRecord fresh{};
    CHECK_FALSE(fresh.cameraPreviewDrawn);
    CHECK((fresh.cameraPreviewMin == Vec2{}));
    CHECK((fresh.cameraPreviewMax == Vec2{}));
    CHECK((fresh.cameraPreviewUvMax == Vec2{}));

    ed::ViewportHudRecord drawn;
    drawn.cameraPreviewMin = Vec2{1.0F, 2.0F};
    drawn.cameraPreviewMax = Vec2{3.0F, 4.0F};
    drawn.cameraPreviewUvMax = Vec2{0.5F, 0.25F};
    drawn.cameraPreviewDrawn = true;
    drawn.layout.cameraPreview = ed::HudRect{Vec2{1.0F, 2.0F}, Vec2{3.0F, 4.0F}, true};
    const std::uint64_t before = drawn.framesRecorded;
    ed::beginViewportHudRecordFrame(drawn);
    CHECK(drawn.framesRecorded == before + 1U);
    CHECK_FALSE(drawn.cameraPreviewDrawn);
    CHECK((drawn.cameraPreviewMin == Vec2{}));
    CHECK((drawn.cameraPreviewMax == Vec2{}));
    CHECK((drawn.cameraPreviewUvMax == Vec2{}));
    CHECK((drawn.layout == ed::ViewportHudLayout{}));
}

TEST_CASE("viewport hud: at the window's minimum image every HUD rect is shown, none overlapping (task F.2.2, VO23)") {
    // The minimum window's image: 573 x 386 points at scale 1 (1024 x 640 less the chrome), the figures restated. The
    // circle's box is centre {549, 416} +- 43, so it starts at 506; the inset is clamp(573 x 0.25, 160, 320) wide.
    const float aspect = 573.0F / 386.0F;
    const auto noOverlap = [](const ed::ViewportHudLayout& l, Vec2 boxMin, Vec2 boxMax) {
        const std::array<const ed::HudRect*, 5> rects{&l.stats, &l.hints[0], &l.hints[1], &l.flyChip, &l.cameraPreview};
        const ed::HudRect box{boxMin, boxMax, true};
        for (std::size_t i = 0; i < rects.size(); ++i) {
            if (!rects[i]->shown) {
                continue;
            }
            CHECK_FALSE(overlap(*rects[i], box));
            for (std::size_t j = i + 1; j < rects.size(); ++j) {
                if (rects[j]->shown) {
                    CHECK_FALSE(overlap(*rects[i], *rects[j]));
                }
            }
        }
    };

    // Scale 1.
    const Vec2 max1 = imageMaxOf(573.0F, 386.0F);
    Vec2 boxMin{};
    Vec2 boxMax{};
    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{573.0F, 386.0F}, 1.0F, boxMin, boxMax);
    REQUIRE((boxMin == Vec2{506.0F, 373.0F}));  // ANTI-VACUITY: the literals below derive from this box
    REQUIRE((boxMax == Vec2{592.0F, 459.0F}));
    ed::ViewportHudInputs in = inputs();
    in.cameraPreview = true;
    in.cameraPreviewAspect = aspect;
    const ed::ViewportHudLayout l = ed::viewportHudLayout(IMAGE_MIN, max1, in, 1.0F);
    REQUIRE(l.stats.shown);
    REQUIRE(l.hints[0].shown);
    REQUIRE(l.hints[1].shown);
    REQUIRE(l.cameraPreview.shown);
    CHECK((l.stats.min == Vec2{387.0F, 105.0F}));
    CHECK((l.stats.max == Vec2{596.0F, 234.0F}));
    CHECK((l.hints[0].min == Vec2{51.0F, 439.0F}));
    CHECK((l.hints[0].max == Vec2{163.0F, 463.0F}));
    CHECK((l.hints[1].min == Vec2{171.0F, 439.0F}));
    CHECK((l.hints[1].max == Vec2{251.0F, 463.0F}));
    CHECK(l.cameraPreview.max.x - l.cameraPreview.min.x == 160.0F);
    CHECK(l.cameraPreview.max.x == 498.0F);  // 506 less the gap of 8
    noOverlap(l, boxMin, boxMax);

    // Flying: the fly chip takes the hints' corner, and the hints are hidden.
    in.flying = true;
    const ed::ViewportHudLayout flying = ed::viewportHudLayout(IMAGE_MIN, max1, in, 1.0F);
    REQUIRE(flying.flyChip.shown);
    CHECK_FALSE(flying.hints[0].shown);
    CHECK_FALSE(flying.hints[1].shown);
    CHECK((flying.flyChip.min == Vec2{51.0F, 439.0F}));
    CHECK((flying.flyChip.max == Vec2{141.0F, 463.0F}));
    CHECK(flying.stats.shown);
    CHECK(flying.cameraPreview.shown);
    noOverlap(flying, boxMin, boxMax);

    // Scale 2: IMAGE_MIN + 1146 x 772, every input size doubled; the same four rects are shown.
    const Vec2 max2 = imageMaxOf(1146.0F, 772.0F);
    ed::viewAxisCircleRect(IMAGE_MIN, Vec2{1146.0F, 772.0F}, 2.0F, boxMin, boxMax);
    REQUIRE(boxMax.x > boxMin.x);  // ANTI-VACUITY: the widget is visible at scale 2
    ed::ViewportHudInputs two = in;
    two.flying = false;
    two.statsContentSize = Vec2{360.0F, 0.0F};
    two.hintSizes = {Vec2{224.0F, 48.0F}, Vec2{160.0F, 48.0F}};
    two.flyChipSize = Vec2{180.0F, 48.0F};
    const ed::ViewportHudLayout doubled = ed::viewportHudLayout(IMAGE_MIN, max2, two, 2.0F);
    CHECK(doubled.stats.shown);
    CHECK(doubled.hints[0].shown);
    CHECK(doubled.hints[1].shown);
    CHECK(doubled.cameraPreview.shown);
    noOverlap(doubled, boxMin, boxMax);
}
