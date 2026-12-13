#include <aero/core/log.hpp>
#include <aero/core/profiler.hpp>
#include <aero/platform/context.hpp>
#include <aero/platform/event.hpp>
#include <aero/platform/internal/native_event.hpp>
#include <aero/platform/internal/native_window.hpp>
#include <aero/platform/window.hpp>

#include "full_screen_reveal.hpp"

#include <SDL3/SDL.h>  // the ONLY place SDL is included in engine/ (boundary rule)

#include <algorithm>
#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace engine::platform {
namespace {

// One-per-process guard (D3). SDL_Quit is a GLOBAL teardown, so a second Context whose dtor runs
// first would pull SDL out from under the first. The ASSERT is debug-only; the counter itself is
// maintained in every config so it stays balanced — one relaxed atomic per construct/destruct.
std::atomic<int> liveContexts{0};

std::string_view videoDriverName() noexcept {
    const char* name = SDL_GetCurrentVideoDriver();  // NULL only before video init
    return name != nullptr ? std::string_view{name} : std::string_view{};
}

// Makes a concealed window opaque again (task F.2.1). 0 is nothing to do; a window already destroyed is skipped.
void makeOpaque(std::uint32_t windowId, bool fallback) {
    if (windowId == 0) {
        return;
    }
    SDL_Window* const window = SDL_GetWindowFromID(windowId);
    if (window == nullptr) {
        return;
    }
    if (!SDL_SetWindowOpacity(window, 1.0F)) {
        AERO_LOG_ERROR("platform: window {} could not be made opaque: {}", windowId, SDL_GetError());
        return;
    }
    if (fallback) {
        AERO_LOG_WARN("platform: window {} did not enter full screen within {} ms of the first event pump", windowId,
                      detail::FULL_SCREEN_REVEAL_FALLBACK_MS);
    }
}

// These pin the engine-side Key contiguity that fromScancode's offset math relies on: reorder Key and
// the build fails HERE, rather than silently mis-mapping a run of keys.
static_assert(static_cast<int>(Key::Z) - static_cast<int>(Key::A) == 25);
static_assert(static_cast<int>(Key::Num9) - static_cast<int>(Key::Num1) == 8);
static_assert(static_cast<int>(Key::F12) - static_cast<int>(Key::F1) == 11);
static_assert(static_cast<int>(Key::Kp9) - static_cast<int>(Key::Kp1) == 8);

// SDL physical scancode -> engine Key (D1/D9). SDL's contiguous runs map by offset; the irregular keys
// are explicit. An unmapped scancode returns Key::Unknown, and translate() drops that event.
Key fromScancode(SDL_Scancode sc) {
    if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) {
        return static_cast<Key>(static_cast<int>(Key::A) + (sc - SDL_SCANCODE_A));
    }
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) {  // SDL orders 1..9 then 0
        return static_cast<Key>(static_cast<int>(Key::Num1) + (sc - SDL_SCANCODE_1));
    }
    if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) {
        return static_cast<Key>(static_cast<int>(Key::F1) + (sc - SDL_SCANCODE_F1));
    }
    if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) {  // SDL orders KP_1..KP_9 then KP_0
        return static_cast<Key>(static_cast<int>(Key::Kp1) + (sc - SDL_SCANCODE_KP_1));
    }
    switch (sc) {
        case SDL_SCANCODE_0:
            return Key::Num0;
        case SDL_SCANCODE_KP_0:
            return Key::Kp0;
        case SDL_SCANCODE_RETURN:
            return Key::Enter;
        case SDL_SCANCODE_ESCAPE:
            return Key::Escape;
        case SDL_SCANCODE_BACKSPACE:
            return Key::Backspace;
        case SDL_SCANCODE_TAB:
            return Key::Tab;
        case SDL_SCANCODE_SPACE:
            return Key::Space;
        case SDL_SCANCODE_DELETE:
            return Key::Delete;
        case SDL_SCANCODE_INSERT:
            return Key::Insert;
        case SDL_SCANCODE_HOME:
            return Key::Home;
        case SDL_SCANCODE_END:
            return Key::End;
        case SDL_SCANCODE_PAGEUP:
            return Key::PageUp;
        case SDL_SCANCODE_PAGEDOWN:
            return Key::PageDown;
        case SDL_SCANCODE_LEFT:
            return Key::Left;
        case SDL_SCANCODE_RIGHT:
            return Key::Right;
        case SDL_SCANCODE_UP:
            return Key::Up;
        case SDL_SCANCODE_DOWN:
            return Key::Down;
        case SDL_SCANCODE_LSHIFT:
            return Key::LeftShift;
        case SDL_SCANCODE_RSHIFT:
            return Key::RightShift;
        case SDL_SCANCODE_LCTRL:
            return Key::LeftCtrl;
        case SDL_SCANCODE_RCTRL:
            return Key::RightCtrl;
        case SDL_SCANCODE_LALT:
            return Key::LeftAlt;
        case SDL_SCANCODE_RALT:
            return Key::RightAlt;
        case SDL_SCANCODE_LGUI:
            return Key::LeftGui;
        case SDL_SCANCODE_RGUI:
            return Key::RightGui;
        case SDL_SCANCODE_CAPSLOCK:
            return Key::CapsLock;
        case SDL_SCANCODE_MINUS:
            return Key::Minus;
        case SDL_SCANCODE_EQUALS:
            return Key::Equals;
        case SDL_SCANCODE_LEFTBRACKET:
            return Key::LeftBracket;
        case SDL_SCANCODE_RIGHTBRACKET:
            return Key::RightBracket;
        case SDL_SCANCODE_BACKSLASH:
            return Key::Backslash;
        case SDL_SCANCODE_SEMICOLON:
            return Key::Semicolon;
        case SDL_SCANCODE_APOSTROPHE:
            return Key::Apostrophe;
        case SDL_SCANCODE_GRAVE:
            return Key::Grave;
        case SDL_SCANCODE_COMMA:
            return Key::Comma;
        case SDL_SCANCODE_PERIOD:
            return Key::Period;
        case SDL_SCANCODE_SLASH:
            return Key::Slash;
        case SDL_SCANCODE_KP_ENTER:
            return Key::KpEnter;
        case SDL_SCANCODE_KP_PLUS:
            return Key::KpPlus;
        case SDL_SCANCODE_KP_MINUS:
            return Key::KpMinus;
        case SDL_SCANCODE_KP_MULTIPLY:
            return Key::KpMultiply;
        case SDL_SCANCODE_KP_DIVIDE:
            return Key::KpDivide;
        case SDL_SCANCODE_KP_PERIOD:
            return Key::KpPeriod;
        case SDL_SCANCODE_PRINTSCREEN:
            return Key::PrintScreen;
        case SDL_SCANCODE_SCROLLLOCK:
            return Key::ScrollLock;
        case SDL_SCANCODE_PAUSE:
            return Key::Pause;
        default:
            return Key::Unknown;
    }
}

