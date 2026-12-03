// tests/editor/edit_actions_test.cpp -- task F.1.3: the ONE push path for the editor's Delete and Duplicate (EA1-EA4)
// and the Viewport's key gate (EA5), and the Edit items' predicate (EA6). Tier-0/ungated: a real
// CommandStack over a real World, no panel, no ImGui, no GPU. Do NOT define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN;
// shell_test.cpp supplies main().
#include <aero/core/log.hpp>
#include <aero/editor/command_stack.hpp>
#include <aero/editor/edit_actions.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/entity_commands.hpp>
#include <aero/editor/entity_ops.hpp>
#include <aero/editor/panel_context.hpp>
#include <aero/editor/play_session.hpp>
#include <aero/editor/project.hpp>
#include <aero/editor/selection.hpp>
#include <aero/scene/entity.hpp>
#include <aero/scene/transform.hpp>
#include <aero/scene/world.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstring>
#include <mutex>
#include <ostream>  // the 0.4.1 MSVC trap: a std::string_view is CHECKed below
#include <span>
#include <string>
#include <string_view>
#include <vector>

using engine::Entity;
using engine::Transform;
using engine::Vec3;
using engine::World;
using engine::editor::CameraGesture;
using engine::editor::CommandContext;
using engine::editor::CommandStack;
using engine::editor::DELETE_ENTITIES_COMMAND_LABEL;
using engine::editor::DUPLICATE_ENTITIES_COMMAND_LABEL;
using engine::editor::PanelContext;
using engine::editor::PlayControl;
using engine::editor::PlaySession;
using engine::editor::ProjectSession;
using engine::editor::pushDeleteEntities;
using engine::editor::pushDuplicateEntities;
using engine::editor::RootOrder;
using engine::editor::Selection;
using engine::editor::selectionEditEnabled;
using engine::editor::viewportEditKeysLive;
using engine::editor::ViewportEditKeyState;

namespace {

// Counts the WARN records that say a command "could not be applied" -- what CommandStack::push logs for a failing
// redo. Cleared in the destructor.
class RefusalWarnCapture {
public:
    RefusalWarnCapture() {
        engine::initLogging(engine::LogConfig{.level = engine::LogLevel::Trace, .console = false});
        engine::setLogCallback([this](const engine::LogRecord& record) {
            if (record.level != engine::LogLevel::Warn) {
                return;
            }
            const std::lock_guard<std::mutex> lock{mutex};
            warned += (std::string{record.message}.find("could not be applied") != std::string::npos) ? 1U : 0U;
        });
    }
    RefusalWarnCapture(const RefusalWarnCapture&) = delete;
    RefusalWarnCapture& operator=(const RefusalWarnCapture&) = delete;
    RefusalWarnCapture(RefusalWarnCapture&&) = delete;
    RefusalWarnCapture& operator=(RefusalWarnCapture&&) = delete;
    ~RefusalWarnCapture() {
        engine::setLogCallback({});
        engine::shutdownLogging();
    }

    [[nodiscard]] std::size_t count() const {
        const std::lock_guard<std::mutex> lock{mutex};
        return warned;
    }

private:
    mutable std::mutex mutex;
    std::size_t warned = 0;
};

// The panel context's pieces, owned in one place; `roots` is reconciled by `settle` once the entities exist.
struct EditFixture {
    World world;
    Selection selection;
    CommandStack commands;
    RootOrder roots;
    const ProjectSession project;
    PlaySession play;
    PanelContext context{world, selection, commands, roots, project, play};

    EditFixture() = default;
    EditFixture(const EditFixture&) = delete;
    EditFixture& operator=(const EditFixture&) = delete;
    EditFixture(EditFixture&&) = delete;
    EditFixture& operator=(EditFixture&&) = delete;
    ~EditFixture() = default;

    [[nodiscard]] Entity make(std::string_view name) {
        const Entity e = world.create();
        REQUIRE(world.setName(e, name));
        return e;
    }
    void settle() { roots.reconcile(world); }
    [[nodiscard]] CommandContext commandContext() { return CommandContext{world, selection, roots}; }
    [[nodiscard]] std::size_t entityCount() const noexcept { return world.entityCount(); }
};

[[nodiscard]] bool bitsEqual(const Transform& a, const Transform& b) {
    const auto* lhs = reinterpret_cast<const std::byte*>(&a);
    const auto* rhs = reinterpret_cast<const std::byte*>(&b);
    return std::memcmp(lhs, rhs, sizeof(Transform)) == 0;
}

}  // namespace

