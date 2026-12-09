// tests/editor/editor_window_test.cpp -- task F.2.1: the editor window's start-up resolver, minimum size and state
// tracker, WS1-WS12. A TU of aero_editor_shell_test. Tier 0, every configuration, no #if. Displays are RESTATED as
// data.
#include <aero/editor/editor_prefs.hpp>
#include <aero/editor/editor_window.hpp>
#include <aero/platform/context.hpp>
#include <aero/platform/event.hpp>
#include <aero/platform/window.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>  // the 0.4.1 MSVC trap
#include <span>
#include <string>
#include <vector>

namespace {

namespace ed = engine::editor;
namespace pf = engine::platform;

constexpr pf::WindowSize MIN_1{1024, 640};

[[nodiscard]] pf::DisplayInfo display(pf::ScreenRect bounds, bool primary) {
    pf::DisplayInfo d;
    d.bounds = bounds;
    d.usableBounds = bounds;
    d.primary = primary;
    return d;
}

[[nodiscard]] std::vector<pf::DisplayInfo> twoDisplays() {
    return {display({-1080, -213, 1080, 1920}, false), display({0, 0, 3440, 1440}, true)};
}

[[nodiscard]] std::vector<pf::DisplayInfo> mainWithMenuBar() {
    pf::DisplayInfo d = display({0, 0, 3440, 1440}, true);
    d.usableBounds = {0, 25, 3440, 1340};
    return {d};
}

[[nodiscard]] ed::EditorWindowStart resolve(const ed::WindowPrefs& saved,
                                            const std::vector<pf::DisplayInfo>& displays) {
    return ed::resolveStartupWindow(saved, std::span<const pf::DisplayInfo>(displays), MIN_1);
}

[[nodiscard]] ed::WindowPrefs placed(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h) {
    ed::WindowPrefs p;
    p.position = pf::WindowPosition{x, y};
    p.size = pf::WindowSize{w, h};
    return p;
}

[[nodiscard]] pf::Event typed(pf::EventType type) {
    pf::Event e;
    e.type = type;
    return e;
}

[[nodiscard]] pf::Event moved(std::int32_t x, std::int32_t y) {
    pf::Event e = typed(pf::EventType::WindowMoved);
    e.position = pf::WindowPosition{x, y};
    return e;
}

[[nodiscard]] pf::Event resized(std::int32_t w, std::int32_t h) {
    pf::Event e = typed(pf::EventType::WindowResized);
    e.size = pf::WindowSize{w, h};
    return e;
}

[[nodiscard]] ed::EditorWindowStart startAt(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h) {
    ed::EditorWindowStart s;
    s.position = pf::WindowPosition{x, y};
    s.size = pf::WindowSize{w, h};
    s.minimumSize = MIN_1;
    return s;
}

}  // namespace

TEST_CASE("editor window: the minimum size rounds, and a bad scale is 1 (WS1)") {
    CHECK(ed::editorMinimumWindowSize(1.0F) == pf::WindowSize{1024, 640});
    CHECK(ed::editorMinimumWindowSize(1.15F) == pf::WindowSize{1178, 736});
    CHECK(ed::editorMinimumWindowSize(1.5F) == pf::WindowSize{1536, 960});
    CHECK(ed::editorMinimumWindowSize(2.0F) == pf::WindowSize{2048, 1280});
    CHECK(ed::editorMinimumWindowSize(std::numeric_limits<float>::quiet_NaN()) == pf::WindowSize{1024, 640});
    CHECK(ed::editorMinimumWindowSize(0.0F) == pf::WindowSize{1024, 640});
    CHECK(ed::editorMinimumWindowSize(-1.0F) == pf::WindowSize{1024, 640});
    CHECK(ed::editorMinimumWindowSize(std::numeric_limits<float>::infinity()) == pf::WindowSize{1024, 640});
}

