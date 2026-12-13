#include <aero/platform/platform.hpp>

#include "../engine/platform/src/full_screen_reveal.hpp"

#include <SDL3/SDL.h>  // WHITE-BOX: this TU drives the backend directly to inject events.
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <optional>
#include <ostream>  // MSVC: a CHECK over a std::string_view needs the complete std::ostream
#include <string>
#include <string_view>
#include <vector>

namespace {
// Push one synthetic SDL event and pull the single engine event it should translate to. Drains any
// startup noise first so we read OUR event, not the driver's.
std::optional<engine::platform::Event> roundTrip(engine::platform::Context& ctx, SDL_Event in) {
    for (engine::platform::Event drain; ctx.pollEvent(drain);) {
    }
    REQUIRE(SDL_PushEvent(&in));  // SDL3 SDL_PushEvent returns bool (true == queued)
    engine::platform::Event out;
    if (ctx.pollEvent(out)) {
        return out;
    }
    return std::nullopt;
}
}  // namespace

TEST_CASE("pump translates SDL_EVENT_QUIT to Quit") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_QUIT;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::Quit);
}

TEST_CASE("pump translates a logical resize with dimensions") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_RESIZED;
    e.window.windowID = 7;
    e.window.data1 = 800;
    e.window.data2 = 600;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowResized);
    CHECK(ev->window.value == 7);
    CHECK(ev->size.width == 800);
    CHECK(ev->size.height == 600);
}

TEST_CASE("pump translates a pixel-size change as a DISTINCT type from a logical resize") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
    e.window.windowID = 7;
    e.window.data1 = 1600;
    e.window.data2 = 1200;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowPixelSizeChanged);
    CHECK(ev->type != engine::platform::EventType::WindowResized);  // AC-9: distinct types
    CHECK(ev->window.value == 7);
    CHECK(ev->size.width == 1600);
    CHECK(ev->size.height == 1200);
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_CLOSE_REQUESTED to WindowClose") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    e.window.windowID = 3;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowClose);
    CHECK(ev->window.value == 3);
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_FOCUS_GAINED to WindowFocusGained") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    e.window.windowID = 5;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowFocusGained);
    CHECK(ev->window.value == 5);
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_FOCUS_LOST to WindowFocusLost") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    e.window.windowID = 5;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowFocusLost);
    CHECK(ev->window.value == 5);
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_MINIMIZED to WindowMinimized") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_MINIMIZED;
    e.window.windowID = 9;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowMinimized);
    CHECK(ev->window.value == 9);
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_RESTORED to WindowRestored") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_RESTORED;
    e.window.windowID = 9;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowRestored);
    CHECK(ev->window.value == 9);
}

TEST_CASE("pump drops events it does not model") {
    engine::platform::Context ctx{{.headless = true}};
    for (engine::platform::Event drain; ctx.pollEvent(drain);) {
    }
    SDL_Event e{};
    // This Context runs with gamepads off (the default), so it models no gamepad event and drops one. Pinning
    // a pad's own events is input_pump_test.cpp's job. (SDL_EVENT_MOUSE_MOTION used to be the example here,
    // but 0.3.2 now MODELS mouse motion -- using it would make this test fail at runtime, since pollEvent
    // would return true instead of false.)
    e.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    REQUIRE(SDL_PushEvent(&e));
    engine::platform::Event out;
    CHECK_FALSE(ctx.pollEvent(out));  // drained but never surfaced ⇒ queue reads empty
}

TEST_CASE("pump translates SDL_EVENT_KEY_DOWN to KeyDown with a physical Key") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_W;
    e.key.down = true;
    e.key.repeat = false;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::KeyDown);
    CHECK(ev->key.code == engine::platform::Key::W);  // physical position (D1)
    CHECK_FALSE(ev->key.repeat);
}

TEST_CASE("pump maps SDL modifiers onto the key event") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_S;
    e.key.down = true;
    e.key.mod = SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->key.mods.ctrl());
    CHECK(ev->key.mods.shift());
    CHECK_FALSE(ev->key.mods.alt());
}

