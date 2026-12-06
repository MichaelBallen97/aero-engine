#pragma once
// Aero Engine — src-private: the camera inset's chrome-free chain (task F.1.5). Its own PostProcess and RenderTarget,
// rendered through the viewport's one SceneRenderer with the selected camera as the override. A unit of its own
// because F.3.5's capture at save is a likely second caller. ImGui-free: the panel draws the texture.
//
// THE RESIZE-BEFORE-READ RULE, as material_preview.hpp states it: ImGui records an ImTextureID during the draw walk
// and binds it after the post-draw slot, while SDL frees a texture container at once on Vulkan and D3D12 and queues
// it only on Metal. So the colour target is reallocated in prepare(), which the panel calls from drawHud immediately
// BEFORE it reads nativeColorTexture(); render() resizes nothing and reads no handle on ImGui's behalf. I122(d) pins
// both orders as source text, because no local run can see the defect.
//
// The chain is built lazily, on the first drawn inset, and a failure latches: one ERROR, the inset hidden for the
// session, no retry per frame.
#include <aero/core/vfs.hpp>
#include <aero/render/lighting.hpp>
#include <aero/render/post_process.hpp>
#include <aero/render/render_target.hpp>
#include <aero/render/tonemap.hpp>
#include <aero/rhi/types.hpp>

#include <cstdint>
#include <optional>

namespace engine {
class World;
}  // namespace engine

namespace engine::rhi {
class Device;  // forward-declared, never #included here -- viewport_panel.hpp's own shape
}  // namespace engine::rhi

namespace engine::scene_render {
class SceneRenderer;
}  // namespace engine::scene_render

namespace engine::editor {

// Equal to the viewport's own quantum (viewport_panel.cpp static_asserts it), so at an equal drawn extent the two
// chains allocate equal textures.
inline constexpr std::uint32_t CAMERA_PREVIEW_EXTENT_QUANTUM = 64;

class CameraPreview {
public:
    // nullptr means permanently failed: the inset is never wanted and nothing is created.
    explicit CameraPreview(rhi::Device* deviceIn) noexcept;
    CameraPreview(const CameraPreview&) = delete;
    CameraPreview& operator=(const CameraPreview&) = delete;
    CameraPreview(CameraPreview&&) noexcept = default;
    CameraPreview& operator=(CameraPreview&&) noexcept = default;
    ~CameraPreview() = default;

    // THE RESIZE-BEFORE-READ POINT, called from drawHud only. Creates the chain on the first call, then resizes it to
    // `pixels`; true when nativeColorTexture() may be handed to ImGui this frame. `main` is the viewport's PostProcess:
    // the shared SceneRenderer's pipelines were built against its scene formats, so the preview's must match them.
    // A zero-area `pixels` returns false without latching; any real failure latches failed() and logs once.
    [[nodiscard]] bool prepare(const VirtualFileSystem& shaderVfs, rhi::Extent2D pixels,
                               const render::PostProcess& main);

    // A READ only: the native handle of the colour target, nullptr when not renderable.
    [[nodiscard]] void* nativeColorTexture() const noexcept;
    [[nodiscard]] rhi::Extent2D drawExtent() const noexcept;     // {0, 0} when not renderable
    [[nodiscard]] rhi::Extent2D textureExtent() const noexcept;  // the UV sub-rect's denominator
    [[nodiscard]] bool failed() const noexcept { return failedValue; }

    // One frame: clear, the scene through `renderer` from `camera`, the tonemap resolve. A null `camera` is the empty
    // frame -- the clear colour through the tonemap, with no scene render. Resizes nothing, calls no ImGui, and is a
    // no-op when not renderable.
    void render(World& world, scene_render::SceneRenderer& renderer, const render::CameraView* camera,
                const render::TonemapParams& tonemap);

    // The test seams' sources.
    [[nodiscard]] std::uint64_t renderCount() const noexcept { return renders; }
    [[nodiscard]] const std::optional<render::CameraView>& lastView() const noexcept { return lastViewValue; }
    [[nodiscard]] const render::RenderTarget* outputTarget() const noexcept { return target ? &*target : nullptr; }

private:
    void latchFailure(const char* verb, const char* which) noexcept;

    rhi::Device* device = nullptr;  // non-owning; outlives the preview
    std::optional<render::PostProcess> post;
    std::optional<render::RenderTarget> target;
    bool failedValue = false;
    std::uint64_t renders = 0;
    std::optional<render::CameraView> lastViewValue;
};

}  // namespace engine::editor
