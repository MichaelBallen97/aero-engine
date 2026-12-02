// Aero Engine -- the ONE push path for the editor's Delete and Duplicate (task F.1.3, D1). ImGui-free.
#include <aero/editor/command_stack.hpp>
#include <aero/editor/edit_actions.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/entity_commands.hpp>
#include <aero/editor/play_session.hpp>  // sceneLocked
#include <aero/editor/selection.hpp>

#include <memory>
#include <span>

namespace engine::editor {

// Both refusals come before a command exists: CommandStack::push logs a WARN for any redo that fails, and an empty
// capture fails its redo. The command's constructor copies both spans before push runs the redo that prunes the very
// Selection a caller's span may view, so nothing reads `targets` after the push statement begins.
bool pushDeleteEntities(PanelContext& context, std::span<const Entity> targets) {
    if (sceneLocked(context.play.mode()) || targets.empty()) {
        return false;
    }
    CommandContext cmd = toCommandContext(context);  // push() takes a CommandContext&: a named local
    return context.commands.push(cmd, std::make_unique<DeleteEntitiesCommand>(targets, context.selection.entities()));
}

bool pushDuplicateEntities(PanelContext& context, std::span<const Entity> sources) {
    if (sceneLocked(context.play.mode()) || sources.empty()) {
        return false;
    }
    CommandContext cmd = toCommandContext(context);
    return context.commands.push(cmd,
                                 std::make_unique<DuplicateEntitiesCommand>(sources, context.selection.entities()));
}

bool viewportEditKeysLive(const ViewportEditKeyState& state) noexcept {
    return !state.playActive && state.gesture == CameraGesture::None && !state.gizmoUsing && !state.textInputWanted;
}

bool selectionEditEnabled(bool editEnabled, bool hasSelection) noexcept { return editEnabled && hasSelection; }

}  // namespace engine::editor
