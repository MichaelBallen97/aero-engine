#pragma once
// Aero Engine -- the ONE push path for the editor's Delete and Duplicate (task F.1.3, D1). ImGui-free by rule, like
// every header under editor/include. The Hierarchy's two actions, the Viewport's keys and the Edit menu's items all
// reach the history through the two functions below, so a refusal written here holds for every caller.
#include <aero/editor/panel_context.hpp>
#include <aero/scene/entity.hpp>

#include <span>

namespace engine::editor {

// Pushes the command the Hierarchy pushed before this task, with `context.selection.entities()` as the selection to
// restore, and returns whether a history entry was recorded. Builds NO command -- so there is no WARN, no entry and no
// dropped redo branch -- while the scene is locked (a game plays or is paused) or `targets` is empty.
bool pushDeleteEntities(PanelContext& context, std::span<const Entity> targets);
bool pushDuplicateEntities(PanelContext& context, std::span<const Entity> sources);

}  // namespace engine::editor
