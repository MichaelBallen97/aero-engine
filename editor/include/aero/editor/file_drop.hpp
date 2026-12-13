#pragma once
// Aero Engine — a file dragged in from the file manager, up to the moment it is dropped (task F.3.1). PUBLIC, PURE:
// no ImGui, no SDL, no <filesystem>, no logging. FileDropSession folds the five drop events into one value the
// editor reads each tick; the verdict and the words are the one decision the tooltip and the commit share.
//
// What each backend sends (the spike's facts): Cocoa sends BEGIN, POSITION* and, only at the drop, FILE* and COMPLETE;
// the Windows fallback may send no BEGIN and no position (its FILE and COMPLETE carry the drop point); X11's refused
// drop sends no COMPLETE, and the next mouse event is the only sign the drag is over. BEGIN's (0, 0) is not a position.

#include <aero/platform/event.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace engine::editor {

enum class FileDropPhase : std::uint8_t { Idle = 0, Dragging, Dropped, Abandoned };

class FileDropSession {
public:
    // The pump's events, in order. `droppedText` is Context::droppedText() for the same event: the path of a
    // DropFile, the text of a DropText, and unused for every other type.
    void feed(const platform::Event& event, std::string_view droppedText);
    void reset() noexcept;  // back to Idle; the items and the pointer are cleared

    [[nodiscard]] FileDropPhase phase() const noexcept { return phaseValue; }
    [[nodiscard]] bool hasPointer() const noexcept { return pointerSeen; }  // a POSITION/FILE/TEXT/COMPLETE was seen
    [[nodiscard]] float pointerX() const noexcept { return pointX; }
    [[nodiscard]] float pointerY() const noexcept { return pointY; }
    [[nodiscard]] const std::vector<std::string>& files() const noexcept { return paths; }  // arrival order
    [[nodiscard]] std::size_t textItems() const noexcept { return textCount; }              // counted, never kept
    [[nodiscard]] bool endedByComplete() const noexcept { return completed; }  // Dropped/Abandoned by DropComplete

private:
    FileDropPhase phaseValue = FileDropPhase::Idle;
    bool pointerSeen = false;
    bool completed = false;
    float pointX = 0.0F;
    float pointY = 0.0F;
    std::vector<std::string> paths;
    std::size_t textCount = 0;
};
static_assert(std::is_nothrow_move_constructible_v<FileDropSession>);  // EditorApp's noexcept moves

// ---- the verdict (D14) ------------------------------------------------------------------------------------------
enum class FileDropRefusal : std::uint8_t { None = 0, NoProject, GameRunning, NoTarget, NoFile, CopyBusy };
enum class FileDropStage : std::uint8_t { Hover = 0, Commit };

struct FileDropFacts {
    bool projectOpen = false;
    bool gameRunning = false;
    bool hasTarget = false;
    bool hasFile = false;
    bool copyBusy = false;
};

// Commit: the five rules in order, the first that matches wins. Hover: rules 1, 2 and 5 only -- the hover IS the
// panel's target, and on Cocoa the files arrive only at the drop.
[[nodiscard]] FileDropRefusal fileDropVerdict(const FileDropFacts& facts, FileDropStage stage) noexcept;

// Lower case, no trailing stop; "" for None. The WARN is `drop: refused, <reason>`.
[[nodiscard]] std::string_view fileDropRefusalReason(FileDropRefusal refusal) noexcept;

// "Copy into <assetsLabel>" for the root (an empty destination), "Copy into <assetsLabel>/<destination>" otherwise;
// "Cannot drop here: <reason>" when refused.
[[nodiscard]] std::string fileDropTooltipText(std::string_view assetsLabel, std::string_view destinationRelative,
                                              FileDropRefusal refusal);

}  // namespace engine::editor
