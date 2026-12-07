#pragma once
// Aero Engine -- the editor window's start-up resolver, minimum size and state tracker (task F.2.1).
// PURE: no ImGui, no SDL, no filesystem, no logging. Every rect is in the desktop's window coordinates
// (platform::ScreenRect): points on macOS and Wayland, physical pixels on Windows and X11.

#include <aero/editor/editor_prefs.hpp>
#include <aero/platform/context.hpp>
#include <aero/platform/event.hpp>
#include <aero/platform/window.hpp>

#include <cstddef>
#include <optional>
#include <span>

namespace engine::editor {

inline constexpr platform::WindowSize EDITOR_MINIMUM_WINDOW_DP{1024, 640};     // at UI scale 1
inline constexpr platform::WindowSize EDITOR_DEFAULT_WINDOW_SIZE{1920, 1080};  // in window coordinates
inline constexpr const char* EDITOR_WINDOW_TITLE = "Aero Editor";

// lround(1024 x s) by lround(640 x s); a non-finite or non-positive scale is 1.
[[nodiscard]] platform::WindowSize editorMinimumWindowSize(float uiScale) noexcept;

// Componentwise min(minimum, the usable area's size): a minimum never exceeds the display it is on. A usable side that
// is not positive leaves that side of the minimum as it is.
[[nodiscard]] platform::WindowSize effectiveMinimumWindowSize(platform::WindowSize minimum,
                                                              const platform::ScreenRect& usableArea) noexcept;

struct EditorWindowStart {
    std::optional<platform::WindowPosition> position;  // absent only when no display was reported
    platform::WindowSize size{};
    platform::WindowSize minimumSize{};  // the minimum as fitted to the chosen display
    bool fullScreen = false;
    bool maximized = false;
    bool operator==(const EditorWindowStart&) const = default;
};

// The display flagged primary, else index 0 (also for an empty span).
[[nodiscard]] std::size_t primaryDisplayIndex(std::span<const platform::DisplayInfo> displays) noexcept;

// The first display whose bounds contain the rect's centre, half-open. nullopt when none does.
[[nodiscard]] std::optional<std::size_t> displayIndexHolding(const platform::ScreenRect& rect,
                                                             std::span<const platform::DisplayInfo> displays) noexcept;

[[nodiscard]] EditorWindowStart resolveStartupWindow(const WindowPrefs& saved,
                                                     std::span<const platform::DisplayInfo> displays,
                                                     platform::WindowSize minimum) noexcept;

// editorMinimumWindowSize(uiScale), fitted by effectiveMinimumWindowSize to the usable area of the display that holds
// `windowedRect`'s centre (displayIndexHolding), else the primary display (primaryDisplayIndex). With no display, the
// minimum is returned unfitted.
[[nodiscard]] platform::WindowSize managedMinimumWindowSize(float uiScale,
                                                            const std::optional<platform::ScreenRect>& windowedRect,
                                                            std::span<const platform::DisplayInfo> displays) noexcept;

[[nodiscard]] platform::WindowConfig editorWindowConfig(const EditorWindowStart& start);

// Follows the window from SDL's events: SDL exposes no windowed rect, so the rect is the last move and resize seen
// while the window was neither full screen, maximized nor minimized. A maximize survives a minimize.
class WindowStateTracker {
public:
    explicit WindowStateTracker(const EditorWindowStart& start) noexcept;
    void observe(const platform::Event& event) noexcept;
    [[nodiscard]] WindowPrefs prefs() const noexcept;
    [[nodiscard]] std::optional<platform::ScreenRect> windowedRect() const noexcept;  // nullopt: no position known

private:
    std::optional<platform::WindowPosition> positionValue;
    platform::WindowSize sizeValue{};
    bool fullScreenValue = false;
    bool maximizedValue = false;
    bool minimizedValue = false;
    bool maximizedAtMinimize = false;
};

// A full-screen or maximize change is written at once; a move or resize alone waits for quit.
[[nodiscard]] bool windowPrefsWriteDue(const WindowPrefs& live, const WindowPrefs& written, bool quitting) noexcept;

}  // namespace engine::editor
