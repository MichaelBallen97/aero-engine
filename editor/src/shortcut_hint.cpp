// Aero Engine — the one chord spelling (task E.6.2, D10). The ONLY editor TU whose literals name a modifier.
#include <aero/editor/shortcut_hint.hpp>

namespace engine::editor {

std::string_view modifierName(HostOs os) noexcept {
    switch (os) {  // NO default: -- a fourth host is a clang-diagnostic-switch failure on the lint lane
        case HostOs::MacOs:
            return "Cmd";
        case HostOs::Windows:
        case HostOs::Linux:
            return "Ctrl";
    }
    return "Ctrl";
}

std::string chordHint(HostOs os, ChordModifiers mods, std::string_view key) {
    std::string hint;
    if (mods.macControl && os == HostOs::MacOs) {
        hint += "Ctrl+";
    }
    if (mods.ctrl) {
        hint += modifierName(os);
        hint += '+';
    }
    if (mods.alt) {
        hint += os == HostOs::MacOs ? "Option+" : "Alt+";
    }
    if (mods.shift) {
        hint += "Shift+";
    }
    hint += key;
    return hint;
}

std::string fullScreenChordHint(HostOs os) {
    switch (os) {  // NO default: -- a fourth host is a clang-diagnostic-switch failure on the lint lane
        case HostOs::MacOs:
            return chordHint(os, {.ctrl = true, .macControl = true}, "F");
        case HostOs::Windows:
        case HostOs::Linux:
            return "F11";
    }
    return "F11";
}

bool fullScreenChordBound(HostOs os) noexcept {
    switch (os) {  // NO default: the modifierName shape
        case HostOs::MacOs:
            return false;
        case HostOs::Windows:
        case HostOs::Linux:
            return true;
    }
    return true;
}

}  // namespace engine::editor