// SDL mouse button -> engine MouseButton. Explicit: SDL's MIDDLE==2 and RIGHT==3, so an arithmetic
// (button-1) map would swap them. An unknown button returns MouseButton::Count (event dropped).
MouseButton fromSdlButton(std::uint8_t button) {
    switch (button) {
        case SDL_BUTTON_LEFT:
            return MouseButton::Left;
        case SDL_BUTTON_RIGHT:
            return MouseButton::Right;
        case SDL_BUTTON_MIDDLE:
            return MouseButton::Middle;
        case SDL_BUTTON_X1:
            return MouseButton::X1;
        case SDL_BUTTON_X2:
            return MouseButton::X2;
        default:
            return MouseButton::Count;
    }
}

// SDL gamepad button -> engine GamepadButton, one case per enumerator in SDL's order (SDL_gamepad.h:152-182).
// Explicit like fromSdlButton: SDL's numbering is the backend's, not a contract. Unknown returns Count (dropped).
GamepadButton fromSdlGamepadButton(Uint8 button) {
    switch (button) {
        case SDL_GAMEPAD_BUTTON_SOUTH:
            return GamepadButton::South;
        case SDL_GAMEPAD_BUTTON_EAST:
            return GamepadButton::East;
        case SDL_GAMEPAD_BUTTON_WEST:
            return GamepadButton::West;
        case SDL_GAMEPAD_BUTTON_NORTH:
            return GamepadButton::North;
        case SDL_GAMEPAD_BUTTON_BACK:
            return GamepadButton::Back;
        case SDL_GAMEPAD_BUTTON_GUIDE:
            return GamepadButton::Guide;
        case SDL_GAMEPAD_BUTTON_START:
            return GamepadButton::Start;
        case SDL_GAMEPAD_BUTTON_LEFT_STICK:
            return GamepadButton::LeftStick;
        case SDL_GAMEPAD_BUTTON_RIGHT_STICK:
            return GamepadButton::RightStick;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
            return GamepadButton::LeftShoulder;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
            return GamepadButton::RightShoulder;
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            return GamepadButton::DpadUp;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            return GamepadButton::DpadDown;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
            return GamepadButton::DpadLeft;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
            return GamepadButton::DpadRight;
        case SDL_GAMEPAD_BUTTON_MISC1:
            return GamepadButton::Misc1;
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE1:
            return GamepadButton::RightPaddle1;
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE1:
            return GamepadButton::LeftPaddle1;
        case SDL_GAMEPAD_BUTTON_RIGHT_PADDLE2:
            return GamepadButton::RightPaddle2;
        case SDL_GAMEPAD_BUTTON_LEFT_PADDLE2:
            return GamepadButton::LeftPaddle2;
        case SDL_GAMEPAD_BUTTON_TOUCHPAD:
            return GamepadButton::Touchpad;
        case SDL_GAMEPAD_BUTTON_MISC2:
            return GamepadButton::Misc2;
        case SDL_GAMEPAD_BUTTON_MISC3:
            return GamepadButton::Misc3;
        case SDL_GAMEPAD_BUTTON_MISC4:
            return GamepadButton::Misc4;
        case SDL_GAMEPAD_BUTTON_MISC5:
            return GamepadButton::Misc5;
        case SDL_GAMEPAD_BUTTON_MISC6:
            return GamepadButton::Misc6;
        default:
            return GamepadButton::Count;
    }
}

