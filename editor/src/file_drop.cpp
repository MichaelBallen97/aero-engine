// Aero Engine — the file-drop session's out-of-line half (task F.3.1). PURE std C++ and the engine's event type:
// no ImGui, no SDL, no logging, no filesystem. Every function here is total.
#include <aero/editor/asset_actions.hpp>
#include <aero/editor/asset_meta.hpp>
#include <aero/editor/file_drop.hpp>
#include <aero/editor/scene_containment.hpp>

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace engine::editor {

void FileDropSession::feed(const platform::Event& event, std::string_view droppedText, bool systemButtonHeld) {
    // (1) A drop event proves the drag is live, so a session a mouse event ended resumes at one, with its items and
    // pointer: a backend may report the button up just before a drop's events in one batch. An end by DropComplete
    // stays final, and a drop is never resumed.
    const bool provesDrag =
        event.type == platform::EventType::DropPosition || event.type == platform::EventType::DropFile ||
        event.type == platform::EventType::DropText || event.type == platform::EventType::DropComplete;
    if (phaseValue == FileDropPhase::Abandoned && !completed && provesDrag) {
        phaseValue = FileDropPhase::Dragging;
    }
    // (2) A finished session ignores everything until the tick's post-draw step resets it.
    if (phaseValue == FileDropPhase::Dropped || phaseValue == FileDropPhase::Abandoned) {
        return;
    }
    switch (event.type) {
        case platform::EventType::DropBegin:
            phaseValue = FileDropPhase::Dragging;  // BEGIN's (0, 0) is not a position
            return;
        case platform::EventType::DropPosition:
        case platform::EventType::DropFile:
        case platform::EventType::DropText:
        case platform::EventType::DropComplete:
            phaseValue = FileDropPhase::Dragging;
            pointerSeen = true;
            pointX = event.drop.x;
            pointY = event.drop.y;
            break;
        case platform::EventType::MouseMoved:
        case platform::EventType::MouseButtonDown:
        case platform::EventType::MouseButtonUp:
            // A drag in progress is a button held: Cocoa's activation motions arrive held and leave the drag live,
            // X11's refused drop sends no COMPLETE and its first mouse event arrives with the button up.
            if (phaseValue == FileDropPhase::Dragging && !systemButtonHeld) {
                phaseValue = FileDropPhase::Abandoned;
                completed = false;
            }
            return;
        case platform::EventType::None:
        case platform::EventType::Quit:
        case platform::EventType::WindowClose:
        case platform::EventType::WindowResized:
        case platform::EventType::WindowPixelSizeChanged:
        case platform::EventType::WindowFocusGained:
        case platform::EventType::WindowFocusLost:
        case platform::EventType::WindowMinimized:
        case platform::EventType::WindowRestored:
        case platform::EventType::KeyDown:
        case platform::EventType::KeyUp:
        case platform::EventType::MouseWheel:
        case platform::EventType::GamepadConnected:
        case platform::EventType::GamepadDisconnected:
        case platform::EventType::GamepadButtonDown:
        case platform::EventType::GamepadButtonUp:
        case platform::EventType::GamepadAxisMoved:
        case platform::EventType::WindowMoved:
        case platform::EventType::WindowMaximized:
        case platform::EventType::WindowEnteredFullScreen:
        case platform::EventType::WindowLeftFullScreen:
            return;
    }
    if (event.type == platform::EventType::DropFile) {
        if (!droppedText.empty()) {
            paths.emplace_back(droppedText);
        }
    } else if (event.type == platform::EventType::DropText) {
        ++textCount;
    } else if (event.type == platform::EventType::DropComplete) {
        phaseValue = (!paths.empty() || textCount != 0U) ? FileDropPhase::Dropped : FileDropPhase::Abandoned;
        completed = true;
    }
}

bool FileDropSession::needsSystemButton(platform::EventType type) const noexcept {
    if (phaseValue != FileDropPhase::Dragging) {
        return false;
    }
    return type == platform::EventType::MouseMoved || type == platform::EventType::MouseButtonDown ||
           type == platform::EventType::MouseButtonUp;
}

void FileDropSession::reset() noexcept {
    phaseValue = FileDropPhase::Idle;
    pointerSeen = false;
    completed = false;
    pointX = 0.0F;
    pointY = 0.0F;
    paths.clear();
    textCount = 0;
}

FileDropRefusal fileDropVerdict(const FileDropFacts& facts, FileDropStage stage) noexcept {
    if (!facts.projectOpen) {
        return FileDropRefusal::NoProject;
    }
    if (facts.gameRunning) {
        return FileDropRefusal::GameRunning;
    }
    if (stage == FileDropStage::Commit) {
        if (!facts.hasTarget) {
            return FileDropRefusal::NoTarget;
        }
        if (!facts.hasFile) {
            return FileDropRefusal::NoFile;
        }
    }
    if (facts.copyBusy) {
        return FileDropRefusal::CopyBusy;
    }
    return FileDropRefusal::None;
}

std::string_view fileDropRefusalReason(FileDropRefusal refusal) noexcept {
    switch (refusal) {
        case FileDropRefusal::None:
            return {};
        case FileDropRefusal::NoProject:
            return "no project is open";
        case FileDropRefusal::GameRunning:
            return "the game is running; stop it to add files";
        case FileDropRefusal::NoTarget:
            return "drop files onto the Assets panel";
        case FileDropRefusal::NoFile:
            return "the drop holds no file";
        case FileDropRefusal::CopyBusy:
            return "a previous drop is still copying";
    }
    return {};
}

std::string fileDropTooltipText(std::string_view assetsLabel, std::string_view destinationRelative,
                                FileDropRefusal refusal) {
    if (refusal != FileDropRefusal::None) {
        std::string text = "Cannot drop here: ";
        text += fileDropRefusalReason(refusal);
        return text;
    }
    std::string text = "Copy into ";
    text += assetsLabel;
    if (!destinationRelative.empty()) {
        text += '/';
        text += destinationRelative;
    }
    return text;
}

bool dropDestinationLocked(std::string_view destinationRelative, std::string_view operandRelative) noexcept {
    // The operand is a folder at or above the destination: the destination lies within it, segment by segment.
    return directoryWithin(destinationRelative, operandRelative);
}

DropLeafParts splitDropLeaf(std::string_view leaf, bool isDirectory) noexcept {
    if (isDirectory) {
        return {.stem = leaf, .suffix = {}};
    }
    const std::size_t dot = leaf.rfind('.');
    if (dot == std::string_view::npos || dot == 0U) {
        return {.stem = leaf, .suffix = {}};
    }
    return {.stem = std::string_view(leaf.data(), dot),
            .suffix = std::string_view(leaf.data() + dot, leaf.size() - dot)};
}

namespace {

// The listing plus, for every sidecar "X.meta", the name X it belongs to: an item must never adopt an orphan sidecar.
std::vector<std::string> takenNames(std::span<const std::string_view> listingNames) {
    std::vector<std::string> taken;
    taken.reserve(listingNames.size() * 2U);
    for (const std::string_view name : listingNames) {
        taken.emplace_back(name);
        if (isMetaFileName(name)) {
            taken.emplace_back(name.substr(0, name.size() - ASSET_META_SUFFIX.size()));
        }
    }
    return taken;
}

std::vector<std::string_view> viewsOf(const std::vector<std::string>& names) { return {names.begin(), names.end()}; }

}  // namespace

std::string dropFinalLeaf(std::string_view leaf, bool isDirectory, std::span<const std::string_view> listingNames) {
    const DropLeafParts parts = splitDropLeaf(leaf, isDirectory);
    const std::vector<std::string> taken = takenNames(listingNames);
    return uniqueAssetFileName(parts.stem, parts.suffix, viewsOf(taken), MAX_DROP_NAME_ATTEMPTS);
}

std::vector<std::string> dropStagingLeaves(std::size_t count, std::span<const std::string_view> listingNames) {
    std::vector<std::string> taken;
    taken.reserve(listingNames.size() + count);
    for (const std::string_view name : listingNames) {
        taken.emplace_back(name);
    }
    std::vector<std::string> leaves;
    leaves.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        std::string leaf = uniqueAssetFileName(DROP_STAGING_STEM, {}, viewsOf(taken), MAX_DROP_NAME_ATTEMPTS);
        if (leaf.empty()) {
            return {};
        }
        taken.push_back(leaf);
        leaves.push_back(std::move(leaf));
    }
    return leaves;
}

}  // namespace engine::editor
