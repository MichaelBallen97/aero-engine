// Aero Engine — the file-drop session's out-of-line half (task F.3.1). PURE std C++ and the engine's event type:
// no ImGui, no SDL, no logging, no filesystem. Every function here is total.
#include <aero/editor/file_drop.hpp>

namespace engine::editor {

void FileDropSession::feed(const platform::Event& event, std::string_view droppedText) {
    // (1) A finished session ignores everything until the tick's post-draw step resets it.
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
            // X11's refused drop sends no COMPLETE; Cocoa sends no mouse event during a drag.
            if (phaseValue == FileDropPhase::Dragging) {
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

}  // namespace engine::editor