// SDL gamepad axis -> engine GamepadAxis, explicit for the same reason. Unknown returns Count (dropped).
GamepadAxis fromSdlGamepadAxis(Uint8 axis) {
    switch (axis) {
        case SDL_GAMEPAD_AXIS_LEFTX:
            return GamepadAxis::LeftX;
        case SDL_GAMEPAD_AXIS_LEFTY:
            return GamepadAxis::LeftY;
        case SDL_GAMEPAD_AXIS_RIGHTX:
            return GamepadAxis::RightX;
        case SDL_GAMEPAD_AXIS_RIGHTY:
            return GamepadAxis::RightY;
        case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
            return GamepadAxis::LeftTrigger;
        case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
            return GamepadAxis::RightTrigger;
        default:
            return GamepadAxis::Count;
    }
}

// VirtualOnly (task 4.4.3): refuse every real device and skip the slow drivers, so only a virtual pad connects.
// SDL_HINT_OVERRIDE beats an environment variable (SDL_hints.c:106-109), so a shell cannot let a real pad into a
// test. SDL_Quit clears every hint, so this runs on every construction, before SDL_Init.
void setOverrideHint(const char* name, const char* value) {
    if (!SDL_SetHintWithPriority(name, value, SDL_HINT_OVERRIDE)) {
        AERO_LOG_WARN("platform: could not set hint {}", name);
    }
}
void setVirtualOnlyHints() {
    // USB VID 0xFFFF is unassigned; every real driver asks SDL_ShouldIgnoreJoystick, which then refuses everything.
    setOverrideHint(SDL_HINT_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT, "0xFFFF/0xFFFF");
    setOverrideHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    setOverrideHint(SDL_HINT_JOYSTICK_IOKIT, "0");
    setOverrideHint(SDL_HINT_JOYSTICK_MFI, "0");
    setOverrideHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");  // skips the DirectInput init SDL warns can take a minute
}

// SDL modifier bitmask -> engine KeyMods. Accumulate in `unsigned` and narrow once (a per-bit `|=`
// on a uint16 would trip bugprone-narrowing-conversions under --warnings-as-errors).
KeyMods fromSdlMod(SDL_Keymod mod) {
    unsigned bits = 0;
    auto set = [&](SDL_Keymod sdlBit, KeyMod engineBit) {
        if ((mod & sdlBit) != 0) {
            bits |= static_cast<unsigned>(engineBit);
        }
    };
    set(SDL_KMOD_LSHIFT, KeyMod::LeftShift);
    set(SDL_KMOD_RSHIFT, KeyMod::RightShift);
    set(SDL_KMOD_LCTRL, KeyMod::LeftCtrl);
    set(SDL_KMOD_RCTRL, KeyMod::RightCtrl);
    set(SDL_KMOD_LALT, KeyMod::LeftAlt);
    set(SDL_KMOD_RALT, KeyMod::RightAlt);
    set(SDL_KMOD_LGUI, KeyMod::LeftGui);
    set(SDL_KMOD_RGUI, KeyMod::RightGui);
    set(SDL_KMOD_CAPS, KeyMod::CapsLock);
    set(SDL_KMOD_NUM, KeyMod::NumLock);
    return KeyMods{static_cast<std::uint16_t>(bits)};
}