TEST_CASE("editor window: a first run is centred on the primary display, not on index 0 (WS2)") {
    const ed::EditorWindowStart s = resolve(ed::WindowPrefs{}, twoDisplays());
    CHECK(s.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    CHECK(s.size == pf::WindowSize{1920, 1080});
    CHECK(s.minimumSize == pf::WindowSize{1024, 640});
    CHECK(s.fullScreen);
    CHECK_FALSE(s.maximized);
}

TEST_CASE("editor window: a first run on a lone portrait display is fitted and centred on its origin (WS3)") {
    const std::vector<pf::DisplayInfo> portrait{display({-1080, -213, 1080, 1920}, true)};
    const ed::EditorWindowStart s = resolve(ed::WindowPrefs{}, portrait);
    CHECK(s.position == std::optional<pf::WindowPosition>{pf::WindowPosition{-1080, 207}});
    CHECK(s.size == pf::WindowSize{1080, 1080});
}

TEST_CASE("editor window: a saved rect whose centre is on a display is kept exactly (WS4)") {
    // 1024 wide is the minimum: the portrait display is 1080 wide, so a narrower rect would be widened.
    const ed::EditorWindowStart s = resolve(placed(-1050, 100, 1024, 800), twoDisplays());
    CHECK(s.position == std::optional<pf::WindowPosition>{pf::WindowPosition{-1050, 100}});
    CHECK(s.size == pf::WindowSize{1024, 800});
}

TEST_CASE("editor window: size is fitted to the usable area first, then the position is clamped (WS5)") {
    const std::vector<pf::DisplayInfo> displays = mainWithMenuBar();
    const ed::EditorWindowStart a = resolve(placed(2000, 400, 2000, 1200), displays);
    CHECK(a.position == std::optional<pf::WindowPosition>{pf::WindowPosition{1440, 165}});
    CHECK(a.size == pf::WindowSize{2000, 1200});
    const ed::EditorWindowStart b = resolve(placed(100, 100, 4000, 2000), displays);
    CHECK(b.position == std::optional<pf::WindowPosition>{pf::WindowPosition{0, 25}});
    CHECK(b.size == pf::WindowSize{3440, 1340});
}

TEST_CASE("editor window: a rect whose centre is on no display is centred on the primary one (WS6)") {
    const ed::EditorWindowStart def = resolve(ed::WindowPrefs{}, twoDisplays());
    CHECK(def.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    // A saved position that no display holds drops the saved size with it: the first run's answer, exactly.
    const ed::EditorWindowStart far = resolve(placed(5000, 5000, 800, 600), twoDisplays());
    CHECK(far.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    CHECK(far.size == pf::WindowSize{1920, 1080});
    CHECK(far.minimumSize == pf::WindowSize{1024, 640});
    CHECK(far.fullScreen);
    CHECK_FALSE(far.maximized);
    CHECK(far == def);
    // It overlaps the main display, but its centre {3500, 500} is outside it.
    const ed::EditorWindowStart overlap = resolve(placed(3000, 100, 1000, 800), twoDisplays());
    CHECK(overlap.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    CHECK(overlap.size == pf::WindowSize{1920, 1080});
    CHECK(overlap.minimumSize == pf::WindowSize{1024, 640});
    CHECK(overlap == def);
    // The flags pass through whatever the placement.
    ed::WindowPrefs flagged = placed(5000, 5000, 800, 600);
    flagged.fullScreen = false;
    flagged.maximized = true;
    const ed::EditorWindowStart passed = resolve(flagged, twoDisplays());
    CHECK(passed.position == def.position);
    CHECK(passed.size == def.size);
    CHECK_FALSE(passed.fullScreen);
    CHECK(passed.maximized);
    // The same rect at full size is the default exactly.
    CHECK(resolve(placed(5000, 5000, 1920, 1080), twoDisplays()) == def);
}

TEST_CASE("editor window: the minimum applies, and gives way to a small display (WS7)") {
    const ed::EditorWindowStart small = resolve(placed(100, 100, 600, 400), twoDisplays());
    CHECK(small.size == pf::WindowSize{1024, 640});
    CHECK(small.position == std::optional<pf::WindowPosition>{pf::WindowPosition{100, 100}});

    const std::vector<pf::DisplayInfo> tiny{display({0, 0, 800, 600}, true)};
    const ed::EditorWindowStart t = resolve(ed::WindowPrefs{}, tiny);
    CHECK(t.position == std::optional<pf::WindowPosition>{pf::WindowPosition{0, 0}});
    CHECK(t.size == pf::WindowSize{800, 600});
    CHECK(t.minimumSize == pf::WindowSize{800, 600});
}

TEST_CASE("editor window: half a saved rect is not read as zero (WS8)") {
    ed::WindowPrefs onlyPosition;
    onlyPosition.position = pf::WindowPosition{100, 100};
    const ed::EditorWindowStart a = resolve(onlyPosition, twoDisplays());
    CHECK(a.position == std::optional<pf::WindowPosition>{pf::WindowPosition{100, 100}});
    CHECK(a.size == pf::WindowSize{1920, 1080});

    ed::WindowPrefs onlySize;
    onlySize.size = pf::WindowSize{1280, 720};
    const ed::EditorWindowStart b = resolve(onlySize, twoDisplays());
    CHECK(b.position == std::optional<pf::WindowPosition>{pf::WindowPosition{1080, 360}});
    CHECK(b.size == pf::WindowSize{1280, 720});
}

TEST_CASE("editor window: the flags pass through, no display leaves the placement to the platform (WS9)") {
    for (const bool fs : {false, true}) {
        for (const bool mx : {false, true}) {
            ed::WindowPrefs saved = placed(100, 100, 1280, 800);
            saved.fullScreen = fs;
            saved.maximized = mx;
            const ed::EditorWindowStart s = resolve(saved, twoDisplays());
            CHECK(s.fullScreen == fs);
            CHECK(s.maximized == mx);
        }
    }
    const std::vector<pf::DisplayInfo> none;
    const ed::EditorWindowStart a = resolve(ed::WindowPrefs{}, none);
    CHECK_FALSE(a.position.has_value());
    CHECK(a.size == pf::WindowSize{1920, 1080});
    CHECK(a.minimumSize == pf::WindowSize{1024, 640});
    const ed::EditorWindowStart b = resolve(placed(10, 10, 1500, 900), none);
    CHECK_FALSE(b.position.has_value());
    CHECK(b.size == pf::WindowSize{1500, 900});

    ed::EditorWindowStart start = startAt(20, 30, 1400, 900);
    start.fullScreen = true;
    start.maximized = true;
    const pf::WindowConfig cfg = ed::editorWindowConfig(start);
    CHECK(cfg.title == std::string("Aero Editor"));
    CHECK(cfg.width == 1400);
    CHECK(cfg.height == 900);
    CHECK(cfg.position == std::optional<pf::WindowPosition>{pf::WindowPosition{20, 30}});
    CHECK(cfg.minimumSize == MIN_1);
    CHECK(cfg.fullScreen);
    CHECK(cfg.maximized);
    CHECK(cfg.resizable);
    CHECK(cfg.highDpi);
    CHECK_FALSE(cfg.hidden);
}

TEST_CASE("editor window: the full-screen rect is never taken as the windowed one (WS10)") {
    ed::WindowStateTracker t(startAt(100, 100, 1280, 800));
    t.observe(moved(120, 110));
    t.observe(resized(1300, 820));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{120, 110}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1300, 820}});
    CHECK_FALSE(t.prefs().fullScreen);

    t.observe(typed(pf::EventType::WindowEnteredFullScreen));
    CHECK(t.prefs().fullScreen);
    t.observe(moved(0, 0));
    t.observe(resized(3440, 1440));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{120, 110}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1300, 820}});

    t.observe(typed(pf::EventType::WindowLeftFullScreen));
    CHECK_FALSE(t.prefs().fullScreen);
    t.observe(moved(200, 150));
    t.observe(resized(1400, 900));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{200, 150}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1400, 900}});
    const std::optional<pf::ScreenRect> r = t.windowedRect();
    REQUIRE(r.has_value());
    CHECK(*r == pf::ScreenRect{200, 150, 1400, 900});
}

