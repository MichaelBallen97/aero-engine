// task F.2.1 -- the editor window's start-up resolver, minimum size and state tracker. PURE: no SDL, no logging.
#include <aero/editor/editor_window.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace engine::editor {

namespace {

[[nodiscard]] std::int64_t clampTo(std::int64_t value, std::int64_t low, std::int64_t high) noexcept {
    return std::max(low,
                    std::min(value, high));  // never std::clamp: a display narrower than its minimum has high < low
}

[[nodiscard]] std::int32_t scaled(std::int32_t base, double scale) noexcept {
    const double v = std::min(static_cast<double>(base) * scale, 2147483647.0);
    return static_cast<std::int32_t>(std::lround(v));
}

[[nodiscard]] platform::ScreenRect usableOf(const platform::DisplayInfo& display) noexcept {
    const platform::ScreenRect& usable = display.usableBounds;
    return (usable.width > 0 && usable.height > 0) ? usable : display.bounds;
}

}  // namespace

platform::WindowSize editorMinimumWindowSize(float uiScale) noexcept {
    const double s = (std::isfinite(uiScale) && uiScale > 0.0F) ? static_cast<double>(uiScale) : 1.0;
    return {scaled(EDITOR_MINIMUM_WINDOW_DP.width, s), scaled(EDITOR_MINIMUM_WINDOW_DP.height, s)};
}

platform::WindowSize effectiveMinimumWindowSize(platform::WindowSize minimum,
                                                const platform::ScreenRect& usableArea) noexcept {
    if (usableArea.width > 0) {
        minimum.width = std::min(minimum.width, usableArea.width);
    }
    if (usableArea.height > 0) {
        minimum.height = std::min(minimum.height, usableArea.height);
    }
    return minimum;
}

std::size_t primaryDisplayIndex(std::span<const platform::DisplayInfo> displays) noexcept {
    for (std::size_t i = 0; i < displays.size(); ++i) {
        if (displays[i].primary) {
            return i;
        }
    }
    return 0;
}

std::optional<std::size_t> displayIndexHolding(const platform::ScreenRect& rect,
                                               std::span<const platform::DisplayInfo> displays) noexcept {
    const std::int64_t cx = static_cast<std::int64_t>(rect.x) + rect.width / 2;
    const std::int64_t cy = static_cast<std::int64_t>(rect.y) + rect.height / 2;
    for (std::size_t i = 0; i < displays.size(); ++i) {
        const platform::ScreenRect& b = displays[i].bounds;
        if (cx >= b.x && cx < static_cast<std::int64_t>(b.x) + b.width && cy >= b.y &&
            cy < static_cast<std::int64_t>(b.y) + b.height) {
            return i;
        }
    }
    return std::nullopt;
}

EditorWindowStart resolveStartupWindow(const WindowPrefs& saved, std::span<const platform::DisplayInfo> displays,
                                       platform::WindowSize minimum) noexcept {
    EditorWindowStart start;
    start.fullScreen = saved.fullScreen;
    start.maximized = saved.maximized;
    platform::WindowSize size = saved.size.value_or(EDITOR_DEFAULT_WINDOW_SIZE);
    if (displays.empty()) {
        start.size = size;
        start.minimumSize = minimum;
        return start;
    }

    std::size_t target = primaryDisplayIndex(displays);
    bool keepRect = false;
    if (saved.position.has_value()) {
        const platform::ScreenRect candidate{saved.position->x, saved.position->y, size.width, size.height};
        if (const std::optional<std::size_t> held = displayIndexHolding(candidate, displays)) {
            target = *held;
            keepRect = true;
        } else {
            // A position no display holds is stale, and the size saved with it goes too: a first run's window.
            size = EDITOR_DEFAULT_WINDOW_SIZE;
        }
    }

    const platform::ScreenRect usable = usableOf(displays[target]);
    const platform::WindowSize fitted = effectiveMinimumWindowSize(minimum, usable);
    const std::int64_t w = clampTo(size.width, fitted.width, usable.width);
    const std::int64_t h = clampTo(size.height, fitted.height, usable.height);
    std::int64_t x = 0;
    std::int64_t y = 0;
    if (keepRect) {
        x = clampTo(saved.position->x, usable.x, static_cast<std::int64_t>(usable.x) + usable.width - w);
        y = clampTo(saved.position->y, usable.y, static_cast<std::int64_t>(usable.y) + usable.height - h);
    } else {
        x = usable.x + (static_cast<std::int64_t>(usable.width) - w) / 2;
        y = usable.y + (static_cast<std::int64_t>(usable.height) - h) / 2;
    }
    start.position = platform::WindowPosition{static_cast<std::int32_t>(x), static_cast<std::int32_t>(y)};
    start.size = platform::WindowSize{static_cast<std::int32_t>(w), static_cast<std::int32_t>(h)};
    start.minimumSize = fitted;
    return start;
}

