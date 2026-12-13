#pragma once
// Aero Engine — editor ImGui-on-engine host (task 2.1.1; Epic 2.1 opens the /editor layer). Engine
// and std types ONLY: no ImGui or SDL type appears here, so aero_editor and the GPU smoke test can
// include this header without becoming ImGui-aware — all ImGui/SDL_GPU code lives in
// editor/src/imgui_layer.cpp.
//
// Owns the process-global ImGui context + the SDL3/SDL_GPU3 backends + the master window's
// swapchain, and drives one ImGui frame over rhi::Device directly (not render::Renderer — ImGui's
// PrepareDrawData must run before the render pass opens, which Renderer::beginFrame does not allow
// for). Move-only; at most one live instance per process (ImGui's context is a process singleton).
// The Device, Window and Context passed to create() MUST outlive this layer.

#include <aero/rhi/handles.hpp>  // rhi::SwapchainHandle
#include <aero/rhi/types.hpp>    // rhi::Color

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace engine::rhi {
class Device;
}  // namespace engine::rhi

namespace engine::platform {
class Window;
class Context;
}  // namespace engine::platform

namespace engine::editor {

// task F.3.1: where ImGui is told the pointer is while a file is dragged over the window. Off feeds nothing; Live feeds
// the position on every frame; Leaving feeds "the mouse left" once and then goes Off.
enum class DragPointer : std::uint8_t { Off = 0, Live, Leaving };

class ImGuiLayer {
public:
    // nullopt (+ ERROR) if an ImGui context already exists, backend init fails, or the swapchain
    // cannot be created. persistLayout=false disables imgui.ini (the test path — no file written).
    // When true, the layer derives + owns the exe-relative ini path internally (it has SDL — D7),
    // so callers stay SDL-free. Installs the raw-event sink on ctx (D5) so ImGui receives every
    // event, including ones Context::pollEvent would otherwise translate-and-discard.
    // `iniPathOverride` EMPTY => the exe/pref-relative derivation that ships. Non-empty is used
    // verbatim, so a test can drive the layout-restore path without touching the real editor ini.
    [[nodiscard]] static std::optional<ImGuiLayer> create(rhi::Device& device, platform::Window& window,
                                                          platform::Context& ctx, bool persistLayout = true,
                                                          std::string_view iniPathOverride = {});

    // Teardown order (load-bearing): clear the raw-event sink -> device->waitIdle() -> SDLGPU3
    // shutdown -> SDL3 shutdown -> ImGui::DestroyContext() -> destroySwapchain(). A moved-from
    // layer is inert (no double DestroyContext).
    ~ImGuiLayer();
    ImGuiLayer(ImGuiLayer&&) noexcept;
    ImGuiLayer& operator=(ImGuiLayer&&) noexcept;
    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    // ImGui_ImplSDLGPU3_NewFrame + ImGui_ImplSDL3_NewFrame + the drag pointer's feed + ImGui::NewFrame, in that order.
    void beginFrame();

    // task F.3.1 (D11): a file drag moves no SDL mouse, so the position of the drag is fed to ImGui by hand, AFTER the
    // backend's own NewFrame (a focused window's host cursor is queued there, and the last position of a frame wins).
    // setDragPointer: Live at (x, y), fed on EVERY beginFrame until released. releaseDragPointer: with feedLeave, one
    // mouse-left position is fed and the pointer goes Off; without it, Off at once.
    void setDragPointer(float x, float y) noexcept;
    void releaseDragPointer(bool feedLeave) noexcept;
    [[nodiscard]] DragPointer dragPointer() const noexcept { return dragPointerState; }

    // ImGui::Render (called first, unconditionally, to keep NewFrame/Render balanced even when the
    // frame is skipped); acquire a command buffer + swapchain texture; PrepareDrawData (before the
    // render pass — mandatory, it records copy passes); begin a clear pass; RenderDrawData; end the
    // pass; submit (presents). Returns false when the window is not presentable (minimized) — NOT
    // an error, just skip the sleep-friendly frame.
    [[nodiscard]] bool endFrame(const rhi::Color& clearColor);

    // True when no imgui.ini was found/loaded at create() — drives the first-run DockBuilder default
    // layout. Derived from a filesystem check at create() time, not from live node introspection.
    [[nodiscard]] bool wantsDefaultLayout() const noexcept;

    // task E.6.1 (D8/D9): the UI scale the live style was built at -- displayScale / pixelDensity, quantised
    // to 0.05 and clamped to [0.5, 4] -- i.e. ImGui's style.FontScaleDpi, the one stored copy. 1.0 when
    // moved-from.
    [[nodiscard]] float uiScale() const noexcept;

private:
    ImGuiLayer(rhi::Device* device, platform::Context* ctx, platform::Window* window,  // all three outlive it
               rhi::SwapchainHandle swapchain, std::unique_ptr<std::string> ownedIniPath,
               bool wantsDefaultLayout) noexcept;

    rhi::Device* device = nullptr;
    platform::Context* ctx = nullptr;
    // task E.6.1: the window the layer was created for -- an ENGINE type, so this header stays SDL-free; the
    // .cpp resolves its native handle per frame to re-read the display scale (D8).
    platform::Window* window = nullptr;
    rhi::SwapchainHandle swapchain{};
    // Heap-stable backing for io.IniFilename (D7): ImGui stores the ini path by pointer, so it must
    // keep a fixed address for the context's life even as ImGuiLayer moves. A unique_ptr keeps the
    // std::string put (only the pointer moves), so io.IniFilename never dangles — SSO paths included.
    std::unique_ptr<std::string> ownedIniPath;
    bool defaultLayoutWanted = false;
    DragPointer dragPointerState = DragPointer::Off;  // task F.3.1
    float dragX = 0.0F;
    float dragY = 0.0F;
    bool live = false;  // moved-from inert (Window/Renderer precedent)
};

}  // namespace engine::editor