// SDL → engine translation. Returns nullopt for events not modeled (they are drained and dropped by
// the caller). Reads the flattened SDL3 window-event fields: e.window.{windowID,data1,data2}
// (verified SDL_events.h:142-152; SDL_EVENT_WINDOW_RESIZED reports "data1xdata2"). Event is a tagged
// union (task 0.3.2), so every case builds the event field-by-field rather than via aggregate {,,,}.
std::optional<Event> translate(const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_QUIT: {
            Event ev;
            ev.type = EventType::Quit;
            return ev;
        }
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: {
            Event ev;
            ev.type = EventType::WindowClose;
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        case SDL_EVENT_WINDOW_RESIZED: {
            Event ev;
            ev.type = EventType::WindowResized;
            ev.window = WindowId{e.window.windowID};
            ev.size = WindowSize{e.window.data1, e.window.data2};  // logical/points
            return ev;
        }
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
            Event ev;
            ev.type = EventType::WindowPixelSizeChanged;
            ev.window = WindowId{e.window.windowID};
            ev.size = WindowSize{e.window.data1, e.window.data2};  // framebuffer/pixels
            return ev;
        }
        case SDL_EVENT_WINDOW_MOVED: {
            Event ev;
            ev.type = EventType::WindowMoved;
            ev.window = WindowId{e.window.windowID};
            ev.position = WindowPosition{e.window.data1, e.window.data2};
            return ev;
        }
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
        case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN: {
            Event ev;
            if (e.type == SDL_EVENT_WINDOW_MAXIMIZED) {
                ev.type = EventType::WindowMaximized;
            } else {
                ev.type = (e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) ? EventType::WindowEnteredFullScreen
                                                                        : EventType::WindowLeftFullScreen;
            }
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        case SDL_EVENT_WINDOW_FOCUS_GAINED: {
            Event ev;
            ev.type = EventType::WindowFocusGained;
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        case SDL_EVENT_WINDOW_FOCUS_LOST: {
            Event ev;
            ev.type = EventType::WindowFocusLost;
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        case SDL_EVENT_WINDOW_MINIMIZED: {
            Event ev;
            ev.type = EventType::WindowMinimized;
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        case SDL_EVENT_WINDOW_RESTORED: {
            Event ev;
            ev.type = EventType::WindowRestored;
            ev.window = WindowId{e.window.windowID};
            return ev;
        }
        // ---- input (task 0.3.2) ----
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const Key code = fromScancode(e.key.scancode);
            if (code == Key::Unknown) {
                return std::nullopt;  // physical key outside the curated set — dropped (D9)
            }
            Event ev;
            ev.type = (e.type == SDL_EVENT_KEY_DOWN) ? EventType::KeyDown : EventType::KeyUp;
            ev.window = WindowId{e.key.windowID};
            ev.key = KeyData{code, fromSdlMod(e.key.mod), e.key.repeat};
            return ev;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            Event ev;
            ev.type = EventType::MouseMoved;
            ev.window = WindowId{e.motion.windowID};
            ev.mouseMotion = MouseMotionData{e.motion.x, e.motion.y, e.motion.xrel, e.motion.yrel};
            return ev;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            const MouseButton button = fromSdlButton(e.button.button);
            if (button == MouseButton::Count) {
                return std::nullopt;  // button outside Left/Right/Middle/X1/X2 — dropped
            }
            Event ev;
            ev.type = (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) ? EventType::MouseButtonDown : EventType::MouseButtonUp;
            ev.window = WindowId{e.button.windowID};
            ev.mouseButton = MouseButtonData{button, e.button.x, e.button.y, e.button.clicks};
            return ev;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            float x = e.wheel.x;
            float y = e.wheel.y;
            if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {  // natural scrolling: undo the flip (D14)
                x = -x;
                y = -y;
            }
            Event ev;
            ev.type = EventType::MouseWheel;
            ev.window = WindowId{e.wheel.windowID};
            ev.mouseWheel = MouseWheelData{x, y};
            return ev;
        }
        // ---- file drops (task F.3.1): pollEvent copies the path of a DROP_FILE / DROP_TEXT ----
        case SDL_EVENT_DROP_BEGIN:
        case SDL_EVENT_DROP_POSITION:
        case SDL_EVENT_DROP_FILE:
        case SDL_EVENT_DROP_TEXT:
        case SDL_EVENT_DROP_COMPLETE: {
            Event ev;
            switch (e.type) {
                case SDL_EVENT_DROP_BEGIN:
                    ev.type = EventType::DropBegin;
                    break;
                case SDL_EVENT_DROP_POSITION:
                    ev.type = EventType::DropPosition;
                    break;
                case SDL_EVENT_DROP_FILE:
                    ev.type = EventType::DropFile;
                    break;
                case SDL_EVENT_DROP_TEXT:
                    ev.type = EventType::DropText;
                    break;
                default:
                    ev.type = EventType::DropComplete;
                    break;
            }
            ev.window = WindowId{e.drop.windowID};
            ev.drop = DropData{e.drop.x, e.drop.y};
            return ev;
        }
        default:
            return std::nullopt;  // still-unmodeled events (display, text…) are drained, dropped
    }
}

SDL_WindowFlags toFlags(const WindowConfig& cfg) {
    SDL_WindowFlags flags = 0;
    if (cfg.resizable) {
        flags |= SDL_WINDOW_RESIZABLE;
    }
    if (cfg.highDpi) {
        flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
    }
    if (cfg.hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    return flags;
}

}  // namespace

// ---- Window::Impl + methods -----------------------------------------------------------------

struct Window::Impl {
    SDL_Window* window = nullptr;

    // Cleanup lives HERE, not in ~Window: the resource is owned by Impl, so Impl must be the one to
    // release it. Putting cleanup in ~Window instead left the defaulted move-assignment operator
    // broken — unique_ptr<Impl>'s move-assign destroys the LHS Impl via its (trivial) deleter
    // without ever calling ~Window on it, orphaning the overwritten SDL_Window. With cleanup here,
    // that same unique_ptr destruction runs ~Impl -> SDL_DestroyWindow correctly.
    ~Impl() {
        if (window != nullptr) {
            SDL_DestroyWindow(window);
        }
    }
};

Window::Window(std::unique_ptr<Impl> impl) noexcept : impl(std::move(impl)) {}
Window::Window(Window&&) noexcept = default;
Window& Window::operator=(Window&&) noexcept = default;
// A moved-from Window holds a null impl (unique_ptr's moved-from state), so ~Impl never runs for it
// — no double-free.
Window::~Window() = default;

WindowId Window::id() const noexcept { return WindowId{SDL_GetWindowID(impl->window)}; }

WindowSize Window::size() const {
    WindowSize s;
    SDL_GetWindowSize(impl->window, &s.width, &s.height);  // logical/points
    return s;
}

WindowSize Window::pixelSize() const {
    WindowSize s;
    SDL_GetWindowSizeInPixels(impl->window, &s.width, &s.height);  // framebuffer/pixels (HiDPI)
    return s;
}

void Window::setTitle(std::string_view title) {
    // std::string_view is not guaranteed NUL-terminated; SDL wants a C string, so materialize one.
    SDL_SetWindowTitle(impl->window, std::string(title).c_str());
}
void Window::setSize(std::int32_t width, std::int32_t height) { SDL_SetWindowSize(impl->window, width, height); }
void Window::show() { SDL_ShowWindow(impl->window); }
void Window::hide() { SDL_HideWindow(impl->window); }

WindowPosition Window::position() const {
    WindowPosition p;
    SDL_GetWindowPosition(impl->window, &p.x, &p.y);
    return p;
}

void Window::setPosition(std::int32_t x, std::int32_t y) { SDL_SetWindowPosition(impl->window, x, y); }

WindowSize Window::minimumSize() const {
    WindowSize s;
    SDL_GetWindowMinimumSize(impl->window, &s.width, &s.height);
    return s;
}

void Window::setMinimumSize(std::int32_t width, std::int32_t height) {
    SDL_SetWindowMinimumSize(impl->window, std::max(0, width), std::max(0, height));  // SDL refuses a negative
}

void Window::setFullScreen(bool fullScreen) { SDL_SetWindowFullscreen(impl->window, fullScreen); }

bool Window::fullScreen() const { return (SDL_GetWindowFlags(impl->window) & SDL_WINDOW_FULLSCREEN) != 0U; }

bool Window::maximized() const { return (SDL_GetWindowFlags(impl->window) & SDL_WINDOW_MAXIMIZED) != 0U; }

// The native-window seam (task 0.4.2): hands engine::rhi's backend TU the SDL_Window* it needs for
// SDL_ClaimWindowForGPUDevice, without widening window.hpp's public surface. window.impl->window is
// never null on a live (not moved-from) Window — the caller contract every other Window member shares.
SDL_Window* internal::NativeWindowAccessor::get(const Window& window) noexcept { return window.impl->window; }

// The raw-event observer seam (task 2.1.1): lets the editor's ImGui SDL3 backend see every raw
// event pollEvent would otherwise translate-and-discard. Void-based (no SDL type crosses even this
// internal header) — the fire site lives in pollEvent below, before translate/discard.
void internal::RawEventAccessor::setRawEventSink(Context& ctx, void (*sink)(void*, const void*), void* user) noexcept {
    ctx.rawEventSink = sink;
    ctx.rawEventSinkUser = user;
}

// ---- Context::GamepadTable ------------------------------------------------------------------
// The gamepad slots (task 4.4.3). Four player slots hold the pads the Context opened; a pad that arrives with every
// slot taken waits in a queue, oldest first, and is never opened. No SDL_JoystickID or SDL_Gamepad* leaves this file.

struct Context::GamepadTable {
    struct Slot {
        SDL_JoystickID id = 0;
        SDL_Gamepad* pad = nullptr;  // nullptr: the slot is free
    };
    std::array<Slot, MAX_GAMEPADS> slots{};
    std::vector<SDL_JoystickID> waiting;  // pads with no slot, oldest first; never opened

    GamepadTable() = default;
    GamepadTable(const GamepadTable&) = delete;
    GamepadTable& operator=(const GamepadTable&) = delete;
    GamepadTable(GamepadTable&&) = delete;
    GamepadTable& operator=(GamepadTable&&) = delete;
    ~GamepadTable() {
        for (const Slot& slot : slots) {
            if (slot.pad != nullptr) {
                SDL_CloseGamepad(slot.pad);
            }
        }
    }

    // MAX_GAMEPADS when the id holds no slot.
    [[nodiscard]] std::size_t slotOf(SDL_JoystickID id) const noexcept {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].pad != nullptr && slots[i].id == id) {
                return i;
            }
        }
        return MAX_GAMEPADS;
    }
    // MAX_GAMEPADS when every slot is taken.
    [[nodiscard]] std::size_t lowestFreeSlot() const noexcept {
        for (std::size_t i = 0; i < slots.size(); ++i) {
            if (slots[i].pad == nullptr) {
                return i;
            }
        }
        return MAX_GAMEPADS;
    }
    [[nodiscard]] bool isWaiting(SDL_JoystickID id) const noexcept {
        return std::find(waiting.begin(), waiting.end(), id) != waiting.end();
    }

    // Opens `id` into the free slot `slot`. A failed open is one WARN and leaves the slot free.
    std::optional<Event> open(SDL_JoystickID id, std::size_t slot) {
        SDL_Gamepad* pad = SDL_OpenGamepad(id);
        if (pad == nullptr) {
            AERO_LOG_WARN("platform: gamepad {} could not be opened: {}", id, SDL_GetError());
            return std::nullopt;
        }
        slots[slot] = Slot{id, pad};
        Event ev;
        ev.type = EventType::GamepadConnected;
        ev.gamepad = GamepadDeviceData{static_cast<std::uint8_t>(slot)};
        return ev;
    }

    std::optional<Event> onAdded(SDL_JoystickID id) {
        if (slotOf(id) != MAX_GAMEPADS || isWaiting(id)) {
            return std::nullopt;
        }
        const std::size_t slot = lowestFreeSlot();
        if (slot == MAX_GAMEPADS) {
            waiting.push_back(id);
            return std::nullopt;
        }
        return open(id, slot);
    }

    std::optional<Event> onRemoved(SDL_JoystickID id) {
        const std::size_t slot = slotOf(id);
        if (slot == MAX_GAMEPADS) {
            waiting.erase(std::remove(waiting.begin(), waiting.end(), id), waiting.end());
            return std::nullopt;
        }
        SDL_CloseGamepad(slots[slot].pad);
        slots[slot] = Slot{};
        Event ev;
        ev.type = EventType::GamepadDisconnected;
        ev.gamepad = GamepadDeviceData{static_cast<std::uint8_t>(slot)};
        return ev;
    }

    // Gamepad events only; nullopt for every other type.
    std::optional<Event> translate(const SDL_Event& e) {
        switch (e.type) {
            case SDL_EVENT_GAMEPAD_ADDED:
                return onAdded(e.gdevice.which);
            case SDL_EVENT_GAMEPAD_REMOVED:
                return onRemoved(e.gdevice.which);
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP: {
                const std::size_t slot = slotOf(e.gbutton.which);
                const GamepadButton button = fromSdlGamepadButton(e.gbutton.button);
                if (slot == MAX_GAMEPADS || button == GamepadButton::Count) {
                    return std::nullopt;  // an unslotted pad, or a button outside the modeled set
                }
                Event ev;
                ev.type = (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) ? EventType::GamepadButtonDown
                                                                    : EventType::GamepadButtonUp;
                ev.gamepadButton = GamepadButtonData{static_cast<std::uint8_t>(slot), button};
                return ev;
            }
            case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
                const std::size_t slot = slotOf(e.gaxis.which);
                const GamepadAxis axis = fromSdlGamepadAxis(e.gaxis.axis);
                if (slot == MAX_GAMEPADS || axis == GamepadAxis::Count) {
                    return std::nullopt;
                }
                Event ev;
                ev.type = EventType::GamepadAxisMoved;
                ev.gamepadAxis = GamepadAxisData{static_cast<std::uint8_t>(slot), axis, e.gaxis.value};
                return ev;
            }
            default:
                return std::nullopt;  // REMAPPED, touchpad, sensor, UPDATE_COMPLETE, the joystick events
        }
    }

    // While a pad waits and a slot is free, the pad that has waited longest takes the lowest free slot. A pad that
    // fails to open is dropped from the queue after its WARN and the next one is tried.
    bool promoteWaiting(Event& out) {
        while (!waiting.empty()) {
            const std::size_t slot = lowestFreeSlot();
            if (slot == MAX_GAMEPADS) {
                return false;
            }
            const SDL_JoystickID id = waiting.front();
            waiting.erase(waiting.begin());
            if (std::optional<Event> ev = open(id, slot)) {
                out = *ev;
                return true;
            }
        }
        return false;
    }
};