TEST_CASE("pump maps mouse buttons explicitly (RIGHT==3, not by arithmetic)") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.button = SDL_BUTTON_RIGHT;  // 3
    e.button.x = 12.0f;
    e.button.y = 34.0f;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::MouseButtonDown);
    CHECK(ev->mouseButton.button == engine::platform::MouseButton::Right);
    CHECK(ev->mouseButton.x == doctest::Approx(12.0f));
    CHECK(ev->mouseButton.y == doctest::Approx(34.0f));
}

TEST_CASE("pump translates mouse motion with relative delta") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = 200.0f;
    e.motion.y = 100.0f;
    e.motion.xrel = 5.0f;
    e.motion.yrel = -3.0f;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::MouseMoved);
    CHECK(ev->mouseMotion.x == doctest::Approx(200.0f));
    CHECK(ev->mouseMotion.dx == doctest::Approx(5.0f));
    CHECK(ev->mouseMotion.dy == doctest::Approx(-3.0f));
}

TEST_CASE("pump normalizes a FLIPPED mouse wheel") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.x = 1.0f;
    e.wheel.y = -3.0f;
    e.wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::MouseWheel);
    CHECK(ev->mouseWheel.x == doctest::Approx(-1.0f));  // flip undone (D14)
    CHECK(ev->mouseWheel.y == doctest::Approx(3.0f));
}

TEST_CASE("ctx.input() reflects a key after the pump translates it") {
    engine::platform::Context ctx{{.headless = true}};
    ctx.newFrame();
    SDL_Event e{};
    e.type = SDL_EVENT_KEY_DOWN;
    e.key.scancode = SDL_SCANCODE_SPACE;
    e.key.down = true;
    REQUIRE(SDL_PushEvent(&e));
    for (engine::platform::Event drain; ctx.pollEvent(drain);) {  // draining feeds inputState
    }
    CHECK(ctx.input().keyDown(engine::platform::Key::Space));
    CHECK(ctx.input().keyPressed(engine::platform::Key::Space));
}

TEST_CASE("pump translates SDL_EVENT_WINDOW_MOVED to WindowMoved with the position, not a size (task F.2.1, WN1)") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event e{};
    e.type = SDL_EVENT_WINDOW_MOVED;
    e.window.windowID = 7;
    e.window.data1 = -1080;
    e.window.data2 = -213;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::WindowMoved);
    CHECK(ev->window.value == 7);
    CHECK(ev->position == engine::platform::WindowPosition{-1080, -213});
}

TEST_CASE("pump translates maximize and the two full-screen changes, each to its own type (task F.2.1, WN2)") {
    struct Row {
        SDL_EventType in;
        engine::platform::EventType out;
    };
    const std::array<Row, 3> rows{
        Row{SDL_EVENT_WINDOW_MAXIMIZED, engine::platform::EventType::WindowMaximized},
        Row{SDL_EVENT_WINDOW_ENTER_FULLSCREEN, engine::platform::EventType::WindowEnteredFullScreen},
        Row{SDL_EVENT_WINDOW_LEAVE_FULLSCREEN, engine::platform::EventType::WindowLeftFullScreen}};
    engine::platform::Context ctx{{.headless = true}};
    for (const Row& row : rows) {
        SDL_Event e{};
        e.type = row.in;
        e.window.windowID = 9;
        auto ev = roundTrip(ctx, e);
        REQUIRE(ev.has_value());
        CHECK(ev->type == row.out);
        CHECK(ev->window.value == 9);
    }
}

TEST_CASE("the menu-bar hint is set on every Context built with the flag, and only then (task F.2.1, WN3)") {
    {
        const engine::platform::Context ctx{{.headless = true, .hideMenuBarInFullScreen = true}};
        REQUIRE(ctx.valid());
        const char* hint = SDL_GetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY);
        REQUIRE(hint != nullptr);
        CHECK(std::string_view{hint} == "0");
    }
    {
        const engine::platform::Context ctx{{.headless = true}};
        REQUIRE(ctx.valid());
        CHECK(SDL_GetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY) == nullptr);
    }
    {
        const engine::platform::Context ctx{{.headless = true, .hideMenuBarInFullScreen = true}};
        REQUIRE(ctx.valid());
        const char* hint = SDL_GetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY);
        REQUIRE(hint != nullptr);
        CHECK(std::string_view{hint} == "0");
    }
}

