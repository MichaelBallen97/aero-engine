// tests/editor/viewport_options_test.cpp -- task F.2.2: the viewport's options as one value, VW1-VW4. A TU of
// aero_editor_shell_test. Tier 0, every configuration, no #if. The pure value and its request resolution only: no
// ImGui, no GPU, no panel.
#include <aero/core/math.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/viewport_options.hpp>
#include <aero/render/tonemap.hpp>

#include <doctest/doctest.h>

#include <cstdint>
#include <cstring>
#include <limits>
#include <ostream>  // the 0.4.1 MSVC trap
#include <string_view>

namespace {

namespace ed = engine::editor;
namespace rd = engine::render;

}  // namespace

TEST_CASE("editor: ViewportOptions{} is the panel's own defaults, and the menu's labels are total (task F.2.2, VW1)") {
    const ed::ViewportOptions options{};
    CHECK(options.projection == ed::ProjectionMode::Perspective);
    CHECK(options.fovDegrees == 60);
    CHECK(options.tonemap == rd::TonemapParams{});
    CHECK(options.grid);
    CHECK(options.gizmos);
    CHECK(options.viewAxis);
    CHECK(options.stats);
    CHECK(options == ed::ViewportOptions{});

    CHECK(ed::VIEWPORT_FOV_MIN_DEGREES == 10);
    CHECK(ed::VIEWPORT_FOV_MAX_DEGREES == 120);
    CHECK(ed::VIEWPORT_FOV_DEFAULT_DEGREES == 60);
    CHECK(ed::VIEW_OPTIONS_SLIDER_FONT_MULTIPLE == 10.0F);
    // The camera's own default, in whole degrees: the two defaults cannot drift apart.
    CHECK(ed::VIEWPORT_FOV_DEFAULT_DEGREES == ed::viewportFovDegrees(ed::DEFAULT_FOV_Y));

    CHECK(std::string_view(ed::tonemapOperatorMenuLabel(rd::TonemapOperator::None)) == "None");
    CHECK(std::string_view(ed::tonemapOperatorMenuLabel(rd::TonemapOperator::Reinhard)) == "Reinhard");
    CHECK(std::string_view(ed::tonemapOperatorMenuLabel(rd::TonemapOperator::AcesApprox)) == "ACES");
    CHECK(std::string_view(ed::tonemapOperatorMenuLabel(rd::TonemapOperator::Count)) == "ACES");

    // ANTI-VACUITY: one changed field is not equal.
    ed::ViewportOptions changed = options;
    changed.fovDegrees = 61;
    CHECK_FALSE(changed == options);
}

TEST_CASE("editor: a camera's fov in radians rounds to whole degrees inside [10, 120] (task F.2.2, VW2)") {
    CHECK(ed::viewportFovDegrees(engine::radians(60.0F)) == 60);
    CHECK(ed::viewportFovDegrees(engine::radians(59.6F)) == 60);
    CHECK(ed::viewportFovDegrees(engine::radians(59.4F)) == 59);
    CHECK(ed::viewportFovDegrees(engine::radians(5.0F)) == 10);
    CHECK(ed::viewportFovDegrees(engine::radians(170.0F)) == 120);
    CHECK(ed::viewportFovDegrees(std::numeric_limits<float>::quiet_NaN()) == 60);
    CHECK(ed::viewportFovDegrees(std::numeric_limits<float>::infinity()) == 60);
    CHECK(ed::viewportFovDegrees(-std::numeric_limits<float>::infinity()) == 60);
}

TEST_CASE("editor: whole degrees clamp first, then convert to radians (task F.2.2, VW3)") {
    CHECK(ed::viewportFovRadians(60) == engine::radians(60.0F));
    CHECK(ed::viewportFovRadians(9) == engine::radians(10.0F));
    CHECK(ed::viewportFovRadians(121) == engine::radians(120.0F));
    CHECK(ed::viewportFovRadians(10) == engine::radians(10.0F));
    CHECK(ed::viewportFovRadians(120) == engine::radians(120.0F));
}

TEST_CASE(
    "editor: a viewport-options request keeps the fov in Orthographic and sanitizes the tonemap (task F.2.2, VW4)") {
    const ed::ViewportOptions current{};

    ed::ViewportOptions ortho = current;
    ortho.projection = ed::ProjectionMode::Orthographic;
    ortho.fovDegrees = 90;
    const ed::ViewportOptions orthoResolved = ed::resolveViewportOptionsRequest(current, ortho);
    CHECK(orthoResolved.projection == ed::ProjectionMode::Orthographic);
    CHECK(orthoResolved.fovDegrees == 60);

    ed::ViewportOptions persp = current;
    persp.fovDegrees = 90;
    CHECK(ed::resolveViewportOptionsRequest(current, persp).fovDegrees == 90);
    persp.fovDegrees = 200;
    CHECK(ed::resolveViewportOptionsRequest(current, persp).fovDegrees == 120);
    persp.fovDegrees = 1;
    CHECK(ed::resolveViewportOptionsRequest(current, persp).fovDegrees == 10);

    ed::ViewportOptions tone = current;
    tone.tonemap.exposure = std::numeric_limits<float>::quiet_NaN();
    CHECK(ed::resolveViewportOptionsRequest(current, tone).tonemap.exposure == 1.0F);
    tone.tonemap.exposure = 1.0e30F;
    CHECK(ed::resolveViewportOptionsRequest(current, tone).tonemap.exposure == 64.0F);
    tone.tonemap.exposure = 1.0F;
    tone.tonemap.curve = rd::TonemapOperator::Count;
    CHECK(ed::resolveViewportOptionsRequest(current, tone).tonemap.curve == rd::TonemapOperator::AcesApprox);

    // The four toggles pass through, each way.
    ed::ViewportOptions toggles = current;
    toggles.grid = false;
    toggles.gizmos = false;
    toggles.viewAxis = false;
    toggles.stats = false;
    const ed::ViewportOptions togglesResolved = ed::resolveViewportOptionsRequest(current, toggles);
    CHECK_FALSE(togglesResolved.grid);
    CHECK_FALSE(togglesResolved.gizmos);
    CHECK_FALSE(togglesResolved.viewAxis);
    CHECK_FALSE(togglesResolved.stats);
    // ANTI-VACUITY: an unchanged request resolves to the current value.
    CHECK(ed::resolveViewportOptionsRequest(current, current) == current);
}