// ---- Context --------------------------------------------------------------------------------

Context::Context(const ContextConfig& config) {
    // NOT assert(fetch_add()==0): a side effect inside assert() vanishes under NDEBUG. Run the
    // counter always, fire the assert (debug-only) on the runtime result — the ~JobGraph idiom.
    if (liveContexts.fetch_add(1, std::memory_order_relaxed) != 0) {
        assert(false && "exactly one platform::Context per process");
    }
    if (config.headless) {
        // Must be set BEFORE SDL_Init to take effect. "dummy" creates windows and pumps events with
        // no display server — the headless path for tests/CI (SDL_hints.h:3743).
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    }
    if (config.hideMenuBarInFullScreen) {
        // Read by SDL on macOS only, and "can be set anytime"; set on every construction, as SDL_Quit clears it.
        SDL_SetHint(SDL_HINT_VIDEO_MAC_FULLSCREEN_MENU_VISIBILITY, "0");
    }
    if (config.gamepads == GamepadDrivers::VirtualOnly) {
        setVirtualOnlyHints();  // before SDL_Init, and again for every Context: SDL_Quit clears every hint
    }
    // SDL3's SDL_Init returns bool (true == success) — NOT SDL2's 0-on-success (SDL_init.h:238).
    if (!SDL_Init(SDL_INIT_VIDEO)) {  // implies SDL_INIT_EVENTS (SDL_init.h:81)
        AERO_LOG_CRITICAL("platform: SDL_Init(VIDEO) failed: {}", SDL_GetError());
        return;  // initialized stays false → inert Context (D10)
    }
    initialized = true;
    fullScreenReveal = std::make_unique<detail::FullScreenReveal>();
    ownerThread = std::this_thread::get_id();
    AERO_LOG_INFO("platform initialized (video driver: {})", SDL_GetCurrentVideoDriver());
    if (config.gamepads != GamepadDrivers::Off) {
        // Pads present now are queued by SDL as GAMEPAD_ADDED and reach the first pollEvent.
        if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
            gamepadTable = std::make_unique<GamepadTable>();
        } else {
            AERO_LOG_ERROR("platform: SDL_InitSubSystem(GAMEPAD) failed: {}; gamepads are off", SDL_GetError());
        }
    }
}

