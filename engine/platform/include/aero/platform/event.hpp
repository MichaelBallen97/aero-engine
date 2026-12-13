#pragma once
// Aero Engine — platform event, input & window-identity types (tasks 0.3.1, 0.3.2, 4.4.3).
// engine::platform's event and input vocabulary. SDL is the backend of the pump that PRODUCES these
// (engine/platform/src/platform.cpp) and never crosses this boundary (docs/04 boundary rule); the
// `lint` job's SDL step and tests/platform_boundary_probe.cpp enforce that mechanically. Every type
// here is an engine type — Key/MouseButton are engine enums whose mapping from the backend lives in
// the pump, not here. Since 4.4.3 the vocabulary also covers gamepads.

#include <cstddef>
#include <cstdint>

namespace engine::platform {

// Opaque, stable identity for a Window, carried on every window event so a multi-window consumer
// can tell them apart. 0 is the invalid/none id (a backend window id is never 0). Backed by a uint32
// whose value happens to equal the backend's window id — an implementation detail callers must not
// rely on. This is NOT an SDL type.
struct WindowId {
    std::uint32_t value = 0;
    [[nodiscard]] constexpr bool valid() const noexcept { return value != 0; }
    constexpr bool operator==(const WindowId&) const noexcept = default;
};

// A discrete 2D window size, in points or pixels depending on the getter. A local value type: the
// engine's float Vec2 (core/math) is the wrong tool for integer window dimensions. Moved here from
// window.hpp (task 0.3.2) so it can also serve as the resize event payload without duplication.
struct WindowSize {
    std::int32_t width = 0;
    std::int32_t height = 0;
    constexpr bool operator==(const WindowSize&) const noexcept = default;
};

// A window's top-left corner in the desktop's window coordinates (task F.2.1): points on macOS and Wayland, physical
// pixels on Windows and X11. Negative on a display left of or above the primary one.
struct WindowPosition {
    std::int32_t x = 0;
    std::int32_t y = 0;
    constexpr bool operator==(const WindowPosition&) const noexcept = default;
};

// A 2D point / vector in FLOAT window-relative points — mouse position, per-frame motion delta, or
// per-frame wheel amount, depending on the getter (task 0.3.2). A local value type by the same
// reasoning as WindowSize: it keeps event.hpp free of the math umbrella and every event payload a
// trivially-copyable POD. Callers wanting engine math write Vec2{p.x, p.y}.
struct MousePosition {
    float x = 0.0f;
    float y = 0.0f;
    constexpr bool operator==(const MousePosition&) const noexcept = default;
};

// Physical keyboard keys — identified by POSITION, not by the character the current layout prints
// (task 0.3.2, D1): Key::W is always the physical W location, so WASD is layout-independent. This is
// the web KeyboardEvent.code model. Values are engine-owned and CONTIGUOUS from 0 — deliberately NOT
// equal to any backend scancode; the pump maps scancode -> Key. Count is the array-sizing sentinel,
// not a key. A curated set (letters, digits, F1-F12, navigation, arrows, modifiers, keypad,
// punctuation); exotic international/media keys are omitted for now and added additively when needed.
enum class Key : std::uint8_t {
    Unknown = 0,
    // Letters (contiguous — see fromScancode in platform.cpp)
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    // Number row (contiguous)
    Num0,
    Num1,
    Num2,
    Num3,
    Num4,
    Num5,
    Num6,
    Num7,
    Num8,
    Num9,
    // Function row (contiguous)
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    // Editing / navigation
    Escape,
    Enter,
    Tab,
    Space,
    Backspace,
    Delete,
    Insert,
    Home,
    End,
    PageUp,
    PageDown,
    // Arrows
    Left,
    Right,
    Up,
    Down,
    // Modifiers
    LeftShift,
    RightShift,
    LeftCtrl,
    RightCtrl,
    LeftAlt,
    RightAlt,
    LeftGui,
    RightGui,
    CapsLock,
    // Punctuation (US-QWERTY physical positions)
    Minus,
    Equals,
    LeftBracket,
    RightBracket,
    Backslash,
    Semicolon,
    Apostrophe,
    Grave,
    Comma,
    Period,
    Slash,
    // Keypad (Kp1..Kp9 contiguous)
    Kp0,
    Kp1,
    Kp2,
    Kp3,
    Kp4,
    Kp5,
    Kp6,
    Kp7,
    Kp8,
    Kp9,
    KpEnter,
    KpPlus,
    KpMinus,
    KpMultiply,
    KpDivide,
    KpPeriod,
    // Misc
    PrintScreen,
    ScrollLock,
    Pause,
    Count  // sentinel: number of keys, for array sizing — NOT a key
};

// Mouse buttons — engine-owned contiguous values, NOT the backend's numbering (which is
// Left=1/Middle=2/Right=3). The pump maps them explicitly. Count is the sizing sentinel.
enum class MouseButton : std::uint8_t { Left = 0, Right, Middle, X1, X2, Count };

// Gamepad slots the engine models: player slots 0..3, the engine's own numbering and never the backend's
// device ids (task 4.4.3).
inline constexpr std::size_t MAX_GAMEPADS = 4;

// Gamepad buttons, named by POSITION in the backend's order (SDL_gamepad.h:152-182), the way Key names a
// physical location: South is Xbox A, PlayStation Cross and Switch B, whatever the face prints. Values are
// engine-owned and CONTIGUOUS from 0. Count is the array-sizing sentinel, not a button.
enum class GamepadButton : std::uint8_t {
    South = 0,
    East,
    West,
    North,
    Back,
    Guide,
    Start,
    LeftStick,
    RightStick,
    LeftShoulder,
    RightShoulder,
    DpadUp,
    DpadDown,
    DpadLeft,
    DpadRight,
    Misc1,
    RightPaddle1,
    LeftPaddle1,
    RightPaddle2,
    LeftPaddle2,
    Touchpad,
    Misc2,
    Misc3,
    Misc4,
    Misc5,
    Misc6,
    Count  // sentinel: number of buttons, for array sizing -- NOT a button
};

// Gamepad axes: four sticks (-1..1 after the fold, up and left negative) and two triggers (0..1).
enum class GamepadAxis : std::uint8_t { LeftX = 0, LeftY, RightX, RightY, LeftTrigger, RightTrigger, Count };

// The two analog sticks, as a pair of axes read through the radial deadzone.
enum class GamepadStick : std::uint8_t { Left = 0, Right, Count };

// Held modifier flags, as engine-owned bits. The pump builds a KeyMods from the backend's mod mask.
enum class KeyMod : std::uint16_t {
    None = 0,
    LeftShift = 1U << 0U,
    RightShift = 1U << 1U,
    LeftCtrl = 1U << 2U,
    RightCtrl = 1U << 3U,
    LeftAlt = 1U << 4U,
    RightAlt = 1U << 5U,
    LeftGui = 1U << 6U,
    RightGui = 1U << 7U,
    CapsLock = 1U << 8U,
    NumLock = 1U << 9U,
};

// A set of held modifiers carried on a key event. Predicates fold the left/right pairs so shortcut
// code asks shift()/ctrl()/alt()/gui() without caring which side; has() tests one specific modifier.
struct KeyMods {
    std::uint16_t bits = 0;
    [[nodiscard]] constexpr bool has(KeyMod mod) const noexcept {
        return (bits & static_cast<std::uint16_t>(mod)) != 0U;
    }
    [[nodiscard]] constexpr bool shift() const noexcept { return has(KeyMod::LeftShift) || has(KeyMod::RightShift); }
    [[nodiscard]] constexpr bool ctrl() const noexcept { return has(KeyMod::LeftCtrl) || has(KeyMod::RightCtrl); }
    [[nodiscard]] constexpr bool alt() const noexcept { return has(KeyMod::LeftAlt) || has(KeyMod::RightAlt); }
    [[nodiscard]] constexpr bool gui() const noexcept { return has(KeyMod::LeftGui) || has(KeyMod::RightGui); }
    constexpr bool operator==(const KeyMods&) const noexcept = default;
};

// Every event the pump surfaces. Window events (0.3.1) + input events (0.3.2). Enumerators are
// PascalCase, matching engine::LogLevel (docs/04 is silent on enumerator case; clang-tidy leaves
// EnumConstantCase unset). Input events are appended so the window values keep their 0.3.1 numbering.
enum class EventType : std::uint8_t {
    None = 0,                // a default-constructed Event; pollEvent NEVER returns this
    Quit,                    // app-level quit request (last window closed, OS quit, Cmd/Alt+F4…)
    WindowClose,             // one window's close box / window-manager close request
    WindowResized,           // LOGICAL (point) size changed — Event::size is points
    WindowPixelSizeChanged,  // FRAMEBUFFER (pixel) size changed — Event::size is pixels; HiDPI
    WindowFocusGained,
    WindowFocusLost,
    WindowMinimized,
    WindowRestored,
    // ---- input (task 0.3.2) ----
    KeyDown,          // a physical key went down — Event::key (repeat==true for auto-repeat)
    KeyUp,            // a physical key went up — Event::key
    MouseButtonDown,  // Event::mouseButton
    MouseButtonUp,    // Event::mouseButton
    MouseMoved,       // Event::mouseMotion (absolute position + relative delta)
    MouseWheel,       // Event::mouseWheel (normalized: FLIPPED already undone)
    // ---- gamepads (task 4.4.3) ----
    GamepadConnected,     // a pad took a slot -- Event::gamepad
    GamepadDisconnected,  // the slot's pad went away -- Event::gamepad
    GamepadButtonDown,    // Event::gamepadButton
    GamepadButtonUp,      // Event::gamepadButton
    GamepadAxisMoved,     // Event::gamepadAxis (the raw value)
    // ---- window state (task F.2.1) ----
    WindowMoved,              // Event::position, window coordinates
    WindowMaximized,          // the window was maximized
    WindowEnteredFullScreen,  // the window is full screen now
    WindowLeftFullScreen,     // the window left full screen
    // ---- file drops (task F.3.1) ----
    DropBegin,     // a drag entered a window -- Event::drop is (0, 0) and is NOT a position
    DropPosition,  // the drag moved over the window -- Event::drop
    DropFile,      // one file or folder was dropped -- Event::drop; the path is Context::droppedText()
    DropText,      // one text item was dropped -- Event::drop; the text is Context::droppedText()
    DropComplete,  // the drag ended (dropped, left or cancelled) -- Event::drop, the last position
};

// ---- event payloads (task 0.3.2) --------------------------------------------------------------
// Each is a trivially-copyable POD. Which one is live is determined by Event::type (see the union).

struct KeyData {
    Key code = Key::Unknown;  // the physical key (named `code`, echoing web KeyboardEvent.code)
    KeyMods mods;             // modifiers held when the key event fired
    bool repeat = false;      // true if this is an OS auto-repeat, not a fresh press
};

struct MouseButtonData {
    MouseButton button = MouseButton::Left;
    float x = 0.0f;  // window-relative points at the time of the click
    float y = 0.0f;
    std::uint8_t clicks = 0;  // 1 single, 2 double, …
};

struct MouseMotionData {
    float x = 0.0f;  // absolute, window-relative points
    float y = 0.0f;
    float dx = 0.0f;  // relative motion since the last motion event
    float dy = 0.0f;
};

struct MouseWheelData {
    float x = 0.0f;  // horizontal scroll (normalized: positive right)
    float y = 0.0f;  // vertical scroll (normalized: positive away from the user)
};

// A drag's position, in window-relative points from the content area's top-left: the space of mouse motion on every
// backend (task F.3.1). DropBegin carries (0, 0), which is no position.
struct DropData {
    float x = 0.0f;
    float y = 0.0f;
};

// Gamepad payloads (task 4.4.3). The slot is the engine's 0..MAX_GAMEPADS-1 player slot. The axis value stays
// RAW (the backend's int16 range) so the normalization lives in one place, the InputState fold.
struct GamepadDeviceData {
    std::uint8_t slot = 0;
};

struct GamepadButtonData {
    std::uint8_t slot = 0;
    GamepadButton button = GamepadButton::South;
};

struct GamepadAxisData {
    std::uint8_t slot = 0;
    GamepadAxis axis = GamepadAxis::LeftX;
    std::int16_t value = 0;
};

// One event from the pump. `type` selects which union arm is meaningful; `window` is the originating
// window (invalid for Quit). The union's first arm (`size`) carries a default member initializer, so
// Event stays an AGGREGATE and TRIVIALLY COPYABLE (every arm is), and a default-constructed Event is
// {None, invalid window, zeroed size}. Because it is a union, build events field-by-field (the pump
// does: `Event ev; ev.type = …; ev.key = …;`) rather than by aggregate {,,,} construction.
struct Event {
    EventType type = EventType::None;
    WindowId window;
    union {
        WindowSize size{};                // WindowResized (points) | WindowPixelSizeChanged (pixels)
        WindowPosition position;          // WindowMoved
        KeyData key;                      // KeyDown | KeyUp
        MouseButtonData mouseButton;      // MouseButtonDown | MouseButtonUp
        MouseMotionData mouseMotion;      // MouseMoved
        MouseWheelData mouseWheel;        // MouseWheel
        GamepadDeviceData gamepad;        // GamepadConnected | GamepadDisconnected
        GamepadButtonData gamepadButton;  // GamepadButtonDown | GamepadButtonUp
        GamepadAxisData gamepadAxis;      // GamepadAxisMoved
        DropData drop;                    // DropBegin | DropPosition | DropFile | DropText | DropComplete
    };
};

}  // namespace engine::platform