TEST_CASE("a headless Context reports one primary display, and usable bounds from SDL's own hint (task F.2.1, WN6)") {
    const engine::platform::Context ctx{{.headless = true}};
    const std::vector<engine::platform::DisplayInfo> displays = ctx.displays();
    REQUIRE(displays.size() == 1);
    CHECK(displays[0].primary);
    CHECK(displays[0].bounds == engine::platform::ScreenRect{0, 0, 1024, 768});

    REQUIRE(SDL_SetHint(SDL_HINT_DISPLAY_USABLE_BOUNDS, "0,24,1024,700"));
    const std::vector<engine::platform::DisplayInfo> hinted = ctx.displays();
    REQUIRE(SDL_ResetHint(SDL_HINT_DISPLAY_USABLE_BOUNDS));
    REQUIRE(hinted.size() == 1);
    CHECK(hinted[0].usableBounds == engine::platform::ScreenRect{0, 24, 1024, 700});
    CHECK(hinted[0].bounds == engine::platform::ScreenRect{0, 0, 1024, 768});
}

TEST_CASE("a window's creation flags and title reach SDL as configured (task F.2.1, WN7)") {
    engine::platform::Context ctx{{.headless = true}};
    auto on = ctx.createWindow(
        {.title = "flags on", .width = 320, .height = 200, .resizable = true, .highDpi = true, .hidden = true});
    REQUIRE(on.has_value());
    SDL_Window* const onWindow = SDL_GetWindowFromID(on->id().value);
    REQUIRE(onWindow != nullptr);
    const SDL_WindowFlags onFlags = SDL_GetWindowFlags(onWindow);
    CHECK((onFlags & SDL_WINDOW_RESIZABLE) != 0U);
    CHECK((onFlags & SDL_WINDOW_HIGH_PIXEL_DENSITY) != 0U);
    CHECK((onFlags & SDL_WINDOW_HIDDEN) != 0U);
    CHECK(std::string_view{SDL_GetWindowTitle(onWindow)} == "flags on");

    // The opposite sample, so a flag that is always set or never set cannot pass both.
    auto off = ctx.createWindow(
        {.title = "flags off", .width = 320, .height = 200, .resizable = false, .highDpi = false, .hidden = true});
    REQUIRE(off.has_value());
    SDL_Window* const offWindow = SDL_GetWindowFromID(off->id().value);
    REQUIRE(offWindow != nullptr);
    const SDL_WindowFlags offFlags = SDL_GetWindowFlags(offWindow);
    CHECK((offFlags & SDL_WINDOW_RESIZABLE) == 0U);
    CHECK((offFlags & SDL_WINDOW_HIGH_PIXEL_DENSITY) == 0U);
    CHECK((offFlags & SDL_WINDOW_HIDDEN) != 0U);
    CHECK(std::string_view{SDL_GetWindowTitle(offWindow)} == "flags off");
}

TEST_CASE("a revealed window clears the gate, so it is revealed once (task F.2.1, WN9)") {
    engine::platform::detail::FullScreenReveal gate;
    gate.conceal(5);
    CHECK(gate.pending());
    CHECK(gate.onFullScreenChange(5) == 5U);
    CHECK_FALSE(gate.pending());
    CHECK(gate.onFullScreenChange(5) == 0U);
    CHECK(gate.onPump(1'000'000) == 0U);
}

TEST_CASE("only the concealed window's own full-screen event reveals it, and 0 is no window (task F.2.1, WN10)") {
    engine::platform::detail::FullScreenReveal gate;
    gate.conceal(5);
    CHECK(gate.onFullScreenChange(6) == 0U);
    CHECK(gate.onFullScreenChange(0) == 0U);
    CHECK(gate.pending());

    engine::platform::detail::FullScreenReveal fresh;
    fresh.conceal(0);
    CHECK_FALSE(fresh.pending());
    CHECK(fresh.onFullScreenChange(0) == 0U);
}