TEST_CASE("edit_actions: Delete pushes ONE entry and one Undo restores every entity and the selection (EA1)") {
    EditFixture fx;
    const Entity parent = fx.make("P");
    const Entity child = fx.make("C");
    const Entity lone = fx.make("L");
    REQUIRE(fx.world.setParent(child, parent));
    const Transform placed{.position = Vec3{3.0F, -1.5F, 0.25F}};
    REQUIRE(fx.world.add<Transform>(parent, placed) != nullptr);
    fx.settle();
    fx.selection.setAll(std::array<Entity, 2>{parent, lone});
    REQUIRE(fx.selection.primary() == lone);

    REQUIRE(pushDeleteEntities(fx.context, fx.selection.entities()));
    CHECK(fx.commands.count() == 1U);
    CHECK(fx.commands.undoLabel() == DELETE_ENTITIES_COMMAND_LABEL);
    CHECK_FALSE(fx.world.alive(parent));
    CHECK_FALSE(fx.world.alive(child));
    CHECK_FALSE(fx.world.alive(lone));
    CHECK(fx.selection.count() == 0U);

    CommandContext cmd = fx.commandContext();
    REQUIRE(fx.commands.undo(cmd));
    REQUIRE(fx.world.alive(parent));
    REQUIRE(fx.world.alive(child));
    REQUIRE(fx.world.alive(lone));
    CHECK(fx.world.name(parent) == "P");
    CHECK(fx.world.name(child) == "C");
    CHECK(fx.world.name(lone) == "L");
    CHECK(fx.world.parent(child) == parent);
    REQUIRE(fx.world.has<Transform>(parent));
    CHECK(bitsEqual(*fx.world.get<Transform>(parent), placed));
    CHECK(fx.selection.count() == 2U);
    CHECK(fx.selection.contains(parent));
    CHECK(fx.selection.contains(lone));
    CHECK(fx.selection.primary() == lone);
}

TEST_CASE("edit_actions: Duplicate pushes ONE entry and selects the copies, the last source's copy primary (EA2)") {
    EditFixture fx;
    const Entity a = fx.make("A");
    const Entity b = fx.make("B");
    fx.settle();
    fx.selection.setAll(std::array<Entity, 2>{a, b});
    const std::size_t before = fx.entityCount();

    REQUIRE(pushDuplicateEntities(fx.context, fx.selection.entities()));
    CHECK(fx.commands.count() == 1U);
    CHECK(fx.commands.undoLabel() == DUPLICATE_ENTITIES_COMMAND_LABEL);
    CHECK(fx.entityCount() == before + 2U);
    REQUIRE(fx.selection.count() == 2U);
    CHECK_FALSE(fx.selection.contains(a));
    CHECK_FALSE(fx.selection.contains(b));
    const std::vector<Entity> copies(fx.selection.entities().begin(), fx.selection.entities().end());
    CHECK(fx.world.name(copies[0]) == "A");
    CHECK(fx.world.name(copies[1]) == "B");
    CHECK(fx.selection.primary() == copies[1]);

    CommandContext cmd = fx.commandContext();
    REQUIRE(fx.commands.undo(cmd));
    CHECK(fx.entityCount() == before);
    CHECK(fx.selection.count() == 2U);
    CHECK(fx.selection.contains(a));
    CHECK(fx.selection.contains(b));
}

TEST_CASE("edit_actions: targets outside the selection leave the selection as it was after one Undo (EA7)") {
    EditFixture fx;
    const Entity a = fx.make("A");
    const Entity b = fx.make("B");
    const Entity c = fx.make("C");
    fx.settle();
    fx.selection.setAll(std::array<Entity, 2>{a, c});
    REQUIRE(fx.selection.primary() == c);
    const std::size_t before = fx.entityCount();

    SUBCASE("Delete of a row outside the selection") {
        const std::array<Entity, 1> targets{b};
        REQUIRE(pushDeleteEntities(fx.context, targets));
        REQUIRE_FALSE(fx.world.alive(b));
        CommandContext cmd = fx.commandContext();
        REQUIRE(fx.commands.undo(cmd));
        REQUIRE(fx.world.alive(b));
        CHECK(fx.selection.count() == 2U);
        CHECK(fx.selection.contains(a));
        CHECK(fx.selection.contains(c));
        CHECK_FALSE(fx.selection.contains(b));
        CHECK(fx.selection.primary() == c);
    }
    SUBCASE("Duplicate of a row outside the selection") {
        const std::array<Entity, 1> sources{b};
        REQUIRE(pushDuplicateEntities(fx.context, sources));
        REQUIRE(fx.entityCount() == before + 1U);
        CommandContext cmd = fx.commandContext();
        REQUIRE(fx.commands.undo(cmd));
        CHECK(fx.entityCount() == before);
        CHECK(fx.selection.count() == 2U);
        CHECK(fx.selection.contains(a));
        CHECK(fx.selection.contains(c));
        CHECK_FALSE(fx.selection.contains(b));
        CHECK(fx.selection.primary() == c);
    }
}