TEST_CASE("editor window: a maximize survives a minimize and a minimized move is ignored (WS11)") {
    ed::WindowStateTracker t(startAt(100, 100, 1280, 800));
    t.observe(typed(pf::EventType::WindowMaximized));
    CHECK(t.prefs().maximized);
    t.observe(moved(0, 25));
    t.observe(resized(3440, 1340));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{100, 100}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1280, 800}});
    t.observe(typed(pf::EventType::WindowRestored));
    CHECK_FALSE(t.prefs().maximized);
    t.observe(moved(140, 120));
    t.observe(resized(1290, 810));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{140, 120}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1290, 810}});

    t.observe(typed(pf::EventType::WindowMaximized));
    t.observe(typed(pf::EventType::WindowMinimized));
    CHECK(t.prefs().maximized);
    t.observe(moved(-32000, -32000));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{140, 120}});
    t.observe(typed(pf::EventType::WindowRestored));
    CHECK_FALSE(t.prefs().maximized);
    t.observe(typed(pf::EventType::WindowMaximized));
    CHECK(t.prefs().maximized);

    ed::WindowStateTracker u(startAt(100, 100, 1280, 800));
    const ed::WindowPrefs before = u.prefs();
    u.observe(typed(pf::EventType::KeyDown));
    CHECK(u.prefs() == before);
}

