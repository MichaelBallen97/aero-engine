#pragma once
// engine/platform/src/full_screen_reveal.hpp -- task F.2.1 (Ship). PRIVATE to engine/platform: src/, never installed,
// reached from tests/ by a relative include (the render packs' precedent). Pure: no SDL, no clock of its own.
#include <aero/platform/window.hpp>  // WindowConfig

#include <cstdint>
#include <optional>
#include <string_view>

namespace engine::platform::detail {

// The longest measured gap from the first event pump to ENTER_FULLSCREEN is 1486 ms (two permission prompts).
inline constexpr std::uint64_t FULL_SCREEN_REVEAL_FALLBACK_MS = 3000;
// The one backend whose full-screen start puts a windowed frame on screen first and honours a window opacity.
inline constexpr std::string_view CONCEALING_VIDEO_DRIVER = "cocoa";

// config.fullScreen && !config.hidden && videoDriver == CONCEALING_VIDEO_DRIVER. Nothing else in the config counts.
[[nodiscard]] inline bool concealsUntilFullScreen(const WindowConfig& config, std::string_view videoDriver) noexcept {
    return config.fullScreen && !config.hidden && videoDriver == CONCEALING_VIDEO_DRIVER;
}

// One transparent window at a time, by its window id (never 0).
class FullScreenReveal {
public:
    // Ignored for 0 and while one is pending; clears the clock.
    void conceal(std::uint32_t windowId) noexcept {
        if (windowId == 0 || concealedId != 0) {
            return;
        }
        concealedId = windowId;
        clockStartMs.reset();
    }
    [[nodiscard]] bool pending() const noexcept { return concealedId != 0; }
    // The window to make opaque now because the fallback ran out, else 0. The first call after conceal() starts the
    // clock and returns 0; a later call returns the id once nowMs - start >= FULL_SCREEN_REVEAL_FALLBACK_MS.
    [[nodiscard]] std::uint32_t onPump(std::uint64_t nowMs) noexcept {
        if (concealedId == 0) {
            return 0;
        }
        if (!clockStartMs.has_value()) {
            clockStartMs = nowMs;
            return 0;
        }
        if (nowMs - *clockStartMs < FULL_SCREEN_REVEAL_FALLBACK_MS) {
            return 0;
        }
        return release();
    }
    // The window to make opaque now because it entered or left full screen: the pending id when windowId is it,
    // else 0.
    [[nodiscard]] std::uint32_t onFullScreenChange(std::uint32_t windowId) noexcept {
        if (concealedId == 0 || windowId != concealedId) {
            return 0;
        }
        return release();
    }

private:
    std::uint32_t concealedId = 0;              // 0: nothing pending
    std::optional<std::uint64_t> clockStartMs;  // engaged by the first onPump after conceal

    // Hands the pending id out and clears the gate: each conceal is revealed exactly once.
    std::uint32_t release() noexcept {
        const std::uint32_t id = concealedId;
        concealedId = 0;
        clockStartMs.reset();
        return id;
    }
};

}  // namespace engine::platform::detail