TEST_CASE("edit_actions: an empty target set builds no command, so nothing is recorded and nothing is logged (EA3)") {
    EditFixture fx;
    const Entity a = fx.make("A");
    fx.settle();
    fx.selection.setAll(std::array<Entity, 1>{a});
    REQUIRE(pushDuplicateEntities(fx.context, fx.selection.entities()));
    CommandContext cmd = fx.commandContext();
    REQUIRE(fx.commands.undo(cmd));
    REQUIRE(fx.commands.canRedo());
    const std::size_t entries = fx.commands.count();
    const std::size_t entities = fx.entityCount();
    const std::size_t selected = fx.selection.count();

    const RefusalWarnCapture capture;
    CHECK_FALSE(pushDeleteEntities(fx.context, std::span<const Entity>{}));
    CHECK_FALSE(pushDuplicateEntities(fx.context, std::span<const Entity>{}));
    CHECK(fx.commands.count() == entries);
    CHECK(fx.commands.canRedo());  // an empty push would have dropped the redo branch
    CHECK(fx.entityCount() == entities);
    CHECK(fx.selection.count() == selected);
    CHECK(capture.count() == 0U);
}

TEST_CASE("edit_actions: a playing or paused game refuses both edits and Stop lifts the refusal (EA4)") {
    EditFixture fx;
    const Entity a = fx.make("A");
    fx.settle();
    fx.selection.setAll(std::array<Entity, 1>{a});
    const std::size_t entities = fx.entityCount();

    const RefusalWarnCapture capture;
    fx.play.apply(PlayControl::Play);
    REQUIRE(fx.play.active());
    CHECK_FALSE(pushDeleteEntities(fx.context, fx.selection.entities()));
    CHECK_FALSE(pushDuplicateEntities(fx.context, fx.selection.entities()));
    CHECK(fx.commands.count() == 0U);
    CHECK(fx.entityCount() == entities);

    fx.play.apply(PlayControl::Pause);
    REQUIRE(fx.play.active());
    CHECK_FALSE(pushDeleteEntities(fx.context, fx.selection.entities()));
    CHECK_FALSE(pushDuplicateEntities(fx.context, fx.selection.entities()));
    CHECK(fx.commands.count() == 0U);
    CHECK(fx.entityCount() == entities);
    CHECK(fx.selection.count() == 1U);
    CHECK(capture.count() == 0U);

    fx.play.apply(PlayControl::Stop);
    REQUIRE_FALSE(fx.play.active());
    CHECK(pushDeleteEntities(fx.context, fx.selection.entities()));
    CHECK(fx.commands.count() == 1U);
    CHECK_FALSE(fx.world.alive(a));
}

TEST_CASE("edit_actions: the Viewport's edit keys are live for exactly one combination of the four terms (EA5)") {
    constexpr std::array<CameraGesture, 5> GESTURES{CameraGesture::None, CameraGesture::Orbit, CameraGesture::Pan,
                                                    CameraGesture::Dolly, CameraGesture::Fly};
    std::size_t combinations = 0;
    std::size_t live = 0;
    for (const bool play : {false, true}) {
        for (const CameraGesture gesture : GESTURES) {
            for (const bool gizmo : {false, true}) {
                for (const bool text : {false, true}) {
                    ++combinations;
                    const bool answer = viewportEditKeysLive(ViewportEditKeyState{
                        .playActive = play, .gesture = gesture, .gizmoUsing = gizmo, .textInputWanted = text});
                    const bool expected = !play && gesture == CameraGesture::None && !gizmo && !text;
                    CHECK(answer == expected);
                    live += answer ? 1U : 0U;
                }
            }
        }
    }
    CHECK(combinations == 40U);
    CHECK(live == 1U);

    // Each single term flipped from the live state refuses.
    const ViewportEditKeyState base{};
    REQUIRE(viewportEditKeysLive(base));
    CHECK_FALSE(viewportEditKeysLive(ViewportEditKeyState{.playActive = true}));
    CHECK_FALSE(viewportEditKeysLive(ViewportEditKeyState{.gesture = CameraGesture::Orbit}));
    CHECK_FALSE(viewportEditKeysLive(ViewportEditKeyState{.gesture = CameraGesture::Fly}));
    CHECK_FALSE(viewportEditKeysLive(ViewportEditKeyState{.gizmoUsing = true}));
    CHECK_FALSE(viewportEditKeysLive(ViewportEditKeyState{.textInputWanted = true}));
}

TEST_CASE("edit_actions: the Edit items are enabled for exactly an enabled scene with a selection (EA6)") {
    CHECK(selectionEditEnabled(true, true));
    CHECK_FALSE(selectionEditEnabled(true, false));
    CHECK_FALSE(selectionEditEnabled(false, true));
    CHECK_FALSE(selectionEditEnabled(false, false));
}