TEST_CASE("editor window: only a full-screen or maximize change is written before quit (WS12)") {
    const ed::WindowPrefs base = placed(100, 100, 1280, 800);
    for (const bool quitting : {false, true}) {
        CHECK_FALSE(ed::windowPrefsWriteDue(base, base, quitting));
        ed::WindowPrefs fs = base;
        fs.fullScreen = !fs.fullScreen;
        CHECK(ed::windowPrefsWriteDue(fs, base, quitting));
        ed::WindowPrefs mx = base;
        mx.maximized = !mx.maximized;
        CHECK(ed::windowPrefsWriteDue(mx, base, quitting));
    }
    ed::WindowPrefs pos = base;
    pos.position = pf::WindowPosition{101, 100};
    CHECK_FALSE(ed::windowPrefsWriteDue(pos, base, false));
    CHECK(ed::windowPrefsWriteDue(pos, base, true));
    ed::WindowPrefs sz = base;
    sz.size = pf::WindowSize{1281, 800};
    CHECK_FALSE(ed::windowPrefsWriteDue(sz, base, false));
    CHECK(ed::windowPrefsWriteDue(sz, base, true));
}

TEST_CASE("editor window: the managed minimum is scaled, then fitted to the display holding the window (WS13)") {
    const std::vector<pf::DisplayInfo> displays = twoDisplays();
    const std::span<const pf::DisplayInfo> all(displays);
    const std::optional<pf::ScreenRect> onMain = pf::ScreenRect{100, 100, 1280, 800};
    CHECK(ed::managedMinimumWindowSize(1.5F, onMain, all) == pf::WindowSize{1536, 960});

    const std::vector<pf::DisplayInfo> small = {display({0, 0, 1280, 720}, true)};
    const std::span<const pf::DisplayInfo> smallSpan(small);
    CHECK(ed::managedMinimumWindowSize(1.0F, std::nullopt, smallSpan) == pf::WindowSize{1024, 640});
    CHECK(ed::managedMinimumWindowSize(1.5F, std::nullopt, smallSpan) == pf::WindowSize{1280, 720});

    // The centre (-500, 500) is on the portrait display, 1080 x 1920: the width is fitted, the height is not.
    const std::optional<pf::ScreenRect> onPortrait = pf::ScreenRect{-1000, 100, 1000, 800};
    CHECK(ed::managedMinimumWindowSize(1.5F, onPortrait, all) == pf::WindowSize{1080, 960});

    CHECK(ed::managedMinimumWindowSize(2.0F, std::nullopt, std::span<const pf::DisplayInfo>{}) ==
          pf::WindowSize{2048, 1280});
}

TEST_CASE("editor window: a side the usable area does not report leaves the minimum alone (WS14)") {
    constexpr pf::WindowSize MIN{1024, 640};
    CHECK(ed::effectiveMinimumWindowSize(MIN, {0, 0, 0, 0}) == MIN);
    CHECK(ed::effectiveMinimumWindowSize(MIN, {0, 0, 0, 500}) == pf::WindowSize{1024, 500});
    CHECK(ed::effectiveMinimumWindowSize(MIN, {0, 0, 800, 0}) == pf::WindowSize{800, 640});
    CHECK(ed::effectiveMinimumWindowSize(MIN, {0, 0, -30, -40}) == MIN);
    CHECK(ed::effectiveMinimumWindowSize(MIN, {0, 0, 800, 500}) == pf::WindowSize{800, 500});
}