platform::WindowSize managedMinimumWindowSize(float uiScale, const std::optional<platform::ScreenRect>& windowedRect,
                                              std::span<const platform::DisplayInfo> displays) noexcept {
    const platform::WindowSize minimum = editorMinimumWindowSize(uiScale);
    if (displays.empty()) {
        return minimum;
    }
    std::size_t index = primaryDisplayIndex(displays);
    if (windowedRect.has_value()) {
        if (const std::optional<std::size_t> holding = displayIndexHolding(*windowedRect, displays)) {
            index = *holding;
        }
    }
    return effectiveMinimumWindowSize(minimum, usableOf(displays[index]));
}

platform::WindowConfig editorWindowConfig(const EditorWindowStart& start) {
    platform::WindowConfig config;
    config.title = EDITOR_WINDOW_TITLE;
    config.width = start.size.width;
    config.height = start.size.height;
    config.position = start.position;
    config.minimumSize = start.minimumSize;
    config.fullScreen = start.fullScreen;
    config.maximized = start.maximized;
    return config;
}

WindowStateTracker::WindowStateTracker(const EditorWindowStart& start) noexcept
    : positionValue(start.position),
      sizeValue(start.size),
      fullScreenValue(start.fullScreen),
      maximizedValue(start.maximized) {}

void WindowStateTracker::observe(const platform::Event& event) noexcept {
    const bool windowed = !fullScreenValue && !maximizedValue && !minimizedValue;
    switch (event.type) {
        case platform::EventType::WindowMoved:
            if (windowed) {
                positionValue = event.position;
            }
            break;
        case platform::EventType::WindowResized:
            if (windowed) {
                sizeValue = event.size;
            }
            break;
        case platform::EventType::WindowEnteredFullScreen:
            fullScreenValue = true;
            break;
        case platform::EventType::WindowLeftFullScreen:
            fullScreenValue = false;
            break;
        case platform::EventType::WindowMaximized:
            maximizedValue = true;
            minimizedValue = false;
            break;
        case platform::EventType::WindowMinimized:
            maximizedAtMinimize = maximizedValue;
            maximizedValue = false;
            minimizedValue = true;
            break;
        case platform::EventType::WindowRestored:
            minimizedValue = false;
            maximizedValue = false;
            break;
        default:
            break;
    }
}

WindowPrefs WindowStateTracker::prefs() const noexcept {
    WindowPrefs out;
    out.fullScreen = fullScreenValue;
    out.maximized = minimizedValue ? maximizedAtMinimize : maximizedValue;
    out.position = positionValue;
    out.size = sizeValue;
    return out;
}

std::optional<platform::ScreenRect> WindowStateTracker::windowedRect() const noexcept {
    if (!positionValue.has_value()) {
        return std::nullopt;
    }
    return platform::ScreenRect{positionValue->x, positionValue->y, sizeValue.width, sizeValue.height};
}

bool windowPrefsWriteDue(const WindowPrefs& live, const WindowPrefs& written, bool quitting) noexcept {
    if (quitting) {
        return live != written;
    }
    return live.fullScreen != written.fullScreen || live.maximized != written.maximized;
}

}  // namespace engine::editor
