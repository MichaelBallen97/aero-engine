// Aero Engine — aero_editor: the editor executable. Thin bootstrap over EditorApp (task 2.1.3):
// Context -> prefs -> resolve -> Window -> Device -> EditorApp::create()/run(). The frame loop, event handling and
// every ImGui call live in aero::editor_core (EditorApp::tick()) — this file is ImGui-free.
#include <aero/core/log.hpp>
#include <aero/editor/editor_app.hpp>
#include <aero/editor/editor_prefs.hpp>
#include <aero/editor/editor_window.hpp>
#include <aero/editor/project.hpp>
#include <aero/platform/platform.hpp>
#include <aero/rhi/device.hpp>

#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace {
// docs/04: no exceptions across a public API boundary — main() is this executable's outermost one.
int runEditor(std::string_view rootArg) {
    using namespace engine;  // exe TU (not a header) — docs/04 forbids this only in headers
    // task 4.7.1 (D9): the editor's pads are read through the system drivers, so a pad connected before or during Play
    // reaches the game while it has focus. They are read only while the editor window is in front; on Windows a
    // DirectInput start-up can stall (R38).
    platform::Context ctx{
        platform::ContextConfig{.gamepads = platform::GamepadDrivers::System, .hideMenuBarInFullScreen = true}};
    if (!ctx.valid()) {
        AERO_LOG_CRITICAL("editor: platform init failed");
        return 1;
    }
    // task F.2.1 (C1): the window opens where the preferences say, or full screen on a first run. The corrupt flag is
    // ignored here: EditorApp::create reads the same file and logs the one WARN. The scale is unknown until the
    // window exists, so the start-up fit uses scale 1 and EditorApp::create applies the scaled minimum (A13).
    bool prefsCorrupt = false;
    const editor::EditorPrefs prefs = editor::readEditorPrefs(editor::defaultEditorPrefsPath(), prefsCorrupt);
    const std::vector<platform::DisplayInfo> displays = ctx.displays();
    const editor::EditorWindowStart start =
        editor::resolveStartupWindow(prefs.window, displays, editor::editorMinimumWindowSize(1.0F));
    std::optional<platform::Window> window = ctx.createWindow(editor::editorWindowConfig(start));
    if (!window) {
        return 1;
    }
    std::optional<rhi::Device> device = rhi::Device::create();
    if (!device) {
        AERO_LOG_CRITICAL("editor: no GPU device");
        return 1;
    }
    // RAII order ctx -> window -> device -> app is load-bearing: ~EditorApp runs before ~Device/~Window/~Context.
    std::optional<editor::EditorApp> app =
        editor::EditorApp::create(*device, *window, ctx, {.projectPath = std::string(rootArg), .managedWindow = start});
    if (!app) {
        AERO_LOG_CRITICAL("editor: EditorApp::create failed");
        return 1;
    }
    return app->run();
}
}  // namespace

int main(int argc, char** argv) {
    // Task 2.6.1: an optional argv[1] is the PROJECT to open -- either the project directory or a
    // path to its project.json; both normalize to the same root (AC-17). With no argument the editor
    // opens the most recent project that still has a project.json on disk, and with none of those it
    // opens in the no-project state and shows the Welcome window (D0). NOT validated here (2.2.4's
    // D17, preserved): an unusable path is one ERROR plus the no-project state, and the editor must
    // still open, dock and quit. Extra arguments are ignored; there is no CLI to speak of yet.
    try {
        return runEditor(argc > 1 ? argv[1] : "");
    } catch (const std::exception& e) {
        AERO_LOG_CRITICAL("aero_editor: unexpected exception: {}", e.what());
        return 1;
    } catch (...) {
        AERO_LOG_CRITICAL("aero_editor: unexpected exception");
        return 1;
    }
}