Context::~Context() {
    gamepadTable.reset();  // a pad must be closed while SDL is still up
    if (initialized) {
        SDL_Quit();
    }
    liveContexts.fetch_sub(1, std::memory_order_relaxed);
}

std::optional<Window> Context::createWindow(const WindowConfig& config) {
    AERO_PROFILE_ZONE_NAMED("platform::createWindow");
    // The inert-Context guard MUST run before the thread assert: an inert Context (SDL_Init failed)
    // never set ownerThread, so it stays default-constructed — asserting against it first would
    // abort even a correct-thread call. AC-5/E2/D10 require nullopt/false, never abort, on an inert
    // Context.
    if (!initialized) {
        return std::nullopt;
    }
    assert(std::this_thread::get_id() == ownerThread && "createWindow() off the main thread");
    // Full screen and maximize are REQUESTED while the window is hidden, where SDL only records them as pending flags
    // (SDL_SetWindowFullscreen, SDL_video.c:3558-3563; SDL_MaximizeWindow, :3503-3504); SDL_ShowWindow then applies
    // them, maximize first (:4235-4237, :2284-2297). That alone does not keep a windowed frame off the screen on
    // macOS: the window reaches the screen in the first event pump, where AppKit runs the queued full-screen toggle,
    // and stays windowed until the Space transition starts in the next pump (measured, F.2.1 spike 2). Hence the
    // conceal before the show. Never SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN: it plays the Space animation and
    // leaves the window maximized at the display's size when it leaves.
    const bool requestState = config.fullScreen || config.maximized;
    SDL_WindowFlags flags = toFlags(config);
    if (requestState) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    const SDL_PropertiesID props = SDL_CreateProperties();
    // SDL_CreateWindow's own four properties (SDL_video.c:2619-2632), so a config that sets no new field is today's
    // window.
    if (!config.title.empty()) {
        SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, config.title.c_str());
    }
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, config.width);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, config.height);
    SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, static_cast<Sint64>(flags));
    if (config.position.has_value()) {  // absent: SDL_WINDOWPOS_UNDEFINED, as SDL_CreateWindow leaves it
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_X_NUMBER, config.position->x);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, config.position->y);
    }
    SDL_Window* w = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    if (w == nullptr) {
        AERO_LOG_ERROR("platform: SDL_CreateWindow('{}', {}x{}) failed: {}", config.title, config.width, config.height,
                       SDL_GetError());
        return std::nullopt;
    }
    if (config.minimumSize.width > 0 || config.minimumSize.height > 0) {
        SDL_SetWindowMinimumSize(w, std::max(0, config.minimumSize.width), std::max(0, config.minimumSize.height));
    }
    if (config.maximized) {
        SDL_MaximizeWindow(w);
    }
    if (config.fullScreen) {
        SDL_SetWindowFullscreen(w, true);
    }
    if (requestState && !config.hidden) {
        const SDL_WindowID id = SDL_GetWindowID(w);
        // Transparent from before the show until the window is full screen: pollEvent makes it opaque (task F.2.1).
        if (id != 0 && !fullScreenReveal->pending() && detail::concealsUntilFullScreen(config, videoDriverName()) &&
            SDL_SetWindowOpacity(w, 0.0F)) {
            fullScreenReveal->conceal(id);
        }
        SDL_ShowWindow(w);
    }
    auto impl = std::make_unique<Window::Impl>();
    impl->window = w;
    return Window{std::move(impl)};
}

