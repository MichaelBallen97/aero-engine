#pragma once
// Aero Engine -- the ONE push path for the editor's Delete and Duplicate (task F.1.3, D1). ImGui-free by rule, like
// every header under editor/include. The Hierarchy's two actions, the Viewport's keys and the Edit menu's items all
// reach the history through the two functions below, so a refusal written here holds for every caller.
#include <aero/editor/editor_camera.hpp>  // CameraGesture
#include <aero/editor/panel_context.hpp>
#include <aero/scene/entity.hpp>

#include <cstdint>
#include <span>

namespace engine::editor {

// Pushes the command the Hierarchy pushed before this task, with `context.selection.entities()` as the selection to
// restore, and returns whether a history entry was recorded. Builds NO command -- so there is no WARN, no entry and no
// dropped redo branch -- while the scene is locked (a game plays or is paused) or `targets` is empty.
bool pushDeleteEntities(PanelContext& context, std::span<const Entity> targets);
bool pushDuplicateEntities(PanelContext& context, std::span<const Entity> sources);

// What the Viewport's Delete, Backspace and Cmd/Ctrl+D read each frame, as plain values (the panel reads ImGui and
// ImGuizmo, this header names neither). The keys are live only when a game is not playing or paused, no camera
// gesture is held, no gizmo drag is in flight and no text field wants the keyboard.
struct ViewportEditKeyState {
    bool playActive = false;
    CameraGesture gesture = CameraGesture::None;  // the LATCHED gesture: any held one, not only the fly's
    bool gizmoUsing = false;
    bool textInputWanted = false;
};

[[nodiscard]] bool viewportEditKeysLive(const ViewportEditKeyState& state) noexcept;

// What an item of the Edit menu does to the scene's selection (task F.1.3). The menu bar records one; the shell
// applies it through the shared path above, whichever panel holds the keyboard.
enum class EditAction : std::uint8_t { Duplicate = 0, Delete };

// Whether Edit > Duplicate and Edit > Delete are enabled: the edit gate (no modal, no locked scene) is open and
// something is selected. One predicate for the items and for the request seam that stands in for a click.
[[nodiscard]] bool selectionEditEnabled(bool editEnabled, bool hasSelection) noexcept;

}  // namespace engine::editor
