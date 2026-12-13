#pragma once
// Aero Engine — a file dragged in from the file manager, up to the moment it is dropped (task F.3.1). PUBLIC, PURE:
// no ImGui, no SDL, no <filesystem>, no logging. FileDropSession folds the five drop events into one value the
// editor reads each tick; the verdict and the words are the one decision the tooltip and the commit share.
//
// What each backend sends (the spikes' facts): Cocoa sends BEGIN, POSITION* and, only at the drop, FILE* and COMPLETE;
// when macOS brings the window forward during a held hover it also sends one or two mouse motions, with the button
// held. The Windows fallback may send no BEGIN and no position (its FILE and COMPLETE carry the drop point). X11's
// refused drop sends no COMPLETE; its first mouse event comes after the source's grab ends, with the button up.
// Hence the rule: a mouse event ends a drag only when the system holds no button. BEGIN's (0, 0) is not a position.

#include <aero/platform/event.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace engine::editor {

enum class FileDropPhase : std::uint8_t { Idle = 0, Dragging, Dropped, Abandoned };

class FileDropSession {
public:
    // The pump's events, in order. `droppedText` is Context::droppedText() for the same event: the path of a
    // DropFile, the text of a DropText, and unused for every other type. `systemButtonHeld` is the system's answer
    // for a mouse event that meets a live drag (ask `needsSystemButton` first); it is read for no other event.
    // A drop event after a mouse-event end, before `reset()`, resumes the session with its items and pointer; an end
    // by DropComplete is final until `reset()`.
    void feed(const platform::Event& event, std::string_view droppedText, bool systemButtonHeld);
    // True when feeding an event of this type needs the system's button: a mouse motion or button while Dragging.
    [[nodiscard]] bool needsSystemButton(platform::EventType type) const noexcept;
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

// ---- the copy's names and its lock (D16-D18) ---------------------------------------------------------------------
// The hidden entry a dropped item is copied to first: the scan, the watcher and the browser all skip a leading '.'.
inline constexpr std::string_view DROP_STAGING_STEM = ".aero-drop";
inline constexpr std::size_t MAX_DROP_NAME_ATTEMPTS = 1000;

// D18: is an operation on `operandRelative` refused while a copy into `destinationRelative` runs? True iff the operand
// IS the destination or a folder above it, compared segment-wise. "" (the assets root) is never an operand: every
// operation already refuses it.
[[nodiscard]] bool dropDestinationLocked(std::string_view destinationRelative,
                                         std::string_view operandRelative) noexcept;

struct DropLeafParts {
    std::string_view stem;
    std::string_view suffix;
};
// A file splits at its LAST '.' that is not the first character ("boat.glb" -> boat|.glb, "a.tar.gz" -> a.tar|.gz,
// "noext" -> noext|""); a folder never splits ("my.models" -> my.models|"").
[[nodiscard]] DropLeafParts splitDropLeaf(std::string_view leaf, bool isDirectory) noexcept;

// The final leaf for a dropped item: its own, or uniqueAssetFileName's next free one, over `listingNames` -- the
// destination's COMPLETE, unfiltered listing -- PLUS every name X whose sidecar "X.meta" is present (a dropped file
// must never adopt an orphan sidecar). "" when no name is free within MAX_DROP_NAME_ATTEMPTS.
[[nodiscard]] std::string dropFinalLeaf(std::string_view leaf, bool isDirectory,
                                        std::span<const std::string_view> listingNames);

// `count` distinct staging leaves -- ".aero-drop", ".aero-drop-2", ... -- free in `listingNames` and of each other.
// Empty when `count` names cannot be found within MAX_DROP_NAME_ATTEMPTS each.
[[nodiscard]] std::vector<std::string> dropStagingLeaves(std::size_t count,
                                                         std::span<const std::string_view> listingNames);

}  // namespace engine::editor