std::vector<DisplayInfo> Context::displays() const {
    if (!initialized) {
        return {};
    }
    assert(std::this_thread::get_id() == ownerThread && "displays() off the main thread");
    std::vector<DisplayInfo> out;
    int count = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&count);
    if (ids == nullptr) {
        return out;
    }
    const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
    for (int i = 0; i < count; ++i) {
        SDL_Rect bounds{};
        if (!SDL_GetDisplayBounds(ids[i], &bounds)) {
            continue;
        }
        SDL_Rect usable{};
        if (!SDL_GetDisplayUsableBounds(ids[i], &usable)) {
            usable = bounds;
        }
        DisplayInfo info;
        info.bounds = ScreenRect{bounds.x, bounds.y, bounds.w, bounds.h};
        info.usableBounds = ScreenRect{usable.x, usable.y, usable.w, usable.h};
        info.primary = (ids[i] == primary);
        out.push_back(info);
    }
    SDL_free(ids);
    return out;
}

bool Context::systemMouseButtonHeld() const noexcept {
    if (!initialized) {
        return false;
    }
    assert(std::this_thread::get_id() == ownerThread && "systemMouseButtonHeld() off the main thread");
    // The OS's own answer. SDL_GetMouseState would give SDL's record of this app's events, which never saw a press
    // made in another app (spike 2: 0 on every frame of every drag).
    return SDL_GetGlobalMouseState(nullptr, nullptr) != 0U;
}

