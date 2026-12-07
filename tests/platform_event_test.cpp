#include <aero/platform/platform.hpp>

#include <SDL3/SDL.h>  // WHITE-BOX: this TU drives the backend directly to inject events.
#include <doctest/doctest.h>

#include <array>
#include <optional>
#include <ostream>  // MSVC: a CHECK over a std::string_view needs the complete std::ostream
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