TEST_CASE("the fallback runs 3000 ms from the first pump, not from the conceal (task F.2.1, WN11)") {
    engine::platform::detail::FullScreenReveal gate;
    gate.conceal(5);
    CHECK(gate.onPump(10'000) == 0U);  // the first pump starts the clock
    CHECK(gate.onPump(12'999) == 0U);
    CHECK(gate.onPump(13'000) == 5U);
    CHECK_FALSE(gate.pending());
    CHECK(gate.onPump(20'000) == 0U);
}

TEST_CASE("a second conceal never replaces the pending one, and a new conceal restarts the clock (task F.2.1, WN12)") {
    engine::platform::detail::FullScreenReveal gate;
    gate.conceal(5);
    CHECK(gate.onPump(100) == 0U);
    gate.conceal(8);  // ignored: window 5 is still pending
    CHECK(gate.onFullScreenChange(8) == 0U);
    CHECK(gate.onFullScreenChange(5) == 5U);

    gate.conceal(8);
    CHECK(gate.onPump(5'100) == 0U);  // a fresh clock, started here
    CHECK(gate.onPump(8'100) == 8U);
}

TEST_CASE("only a shown full-screen window on the Cocoa driver is concealed (task F.2.1, WN13)") {
    using engine::platform::WindowConfig;
    using engine::platform::detail::concealsUntilFullScreen;
    CHECK(concealsUntilFullScreen(WindowConfig{.fullScreen = true}, "cocoa"));
    CHECK(concealsUntilFullScreen(WindowConfig{.fullScreen = true, .maximized = true}, "cocoa"));
    CHECK_FALSE(concealsUntilFullScreen(WindowConfig{.maximized = true}, "cocoa"));
    CHECK_FALSE(concealsUntilFullScreen(WindowConfig{.hidden = true, .fullScreen = true}, "cocoa"));
    CHECK_FALSE(concealsUntilFullScreen(WindowConfig{}, "cocoa"));
    for (const std::string_view driver : {"windows", "x11", "wayland", "dummy", ""}) {
        CHECK_FALSE(concealsUntilFullScreen(WindowConfig{.fullScreen = true}, driver));
    }
}

namespace {

// Comment-stripped source text (the render tests' helper): a token only in a comment satisfies no arm.
[[nodiscard]] std::string strippedSourceAt(std::string_view path) {
    std::ifstream file{std::string{path}};
    std::string out;
    std::string line;
    while (std::getline(file, line)) {
        const std::size_t comment = line.find("//");
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        out += line;
        out += '\n';
    }
    return out;
}

[[nodiscard]] std::size_t countOf(const std::string& haystack, std::string_view needle) {
    std::size_t count = 0;
    for (std::size_t at = haystack.find(needle); at != std::string::npos; at = haystack.find(needle, at + 1)) {
        ++count;
    }
    return count;
}

// The span of `text` from `from` up to (not including) `to`; empty when either anchor is missing.
[[nodiscard]] std::string spanBetween(const std::string& text, std::string_view from, std::string_view to) {
    const std::size_t begin = text.find(from);
    if (begin == std::string::npos) {
        return {};
    }
    const std::size_t end = text.find(to, begin);
    return end == std::string::npos ? std::string{} : text.substr(begin, end - begin);
}

// The statement holding `at`: from the `if (` before it to the `{` after it.
[[nodiscard]] std::string ifStatementAround(const std::string& text, std::size_t at) {
    const std::size_t open = text.rfind("if (", at);
    const std::size_t close = text.find('{', at);
    if (open == std::string::npos || close == std::string::npos) {
        return {};
    }
    return text.substr(open, close - open);
}

[[nodiscard]] bool has(const std::string& text, std::string_view needle) {
    return text.find(needle) != std::string::npos;
}

}  // namespace

TEST_CASE("platform.cpp conceals before the show, reveals on enter or leave, times a fallback (task F.2.1, WN14)") {
    const std::string source = strippedSourceAt(AERO_PLATFORM_INCLUDE_DIR "/../src/platform.cpp");
    REQUIRE_FALSE(source.empty());

    const std::string create = spanBetween(source, "Context::createWindow(", "Context::displays(");
    REQUIRE_FALSE(create.empty());
    CHECK(countOf(create, "SDL_SetWindowOpacity(w, 0.0F)") == 1U);
    const std::size_t opacityAt = create.find("SDL_SetWindowOpacity(w, 0.0F)");
    REQUIRE(opacityAt != std::string::npos);
    const std::string conceal = ifStatementAround(create, opacityAt);
    CHECK(has(conceal, "concealsUntilFullScreen(config,"));
    CHECK(has(conceal, "!fullScreenReveal->pending()"));
    const std::size_t recordAt = create.find("fullScreenReveal->conceal(");
    const std::size_t showAt = create.find("SDL_ShowWindow(w)");
    REQUIRE(recordAt != std::string::npos);
    REQUIRE(showAt != std::string::npos);
    CHECK(opacityAt < recordAt);
    CHECK(recordAt < showAt);

    const std::string pump = spanBetween(source, "Context::pollEvent(", "basePath()");
    REQUIRE_FALSE(pump.empty());
    const std::size_t fallbackAt = pump.find("fullScreenReveal->onPump(");
    const std::size_t loopAt = pump.find("SDL_PollEvent(");
    const std::size_t eventAt = pump.find("onFullScreenChange(e.window.windowID)");
    REQUIRE(fallbackAt != std::string::npos);
    REQUIRE(loopAt != std::string::npos);
    REQUIRE(eventAt != std::string::npos);
    CHECK(fallbackAt < loopAt);
    CHECK(loopAt < eventAt);
    const std::string reveal = ifStatementAround(pump, eventAt);
    CHECK(has(reveal, "SDL_EVENT_WINDOW_ENTER_FULLSCREEN"));
    CHECK(has(reveal, "SDL_EVENT_WINDOW_LEAVE_FULLSCREEN"));

    CHECK(countOf(source, "SDL_SetWindowOpacity(") == 2U);
    CHECK(countOf(source, "SDL_SetWindowOpacity(window, 1.0F)") == 1U);
}

TEST_CASE("platform.cpp reads the clock in milliseconds and warns only on the fallback reveal (task F.2.1, WN15)") {
    const std::string source = strippedSourceAt(AERO_PLATFORM_INCLUDE_DIR "/../src/platform.cpp");
    REQUIRE_FALSE(source.empty());
    const std::string pump = spanBetween(source, "Context::pollEvent(", "basePath()");
    REQUIRE_FALSE(pump.empty());

    // The fallback is timed in milliseconds (3000 ms), so SDL_GetTicks, not the nanosecond clock; and it reveals with
    // the warning, so makeOpaque's second argument is true.
    CHECK(countOf(pump, "makeOpaque(fullScreenReveal->onPump(SDL_GetTicks()), true);") == 1U);
    CHECK(countOf(pump, "onPump(") == 1U);
    CHECK_FALSE(has(pump, "SDL_GetTicksNS"));

    // The event reveal is the normal path and logs nothing, so its second argument is false.
    CHECK(countOf(pump, "makeOpaque(fullScreenReveal->onFullScreenChange(e.window.windowID), false);") == 1U);
    CHECK(countOf(pump, "onFullScreenChange(") == 1U);
}

TEST_CASE(
    "each of the five SDL drop events reaches its own EventType with its window and position (task F.3.1, WN16)") {
    engine::platform::Context ctx{{.headless = true}};
    struct Row {
        SDL_EventType sdl;
        engine::platform::EventType type;
    };
    const std::array<Row, 5> rows{Row{SDL_EVENT_DROP_BEGIN, engine::platform::EventType::DropBegin},
                                  Row{SDL_EVENT_DROP_POSITION, engine::platform::EventType::DropPosition},
                                  Row{SDL_EVENT_DROP_FILE, engine::platform::EventType::DropFile},
                                  Row{SDL_EVENT_DROP_TEXT, engine::platform::EventType::DropText},
                                  Row{SDL_EVENT_DROP_COMPLETE, engine::platform::EventType::DropComplete}};
    for (const Row& row : rows) {
        CAPTURE(static_cast<int>(row.type));
        SDL_Event e{};
        e.type = row.sdl;
        e.drop.windowID = 9;
        e.drop.x = 150.5F;
        e.drop.y = 100.25F;
        auto ev = roundTrip(ctx, e);
        REQUIRE(ev.has_value());
        CHECK(ev->type == row.type);
        CHECK(ev->window.value == 9);
        CHECK(ev->drop.x == doctest::Approx(150.5F));
        CHECK(ev->drop.y == doctest::Approx(100.25F));
    }
}

TEST_CASE("the Context keeps a copy of a dropped path that outlives the pushed buffer (task F.3.1, WN17)") {
    engine::platform::Context ctx{{.headless = true}};
    const std::string original = "/tmp/aero drop/\xC3\xBCn\xC3\xAF.glb";
    auto* buffer = new char[original.size() + 1U];
    std::copy(original.begin(), original.end(), buffer);
    buffer[original.size()] = '\0';

    SDL_Event e{};
    e.type = SDL_EVENT_DROP_FILE;
    e.drop.windowID = 3;
    e.drop.data = buffer;
    auto ev = roundTrip(ctx, e);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::DropFile);
    std::fill(buffer, buffer + original.size(), 'X');  // the backend frees or reuses its own copy at the next poll
    CHECK(ctx.droppedText() == original);
    delete[] buffer;  // under ASan a Context that kept this pointer reads freed memory on the next line
    CHECK(ctx.droppedText() == original);
}

TEST_CASE("a dropped path is offered with its own event only (task F.3.1, WN18)") {
    engine::platform::Context ctx{{.headless = true}};
    const auto pushDrop = [&ctx](SDL_EventType type, const char* data) {
        SDL_Event e{};
        e.type = type;
        e.drop.windowID = 3;
        e.drop.data = data;
        return roundTrip(ctx, e);
    };

    auto file = pushDrop(SDL_EVENT_DROP_FILE, "/tmp/a.glb");
    REQUIRE(file.has_value());
    CHECK(ctx.droppedText() == "/tmp/a.glb");
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_GAINED;
    focus.window.windowID = 3;
    auto next = roundTrip(ctx, focus);
    REQUIRE(next.has_value());
    CHECK(next->type == engine::platform::EventType::WindowFocusGained);
    CHECK(ctx.droppedText().empty());

    auto text = pushDrop(SDL_EVENT_DROP_TEXT, "some dropped text");
    REQUIRE(text.has_value());
    CHECK(text->type == engine::platform::EventType::DropText);
    CHECK(ctx.droppedText() == "some dropped text");

    auto none = pushDrop(SDL_EVENT_DROP_FILE, nullptr);
    REQUIRE(none.has_value());
    CHECK(none->type == engine::platform::EventType::DropFile);
    CHECK(ctx.droppedText().empty());

    pushDrop(SDL_EVENT_DROP_FILE, "/tmp/b.glb");
    REQUIRE(ctx.droppedText() == "/tmp/b.glb");
    engine::platform::Event drained;
    CHECK_FALSE(ctx.pollEvent(drained));  // a poll that returns false offers nothing
    CHECK(ctx.droppedText().empty());
}

TEST_CASE("a drag in flight never moves the game-facing mouse state (task F.3.1, WN19)") {
    engine::platform::Context ctx{{.headless = true}};
    SDL_Event motion{};
    motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.x = 10.0F;
    motion.motion.y = 20.0F;
    auto moved = roundTrip(ctx, motion);
    REQUIRE(moved.has_value());
    REQUIRE(ctx.input().mousePosition().x == doctest::Approx(10.0F));

    for (const SDL_EventType type : {SDL_EVENT_DROP_BEGIN, SDL_EVENT_DROP_POSITION, SDL_EVENT_DROP_COMPLETE}) {
        SDL_Event e{};
        e.type = type;
        e.drop.x = 300.0F;
        e.drop.y = 400.0F;
        auto ev = roundTrip(ctx, e);
        REQUIRE(ev.has_value());
    }
    CHECK(ctx.input().mousePosition().x == doctest::Approx(10.0F));
    CHECK(ctx.input().mousePosition().y == doctest::Approx(20.0F));
    for (std::size_t b = 0; b < static_cast<std::size_t>(engine::platform::MouseButton::Count); ++b) {
        CHECK_FALSE(ctx.input().mouseButtonDown(static_cast<engine::platform::MouseButton>(b)));
    }
}

TEST_CASE("the system's mouse button is the OS's answer, not the events this app received (task F.3.1, WN20)") {
    engine::platform::Context ctx{{.headless = true}};
    CHECK_FALSE(ctx.systemMouseButtonHeld());

    SDL_Event press{};
    press.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    press.button.windowID = 3;
    press.button.which = 1;
    press.button.button = SDL_BUTTON_LEFT;
    press.button.down = true;
    press.button.clicks = 1;
    auto ev = roundTrip(ctx, press);
    REQUIRE(ev.has_value());
    CHECK(ev->type == engine::platform::EventType::MouseButtonDown);
    // Anti-vacuity: the folded input state does see the press, so the query below is a different answer.
    REQUIRE(ctx.input().mouseButtonDown(engine::platform::MouseButton::Left));
    CHECK_FALSE(ctx.systemMouseButtonHeld());
}

TEST_CASE("the system's mouse button query cannot throw, so the event pump may call it freely (task F.3.1, WN22)") {
    engine::platform::Context ctx{{.headless = true}};
    // THE MISTAKE: the query declared without noexcept, so a caller's own noexcept wrapper starts to terminate on a
    // throw that was never meant to exist. The operator reads the declaration, never calls the function.
    CHECK(noexcept(ctx.systemMouseButtonHeld()));
    const engine::platform::Context& view = ctx;
    CHECK(noexcept(view.systemMouseButtonHeld()));
}

TEST_CASE("an inert Context, one whose video init failed, reports no mouse button held (task F.3.1, WN23)") {
    // The environment names a video driver SDL does not have, so SDL_Init(VIDEO) fails and the Context stays inert
    // (D10). A non-headless Context leaves the hint alone, so the variable decides.
    REQUIRE(SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "aero_no_such_video_driver", 1) == 0);
    bool held = true;
    bool inert = false;
    {
        engine::platform::Context ctx{{.headless = false}};
        inert = ctx.displays().empty();
        held = ctx.systemMouseButtonHeld();
    }
    REQUIRE(SDL_unsetenv_unsafe("SDL_VIDEO_DRIVER") == 0);
    REQUIRE(inert);  // anti-vacuity: the Context really was inert, so the answer below is the inert guard's
    CHECK_FALSE(held);
}

TEST_CASE("platform.cpp asks SDL for the global mouse state, guarded before the assert (task F.3.1, WN21)") {
    const std::string source = strippedSourceAt(AERO_PLATFORM_INCLUDE_DIR "/../src/platform.cpp");
    REQUIRE_FALSE(source.empty());
    CHECK(countOf(source, "SDL_GetGlobalMouseState(") == 1);
    CHECK(countOf(source, "SDL_GetMouseState(") == 0);

    const std::size_t displays = source.find("Context::displays(");
    const std::size_t query = source.find("Context::systemMouseButtonHeld(");
    const std::size_t pump = source.find("Context::pollEvent(");
    REQUIRE(displays != std::string::npos);
    REQUIRE(query != std::string::npos);
    REQUIRE(pump != std::string::npos);
    CHECK(displays < query);
    CHECK(query < pump);

    const std::string body = spanBetween(source, "Context::systemMouseButtonHeld(", "Context::pollEvent(");
    CHECK(has(body, "SDL_GetGlobalMouseState(nullptr, nullptr)"));
    CHECK_FALSE(has(body, "inputState"));
    const std::size_t guard = body.find("if (!initialized)");
    const std::size_t check = body.find("assert(");
    REQUIRE(guard != std::string::npos);
    REQUIRE(check != std::string::npos);
    CHECK(guard < check);
}