bool Context::pollEvent(Event& out) {
    // Same guard-before-assert ordering as createWindow, and for the same reason: an inert Context
    // never set ownerThread, so the assert must not run before this check (AC-5/E2/D10).
    if (!initialized) {
        return false;
    }
    assert(std::this_thread::get_id() == ownerThread && "pollEvent() off the main thread");
    dropTextValue.clear();  // a dropped path is offered with its own event only (task F.3.1)
    if (fullScreenReveal->pending()) {
        makeOpaque(fullScreenReveal->onPump(SDL_GetTicks()), true);
    }
    // A slot freed by the previous call's GamepadDisconnected goes to the pad that has waited longest BEFORE any new
    // backend event is read, so "a waiting pad exists => every slot is taken" holds at every SDL_PollEvent, and a
    // GAMEPAD_ADDED that finds a free slot never jumps the queue.
    if (gamepadTable != nullptr && gamepadTable->promoteWaiting(out)) {
        inputState.process(out);
        return true;
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {  // SDL_PollEvent implicitly pumps (SDL_events.h:1088)
        if (e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
            makeOpaque(fullScreenReveal->onFullScreenChange(e.window.windowID), false);
        }
        if (rawEventSink != nullptr) {
            rawEventSink(rawEventSinkUser, &e);  // task 2.1.1: tee every raw event to the observer first
        }
        std::optional<Event> ev = translate(e);
        if (!ev && gamepadTable != nullptr) {
            ev = gamepadTable->translate(e);  // task 4.4.3: gamepad events, only when the subsystem runs
        }
        if (ev) {
            inputState.process(*ev);  // tasks 0.3.2 and 4.4.3: fold key/mouse/gamepad/focus into the polled state
            if (ev->type == EventType::DropFile || ev->type == EventType::DropText) {
                // SDL frees its string at the next SDL_PollEvent, so the Context keeps its own copy (task F.3.1).
                dropTextValue = (e.drop.data != nullptr) ? e.drop.data : "";
            }
            out = *ev;
            return true;  // a modeled event: hand it out
        }
        // else: still-unmodeled -- already dequeued, keep draining.
    }
    return false;
}

std::string basePath() {
    // SDL caches the string and frees it in SDL_Quit, so hand back a copy. The call needs no SDL_Init.
    const char* base = SDL_GetBasePath();
    return base != nullptr ? std::string{base} : std::string{};
}

}  // namespace engine::platform