TEST_CASE("editor window: a display with no usable area is placed by its bounds (WS15)") {
    pf::DisplayInfo bare = display({0, 0, 3440, 1440}, true);
    bare.usableBounds = {0, 0, 0, 0};
    const std::vector<pf::DisplayInfo> noWidth{bare};
    const ed::EditorWindowStart a = resolve(ed::WindowPrefs{}, noWidth);
    CHECK(a.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    CHECK(a.size == pf::WindowSize{1920, 1080});

    // Either side alone being zero is enough: the area is "not reported" when it is not positive in both.
    pf::DisplayInfo flat = display({0, 0, 3440, 1440}, true);
    flat.usableBounds = {0, 25, 3440, 0};
    const std::vector<pf::DisplayInfo> noHeight{flat};
    const ed::EditorWindowStart b = resolve(ed::WindowPrefs{}, noHeight);
    CHECK(b.position == std::optional<pf::WindowPosition>{pf::WindowPosition{760, 180}});
    CHECK(b.size == pf::WindowSize{1920, 1080});

    // The managed minimum fits to the bounds the same way.
    pf::DisplayInfo small = display({0, 0, 1280, 720}, true);
    small.usableBounds = {0, 0, 0, 0};
    const std::vector<pf::DisplayInfo> smallDisplays{small};
    CHECK(ed::managedMinimumWindowSize(1.5F, std::nullopt, std::span<const pf::DisplayInfo>(smallDisplays)) ==
          pf::WindowSize{1280, 720});
}

TEST_CASE("editor window: a centre on a display's far edge belongs to the next display, not that one (WS16)") {
    const std::vector<pf::DisplayInfo> displays = twoDisplays();  // portrait [-1080, 0) x [-213, 1707), main [0, 3440)
    const std::span<const pf::DisplayInfo> all(displays);
    // The centre {0, 500}: the portrait display's right edge, the main display's left edge.
    CHECK(ed::displayIndexHolding({-100, 400, 200, 200}, all) == std::optional<std::size_t>{1});
    // The centre {-1080, 500}: the portrait display's left edge is its own.
    CHECK(ed::displayIndexHolding({-1180, 400, 200, 200}, all) == std::optional<std::size_t>{0});
    // The centre {500, 1440}: the main display's bottom edge, and the portrait display is out of x.
    CHECK(ed::displayIndexHolding({400, 1340, 200, 200}, all) == std::nullopt);
    // The centre {500, 1439}: the last row inside.
    CHECK(ed::displayIndexHolding({400, 1339, 200, 200}, all) == std::optional<std::size_t>{1});
    // The centre {500, -1}: one row above the main display, and the portrait display is out of x.
    CHECK(ed::displayIndexHolding({400, -101, 200, 200}, all) == std::nullopt);
    // The centre {500, 0}: its top row.
    CHECK(ed::displayIndexHolding({400, -100, 200, 200}, all) == std::optional<std::size_t>{1});
}

TEST_CASE("editor window: a rect below a display is not on it, however well its x fits (WS17)") {
    const std::vector<pf::DisplayInfo> displays = twoDisplays();
    const std::span<const pf::DisplayInfo> all(displays);
    // x inside the main display, the centre y 1500 under its bottom edge 1440 (and the portrait display's x is out).
    CHECK(ed::displayIndexHolding({400, 1400, 200, 200}, all) == std::nullopt);
    // the saved rect is stale, so the first run's answer.
    const ed::EditorWindowStart below = resolve(placed(400, 1400, 1200, 800), displays);
    CHECK(below == resolve(ed::WindowPrefs{}, displays));
}

TEST_CASE("editor window: a widened window's position is clamped by the widened size (WS18)") {
    const std::vector<pf::DisplayInfo> displays = twoDisplays();
    // 600 x 400 is widened to the 1024 x 640 minimum. The centre {3300, 1400} is on the main display, 3440 x 1440.
    const ed::EditorWindowStart s = resolve(placed(3000, 1200, 600, 400), displays);
    CHECK(s.size == pf::WindowSize{1024, 640});
    CHECK(s.position == std::optional<pf::WindowPosition>{pf::WindowPosition{2416, 800}});
}

TEST_CASE("editor window: a maximize straight out of a minimize is a maximized window (WS19)") {
    ed::WindowStateTracker t(startAt(100, 100, 1280, 800));
    t.observe(typed(pf::EventType::WindowMinimized));
    CHECK_FALSE(t.prefs().maximized);
    t.observe(typed(pf::EventType::WindowMaximized));  // no Restore between them
    CHECK(t.prefs().maximized);
    t.observe(moved(0, 25));
    t.observe(resized(3440, 1340));
    CHECK(t.prefs().position == std::optional<pf::WindowPosition>{pf::WindowPosition{100, 100}});
    CHECK(t.prefs().size == std::optional<pf::WindowSize>{pf::WindowSize{1280, 800}});
    t.observe(typed(pf::EventType::WindowRestored));
    CHECK_FALSE(t.prefs().maximized);
}
