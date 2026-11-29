// tests/editor/workflow_sample_test.cpp -- task F.1.1, Step 5: the Phase F gate project (FW1-FW6).
//
// samples/phase-F-workflow/project is committed data: a TypeScript project holding the Kenney rowboat, a cube
// standing behind the boat's oars, a script and a material, and two scenes. These cases read it in place, and copy
// it to a temporary directory before anything that would write (an asset scan writes sidecars and a cache).
//
// AERO_PHASEF_PROJECT_DIR and AERO_PHASEF_SAMPLE_DIR are paths, not flags: a missing directory is a REQUIRE
// failure, never a silent skip. No #if of any kind: the scene arms branch on sceneIoAvailable() at run time.

#include <aero/assets/cooked_mesh.hpp>
#include <aero/assets/mesh_cook.hpp>
#include <aero/core/guid.hpp>
#include <aero/core/math.hpp>
#include <aero/editor/asset_commands.hpp>
#include <aero/editor/asset_database.hpp>
#include <aero/editor/asset_meta.hpp>
#include <aero/editor/command_stack.hpp>
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/entity_ops.hpp>
#include <aero/editor/import_settings.hpp>
#include <aero/editor/instantiate_plan.hpp>
#include <aero/editor/mesh_cook_source.hpp>
#include <aero/editor/model_import.hpp>
#include <aero/editor/pick_geometry.hpp>
#include <aero/editor/project.hpp>
#include <aero/editor/scene_session.hpp>
#include <aero/editor/script_types.hpp>
#include <aero/editor/selection.hpp>
#include <aero/editor/text_file.hpp>
#include <aero/reflect/material_format.hpp>
#include <aero/scene/camera.hpp>
#include <aero/scene/entity.hpp>
#include <aero/scene/environment.hpp>
#include <aero/scene/light.hpp>
#include <aero/scene/mesh_renderer.hpp>
#include <aero/scene/script_component.hpp>
#include <aero/scene/transform.hpp>
#include <aero/scene/world.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>  // the 0.4.1 MSVC trap: this TU CHECKs std::string_view
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {

using engine::Entity;
using engine::Guid;
using engine::MeshRenderer;
using engine::ScriptComponent;
using engine::Transform;
using engine::Vec3;
using engine::World;

// The GUIDs in samples/phase-F-workflow/project/assets/**/*.meta.
constexpr std::string_view GLB_GUID = "f1100000000000000000000000000001";
constexpr std::string_view PNG_GUID = "f1100000000000000000000000000002";
constexpr std::string_view SCRIPT_GUID = "f1100000000000000000000000000003";
constexpr std::string_view MATERIAL_GUID = "f1100000000000000000000000000004";

// The committed files, project-relative.
constexpr std::string_view GLB_PATH = "assets/models/boat-row-large.glb";
constexpr std::string_view PNG_PATH = "assets/models/Textures/colormap.png";
constexpr std::string_view SCRIPT_PATH = "assets/scripts/bobber.ts";
constexpr std::string_view MATERIAL_PATH = "assets/materials/cube.aeromat";

[[nodiscard]] std::string projectRoot() { return std::string{AERO_PHASEF_PROJECT_DIR}; }
[[nodiscard]] std::string sampleRoot() { return std::string{AERO_PHASEF_SAMPLE_DIR}; }

// The whole file at `absolutePathUtf8` (binary-safe); the REQUIRE fails the case when it cannot be read.
[[nodiscard]] std::string readFile(std::string_view absolutePathUtf8) {
    const engine::editor::FileReadResult read = engine::editor::readTextFile(absolutePathUtf8);
    REQUIRE(read.text.has_value());
    return *read.text;
}

[[nodiscard]] std::string readProjectFile(std::string_view relative) {
    return readFile(projectRoot() + "/" + std::string{relative});
}

[[nodiscard]] Guid guidOfText(std::string_view text) {
    const std::optional<Guid> guid = engine::parseGuid(text);
    REQUIRE(guid.has_value());
    return *guid;
}

// A unique temp directory that removes itself (the play_scripts_test posture).
class TempDir {
public:
    TempDir() {
        std::error_code ec;
        const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
        static int counter = 0;  // doctest runs serially in one process; a plain counter is unique enough
        dirPath = base / ("aero_workflow_sample_test_" + std::to_string(++counter));
        std::filesystem::remove_all(dirPath, ec);
        std::filesystem::create_directories(dirPath, ec);
    }
    ~TempDir() {
        std::error_code ec;
        std::filesystem::remove_all(dirPath, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    TempDir(TempDir&&) = delete;
    TempDir& operator=(TempDir&&) = delete;

    [[nodiscard]] std::string utf8() const {
        const std::u8string bytes = dirPath.u8string();
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    [[nodiscard]] const std::filesystem::path& path() const noexcept { return dirPath; }

private:
    std::filesystem::path dirPath;
};

// project.json and tsconfig.json (copy_file), assets/ and scenes/ (recursive copy): what an open reads, minus the
// `Library/` it writes.
void copyProject(const TempDir& copy) {
    const std::filesystem::path source = std::filesystem::path{projectRoot()};
    std::error_code ec;
    const auto overwrite = std::filesystem::copy_options::overwrite_existing;
    for (const char* const leaf : {"project.json", "tsconfig.json"}) {
        std::filesystem::copy_file(source / leaf, copy.path() / leaf, overwrite, ec);
        REQUIRE_FALSE(ec);
    }
    for (const char* const leaf : {"assets", "scenes"}) {
        std::filesystem::copy(source / leaf, copy.path() / leaf, std::filesystem::copy_options::recursive, ec);
        REQUIRE_FALSE(ec);
    }
}

// The scene and its two stacks, the shape every scene-building case in this binary uses.
struct SceneRig {
    World world;
    engine::editor::Selection selection;
    engine::editor::RootOrder roots;
    engine::editor::CommandStack commands;
    engine::editor::CommandContext context{world, selection, roots};
};

// The first live entity named `name` in storage order; REQUIREs one.
[[nodiscard]] Entity entityNamed(const World& world, std::string_view name) {
    Entity found{};
    world.eachEntity([&](Entity entity) {
        if (!found.valid() && world.name(entity) == name) {
            found = entity;
        }
    });
    REQUIRE(found.valid());
    return found;
}

[[nodiscard]] std::vector<Entity> entitiesInOrder(const World& world) {
    std::vector<Entity> order;
    world.eachEntity([&](Entity entity) { order.push_back(entity); });
    return order;
}

[[nodiscard]] Transform transformOf(const World& world, Entity entity) {
    const auto* const transform = world.get<Transform>(entity);
    REQUIRE(transform != nullptr);
    return *transform;
}

// The gate model as the editor imports it for a drop: Full depth, default settings, no external buffers.
[[nodiscard]] engine::editor::ImportResult importGateModel() {
    const std::string bytes = readProjectFile(GLB_PATH);
    engine::editor::ImportResult imported = engine::editor::importModel(
        "boat-row-large.glb", "models", std::as_bytes(std::span<const char>{bytes.data(), bytes.size()}),
        engine::editor::ImportSettings{}, engine::editor::ImportDepth::Full, {});
    REQUIRE(imported.status == engine::editor::ImportStatus::Ok);
    return imported;
}

[[nodiscard]] Transform editorCameraPose() {
    const engine::editor::EditorCamera camera{};
    return Transform{.position = camera.position(), .rotation = camera.rotation()};
}

// The red cube: standing on y = 0, behind the hull's stern, seen from the default view through the right oar's box.
[[nodiscard]] Transform cubePose() {
    return Transform{.position = Vec3{0.7F, 0.25F, -1.7F}, .scale = Vec3{0.5F, 0.5F, 0.5F}};
}

// main.scene.json's World, by the editor's own functions: the default scene, a typed write for the camera, the sun's
// position and the cube, then a drop of the model at the origin.
void buildMainScene(SceneRig& rig, const engine::editor::InstantiatePlan& plan) {
    engine::editor::seedDefaultScene(rig.world);
    *rig.world.get<Transform>(entityNamed(rig.world, "Main Camera")) = editorCameraPose();
    rig.world.get<Transform>(entityNamed(rig.world, "Directional Light"))->position = Vec3{-3.5F, 2.5F, 1.0F};
    const Entity cube = entityNamed(rig.world, "Cube");
    *rig.world.get<Transform>(cube) = cubePose();
    rig.world.get<MeshRenderer>(cube)->color = Vec3{1.0F, 0.0F, 0.0F};
    REQUIRE(rig.commands.push(rig.context, std::make_unique<engine::editor::InstantiateAssetCommand>(
                                               plan, Entity{}, Transform{}, std::span<const Entity>{})));
}

// scripted.scene.json's World: the default scene with the cube carrying the material and the script.
void buildScriptedScene(World& world) {
    engine::editor::seedDefaultScene(world);
    const Entity cube = entityNamed(world, "Cube");
    world.get<MeshRenderer>(cube)->material = guidOfText(MATERIAL_GUID);
    world.add<ScriptComponent>(cube, ScriptComponent{.script = guidOfText(SCRIPT_GUID)});
}

[[nodiscard]] engine::MaterialDocument cubeMaterial() {
    engine::MaterialDocument material;
    material.name = "scripted cube";
    material.baseColorFactor = engine::Vec4{0.2F, 0.5F, 1.0F, 1.0F};
    material.metallicFactor = 0.0F;
    material.roughnessFactor = 0.6F;
    return material;
}

}  // namespace

TEST_CASE(
    "workflow sample: the project opens as a TypeScript project and its tsconfig is the one the editor writes "
    "(FW1)") {
    const std::string root = projectRoot();
    const engine::editor::ProjectLoadOutcome loaded = engine::editor::loadProjectFrom(root);
    REQUIRE(loaded.ok);
    CHECK(loaded.manifest.name == "phase-F-workflow");
    CHECK(loaded.manifest.language == engine::editor::ProjectLanguage::Ts);
    CHECK(loaded.manifest.assetsPath == "assets");
    CHECK(loaded.manifest.scenesPath == "scenes");
    CHECK(loaded.unknownKeys.empty());

    CHECK(readFile(root + "/tsconfig.json") == engine::editor::renderTsconfig("assets"));
    CHECK(readFile(root + "/.gitignore") == "/Library/\n");
}

TEST_CASE("workflow sample: each sidecar is the canonical one for its GUID and a scan writes nothing (FW2)") {
    const std::array<std::pair<std::string_view, std::string_view>, 4> metas = {{
        {GLB_PATH, GLB_GUID},
        {PNG_PATH, PNG_GUID},
        {SCRIPT_PATH, SCRIPT_GUID},
        {MATERIAL_PATH, MATERIAL_GUID},
    }};
    std::vector<Guid> guids;
    for (const auto& [path, guidText] : metas) {
        const std::string meta = readProjectFile(std::string{path} + ".meta");
        const Guid guid = guidOfText(guidText);
        CHECK(guid != Guid{});
        CHECK(meta == engine::editor::writeMetaText(guid));
        guids.push_back(guid);
    }
    for (std::size_t first = 0; first < guids.size(); ++first) {
        for (std::size_t second = first + 1; second < guids.size(); ++second) {
            CHECK(guids[first] != guids[second]);
        }
    }

    const TempDir copy;
    copyProject(copy);
    const std::string root = copy.utf8();
    engine::editor::AssetDatabase database;
    engine::GuidGenerator generator{0xF11ULL};
    const engine::editor::AssetScanReport report = database.rescan(root, root + "/assets", generator);
    CHECK(report.status == engine::editor::ScanStatus::Ok);
    CHECK(report.created == 0);
    CHECK(report.repaired == 0);
    CHECK(report.invalid == 0);
    CHECK(report.writeFailures.empty());
    for (const auto& [path, guidText] : metas) {
        CHECK(readFile(root + "/" + std::string{path} + ".meta") == readProjectFile(std::string{path} + ".meta"));
        const std::string relative = std::string{path}.substr(std::string_view{"assets/"}.size());
        const engine::editor::AssetRecord* const record = database.findByPath(relative);
        REQUIRE(record != nullptr);
        CHECK(record->state == engine::editor::AssetMetaState::Ok);
        CHECK(engine::formatGuid(record->guid) == guidText);
    }
}

TEST_CASE("workflow sample: the vendored bytes are the Kenney files and the licence keeps its CRLF (FW3)") {
    const std::string hull = readProjectFile(GLB_PATH);
    const std::string colormap = readProjectFile(PNG_PATH);
    const std::string sail = readFile(sampleRoot() + "/drag-in/boat-sail-a.glb");
    const std::string dragColormap = readFile(sampleRoot() + "/drag-in/Textures/colormap.png");
    CHECK(hull.size() == 15988U);
    CHECK(colormap.size() == 8814U);
    CHECK(sail.size() == 35276U);
    CHECK(dragColormap.size() == 8814U);
    CHECK(colormap == dragColormap);

    const std::string license = readFile(sampleRoot() + "/drag-in/License.txt");
    CHECK(license.find("\r\n") != std::string::npos);
    CHECK(license.find("Creative Commons Zero, CC0") != std::string::npos);
}

TEST_CASE("workflow sample: the main scene is what a drop of the model beside the default scene makes (FW4)") {
    if (!engine::editor::sceneIoAvailable()) {
        CHECK_FALSE(engine::editor::sceneIoAvailable());
        return;
    }
    const std::string text = readProjectFile("scenes/main.scene.json");
    SceneRig loaded;
    const engine::editor::SceneOpenOutcome opened =
        engine::editor::openSceneText(loaded.context, loaded.commands, text);
    REQUIRE(opened.ok);
    CHECK(opened.skipped == 0);
    CHECK(opened.failed == 0);
    const World& world = loaded.world;
    REQUIRE(world.entityCount() == 7);

    // The default scene's entities, and what differs from it.
    World seeded;
    engine::editor::seedDefaultScene(seeded);
    const Transform pose = editorCameraPose();
    const Entity camera = entityNamed(world, "Main Camera");
    CHECK(transformOf(world, camera) == pose);
    CHECK(world.has<engine::Camera>(camera));

    const Entity light = entityNamed(world, "Directional Light");
    Transform sun = transformOf(seeded, entityNamed(seeded, "Directional Light"));
    sun.position = Vec3{-3.5F, 2.5F, 1.0F};
    CHECK(transformOf(world, light) == sun);
    REQUIRE(world.get<engine::DirectionalLight>(light) != nullptr);
    CHECK(*world.get<engine::DirectionalLight>(light) ==
          *seeded.get<engine::DirectionalLight>(entityNamed(seeded, "Directional Light")));

    const Entity environment = entityNamed(world, "Environment");
    CHECK_FALSE(world.has<Transform>(environment));
    REQUIRE(world.get<engine::Environment>(environment) != nullptr);
    CHECK(*world.get<engine::Environment>(environment) ==
          *seeded.get<engine::Environment>(entityNamed(seeded, "Environment")));

    const Entity cube = entityNamed(world, "Cube");
    CHECK(transformOf(world, cube) == cubePose());
    const auto* const cubeRenderer = world.get<MeshRenderer>(cube);
    REQUIRE(cubeRenderer != nullptr);
    CHECK(cubeRenderer->primitive == 0U);
    CHECK(cubeRenderer->color == Vec3{1.0F, 0.0F, 0.0F});
    CHECK(cubeRenderer->mesh == Guid{});
    CHECK(cubeRenderer->material == Guid{});

    // The boat subtree, node for node against the plan a drop builds: the last three entities, in plan order.
    const engine::editor::ImportResult imported = importGateModel();
    const Guid glb = guidOfText(GLB_GUID);
    const engine::editor::InstantiatePlan plan =
        engine::editor::buildInstantiatePlan(imported.model, "boat-row-large", glb);
    REQUIRE(plan.ok);
    REQUIRE(plan.nodes.size() == 3);
    const std::vector<Entity> order = entitiesInOrder(world);
    REQUIRE(order.size() == 7);
    const std::size_t firstBoat = order.size() - plan.nodes.size();
    for (std::size_t slot = 0; slot < plan.nodes.size(); ++slot) {
        const engine::editor::InstantiatePlanNode& node = plan.nodes[slot];
        const Entity entity = order[firstBoat + slot];
        CAPTURE(slot);
        CHECK(world.name(entity) == node.name);
        if (slot == 0) {
            CHECK_FALSE(world.parent(entity).valid());
            CHECK(transformOf(world, entity) == Transform{});
        } else {
            CHECK(world.parent(entity) == order[firstBoat + node.parentSlot]);
            CHECK(transformOf(world, entity) ==
                  Transform{.position = node.translation, .rotation = node.rotation, .scale = node.scale});
        }
        const auto* const renderer = world.get<MeshRenderer>(entity);
        if (node.mesh == Guid{}) {
            CHECK(renderer == nullptr);
        } else {
            REQUIRE(renderer != nullptr);
            CHECK(renderer->mesh == glb);
            CHECK(renderer->meshIndex == node.meshIndex);
            CHECK(renderer->material == Guid{});
        }
    }
    CHECK(world.name(order[firstBoat + 1]) == "boat-row-large");
    CHECK(world.name(order[firstBoat + 2]) == "paddles");
    CHECK(world.get<MeshRenderer>(order[firstBoat + 1])->meshIndex == 0U);
    CHECK(world.get<MeshRenderer>(order[firstBoat + 2])->meshIndex == 1U);

    // The file is what the editor would write for it, and what the drop builds.
    const std::optional<std::string> again = engine::editor::sceneToText(world);
    REQUIRE(again.has_value());
    CHECK(*again == text);
    SceneRig built;
    buildMainScene(built, plan);
    const std::optional<std::string> builtText = engine::editor::sceneToText(built.world);
    REQUIRE(builtText.has_value());
    CHECK(*builtText == text);
}

TEST_CASE("workflow sample: the scripted scene is the default scene with its cube scripted and painted (FW5)") {
    const std::string materialText = readProjectFile(MATERIAL_PATH);
    const engine::MaterialParseResult parsed = engine::parseMaterial(materialText);
    REQUIRE(parsed.document.has_value());
    CHECK(engine::writeMaterialText(*parsed.document) == materialText);
    CHECK(engine::writeMaterialText(cubeMaterial()) == materialText);
    CHECK(parsed.document->metallicFactor == 0.0F);
    CHECK_FALSE(parsed.document->doubleSided);

    const std::string script = readProjectFile(SCRIPT_PATH);
    const bool hasSpeed = script.starts_with("const SPEED =") || script.find("\nconst SPEED =") != std::string::npos;
    CHECK(hasSpeed);

    if (!engine::editor::sceneIoAvailable()) {
        CHECK_FALSE(engine::editor::sceneIoAvailable());
        return;
    }
    const std::string text = readProjectFile("scenes/scripted.scene.json");
    SceneRig loaded;
    const engine::editor::SceneOpenOutcome opened =
        engine::editor::openSceneText(loaded.context, loaded.commands, text);
    REQUIRE(opened.ok);
    CHECK(opened.skipped == 0);
    CHECK(opened.failed == 0);
    const World& world = loaded.world;
    CHECK(world.entityCount() == 4);
    CHECK(world.componentCount<ScriptComponent>() == 1);
    const Entity cube = entityNamed(world, "Cube");
    const auto* const scripted = world.get<ScriptComponent>(cube);
    REQUIRE(scripted != nullptr);
    CHECK(scripted->script == guidOfText(SCRIPT_GUID));
    const auto* const renderer = world.get<MeshRenderer>(cube);
    REQUIRE(renderer != nullptr);
    CHECK(renderer->material == guidOfText(MATERIAL_GUID));

    World expected;
    buildScriptedScene(expected);
    const std::optional<std::string> expectedText = engine::editor::sceneToText(expected);
    REQUIRE(expectedText.has_value());
    CHECK(*expectedText == text);
    const std::optional<std::string> again = engine::editor::sceneToText(world);
    REQUIRE(again.has_value());
    CHECK(*again == text);
}

TEST_CASE("workflow sample: the gate model's triangles and boxes are the ones the opening case needs (FW6)") {
    const engine::editor::ImportResult imported = importGateModel();
    const engine::assets::MeshCookResult cooked =
        engine::editor::cookImportedModel(imported.model, guidOfText(GLB_GUID));
    REQUIRE(cooked.status == engine::assets::MeshCookStatus::Ok);
    REQUIRE_FALSE(cooked.bytes.empty());
    const engine::assets::CookedMeshParseResult parsed = engine::assets::parseCookedMesh(cooked.bytes);
    REQUIRE(parsed.status == engine::assets::CookedMeshStatus::Ok);
    const engine::editor::PickMeshGeometry geometry = engine::editor::pickGeometryFromCookedMesh(parsed.mesh);

    CHECK(geometry.positions.size() == 258U);
    CHECK(geometry.sections.size() == 1U);
    CHECK(geometry.indices.size() == 522U);
    REQUIRE(geometry.submeshes.size() == 2U);
    CHECK(geometry.submeshes[0].sourceMeshIndex == 0U);
    CHECK(geometry.submeshes[0].indexCount == 354U);
    CHECK(geometry.submeshes[0].materialIndex == 0U);
    CHECK(geometry.submeshes[1].sourceMeshIndex == 1U);
    CHECK(geometry.submeshes[1].indexCount == 168U);
    CHECK(geometry.submeshes[1].materialIndex == 0U);
    CHECK(geometry.retainedBytes() == 5184U);

    REQUIRE(parsed.mesh.submeshes.size() == 2U);
    const engine::assets::CookedBounds& hull = parsed.mesh.submeshes[0].bounds;
    const engine::assets::CookedBounds& paddles = parsed.mesh.submeshes[1].bounds;
    CHECK(paddles.min.x == -1.3742690086364746F);
    CHECK(paddles.max.x == 1.3742690086364746F);
    CHECK(paddles.min.y == 0.0F);
    CHECK(paddles.max.y == 0.7919595837593079F);
    CHECK(paddles.min.z == -0.15119999647140503F);
    CHECK(paddles.max.z == 0.15119999647140503F);
    CHECK(hull.min.x == -0.7139999866485596F);
    CHECK(hull.max.x == 0.7139999866485596F);
    CHECK(hull.min.y == -6.767919641759458e-17F);
    CHECK(hull.max.y == 0.6399999856948853F);
    CHECK(hull.min.z == -1.4260733127593994F);
    CHECK(hull.max.z == 1.4260733127593994F);
}
