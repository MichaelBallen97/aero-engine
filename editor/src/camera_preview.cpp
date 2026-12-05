// Aero Engine — src-private: the camera inset's chain (task F.1.5). See camera_preview.hpp for the ordering rule.
#include "camera_preview.hpp"

#include <aero/core/log.hpp>
#include <aero/editor/editor_theme.hpp>
#include <aero/render/post_process.hpp>
#include <aero/render/render_target.hpp>
#include <aero/rhi/device.hpp>
#include <aero/rhi/internal/native_device.hpp>
#include <aero/scene_render/scene_renderer.hpp>

#include "editor_theme_ui.hpp"  // toRhiColor, ImGui-free

#include <optional>
#include <utility>

namespace engine::editor {

CameraPreview::CameraPreview(rhi::Device* deviceIn) noexcept : device(deviceIn), failedValue(deviceIn == nullptr) {}

void CameraPreview::latchFailure(const char* verb, const char* which) noexcept {
    failedValue = true;
    post.reset();
    target.reset();
    AERO_LOG_ERROR("editor: the camera preview could not be {} ({}); the inset is hidden for this session", verb,
                   which);
}

bool CameraPreview::prepare(const VirtualFileSystem& shaderVfs, rhi::Extent2D pixels, const render::PostProcess& main) {
    if (failedValue || device == nullptr) {
        return false;
    }
    if (pixels.width == 0U || pixels.height == 0U) {
        return false;  // a zero-area request is no failure: the layout left nothing to draw
    }
    if (!post || !target) {
        post = render::PostProcess::create(*device, shaderVfs, pixels,
                                           {.outputColorFormat = rhi::TextureFormat::RGBA8Unorm,
                                            .outputDepthFormat = rhi::TextureFormat::Invalid,
                                            .quantum = CAMERA_PREVIEW_EXTENT_QUANTUM});
        if (!post) {
            latchFailure("created", "post-process");
            return false;
        }
        if (post->sceneColorFormat() != main.sceneColorFormat() ||
            post->sceneDepthFormat() != main.sceneDepthFormat()) {
            latchFailure("created", "scene formats differ from the viewport's");
            return false;
        }
        target = render::RenderTarget::create(
            *device, pixels,
            {.colorFormat = rhi::TextureFormat::RGBA8Unorm, .depth = false, .quantum = CAMERA_PREVIEW_EXTENT_QUANTUM});
        if (!target) {
            latchFailure("created", "output target");
            return false;
        }
    }
    // The two resizes are adjacent and driven by the same `pixels`, so the resolve's 1:1 blit holds by construction.
    // Either failure latches: the allocation has already freed the previous pair, so a handle read now would dangle.
    const bool sceneResized = post->resize(pixels);
    const bool outputResized = target->resize(pixels);
    if (!sceneResized || !outputResized) {
        latchFailure("resized", sceneResized ? "output target" : "HDR scene target");
        return false;
    }
    return true;
}

void* CameraPreview::nativeColorTexture() const noexcept {
    if (!target || device == nullptr) {
        return nullptr;
    }
    return rhi::internal::NativeDeviceAccessor::texture(*device, target->colorTexture());
}

rhi::Extent2D CameraPreview::drawExtent() const noexcept { return target ? target->drawExtent() : rhi::Extent2D{}; }

rhi::Extent2D CameraPreview::textureExtent() const noexcept {
    return target ? target->textureExtent() : rhi::Extent2D{};
}

void CameraPreview::render(World& world, scene_render::SceneRenderer& renderer, const render::CameraView* camera,
                           const render::TonemapParams& tonemap) {
    if (!post || !target) {
        return;
    }
    const rhi::Color clear = toRhiColor(EDITOR_THEME.clear.viewport);
    std::optional<render::Frame> sceneFrame = post->beginScene(clear);
    if (!sceneFrame) {
        return;
    }
    if (camera != nullptr) {
        renderer.render(world, *sceneFrame, camera);  // never a null override: that is Play's own camera walk
    }
    post->endScene(std::move(*sceneFrame));
    std::optional<render::Frame> outFrame = target->beginFrame(clear);
    if (!outFrame) {
        return;
    }
    post->resolve(*outFrame, tonemap);
    target->endFrame(std::move(*outFrame));
    ++renders;
    lastViewValue = camera != nullptr ? std::optional<render::CameraView>(*camera) : std::nullopt;
}

}  // namespace engine::editor
