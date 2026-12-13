// Aero Engine — the file-drop session, its verdict and its words (task F.3.1, DF1-DF10) and the copy job's names, lock,
// classification and worker (DF11-DF27; DF28 and DF31 for the button rule, DF29, DF30 and DF32 for the resume). Tier 0:
// aero_editor_shell_test, no ImGui, no GPU, no window; the copy cases do bounded disk I/O under a scratch directory.
#include <aero/editor/file_drop.hpp>
#include <aero/editor/project_files.hpp>
#include <aero/editor/text_file.hpp>
#include <aero/platform/event.hpp>

#include "../../editor/src/file_drop_copy.hpp"

#include <doctest/doctest.h>

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <ostream>  // the 0.4.1 MSVC trap: this TU CHECKs std::string_view
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace ed = engine::editor;
namespace pf = engine::platform;

namespace {

[[nodiscard]] pf::Event dropEvent(pf::EventType type, float x, float y) {
    pf::Event event;
    event.type = type;
    event.drop = pf::DropData{.x = x, .y = y};
    return event;
}

[[nodiscard]] pf::Event mouseEvent(pf::EventType type) {
    pf::Event event;
    event.type = type;
    return event;
}

void feedFile(ed::FileDropSession& session, std::string_view path, float x = 1.0F, float y = 2.0F) {
    session.feed(dropEvent(pf::EventType::DropFile, x, y), path, false);
}

// The comment-stripped lines of a source file under editor/src -- the editorSourceCodeLines rule
// (imgui_layer_test.cpp), copied file-locally: a citation in PROSE must never satisfy or break a gate about CODE.
[[nodiscard]] std::vector<std::string> sourceCodeLines(std::string_view absolutePathUtf8) {
    const ed::FileReadResult read = ed::readTextFile(absolutePathUtf8);
    REQUIRE(read.text.has_value());
    std::vector<std::string> code;
    std::string_view remaining = *read.text;
    while (true) {
        const std::size_t newline = remaining.find('\n');
        const std::string_view line = newline == std::string_view::npos ? remaining : remaining.substr(0, newline);
        const std::size_t commentStart = line.find("//");
        code.emplace_back(commentStart == std::string_view::npos ? line : line.substr(0, commentStart));
        if (newline == std::string_view::npos) {
            break;
        }
        remaining.remove_prefix(newline + 1U);
    }
    return code;
}

}  // namespace

TEST_CASE("file drop: POSITION, two FILEs and COMPLETE with no BEGIN make a drop of both (task F.3.1, DF1)") {
    // THE MISTAKE: a session that waits for a BEGIN the Windows fallback never sends.
    ed::FileDropSession session;
    CHECK(session.phase() == ed::FileDropPhase::Idle);
    session.feed(dropEvent(pf::EventType::DropPosition, 10.0F, 20.0F), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Dragging);
    feedFile(session, "/tmp/a.glb");
    feedFile(session, "/tmp/b.png");
    session.feed(dropEvent(pf::EventType::DropComplete, 30.0F, 40.0F), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Dropped);
    CHECK(session.endedByComplete());
    REQUIRE(session.files().size() == 2U);
    CHECK(session.files()[0] == "/tmp/a.glb");
    CHECK(session.files()[1] == "/tmp/b.png");
    CHECK(session.hasPointer());
    CHECK(session.pointerX() == 30.0F);
    CHECK(session.pointerY() == 40.0F);
}

TEST_CASE("file drop: a BEGIN alone is no position, a POSITION is (task F.3.1, DF2)") {
    // THE MISTAKE: BEGIN's (0, 0) fed as a position -- a hover on the top-left panel.
    ed::FileDropSession session;
    session.feed(dropEvent(pf::EventType::DropBegin, 0.0F, 0.0F), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Dragging);
    CHECK_FALSE(session.hasPointer());
    session.feed(dropEvent(pf::EventType::DropPosition, 5.0F, 6.0F), {}, false);
    CHECK(session.hasPointer());
    CHECK(session.pointerX() == 5.0F);
    CHECK(session.pointerY() == 6.0F);
}

TEST_CASE("file drop: a COMPLETE with nothing dropped is an abandoned drag (task F.3.1, DF3)") {
    // THE MISTAKE: a leave read as an empty drop, so it logs a refusal.
    ed::FileDropSession session;
    session.feed(dropEvent(pf::EventType::DropBegin, 0.0F, 0.0F), {}, false);
    session.feed(dropEvent(pf::EventType::DropPosition, 5.0F, 6.0F), {}, false);
    session.feed(dropEvent(pf::EventType::DropComplete, 7.0F, 8.0F), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Abandoned);
    CHECK(session.endedByComplete());
    CHECK(session.files().empty());
    CHECK(session.textItems() == 0U);
}

TEST_CASE("file drop: text is counted, never kept as a path (task F.3.1, DF4)") {
    // THE MISTAKE: a text-only drop dropped silently (rule 4 owes a WARN), or text kept as a path.
    ed::FileDropSession textOnly;
    textOnly.feed(dropEvent(pf::EventType::DropText, 1.0F, 1.0F), "some words", false);
    textOnly.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    CHECK(textOnly.phase() == ed::FileDropPhase::Dropped);
    CHECK(textOnly.files().empty());
    CHECK(textOnly.textItems() == 1U);

    ed::FileDropSession both;
    both.feed(dropEvent(pf::EventType::DropText, 1.0F, 1.0F), "some words", false);
    feedFile(both, "/tmp/a.glb");
    both.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    CHECK(both.phase() == ed::FileDropPhase::Dropped);
    CHECK(both.files().size() == 1U);
    CHECK(both.textItems() == 1U);
}

TEST_CASE("file drop: a mouse event with no button held ends a live drag as abandoned (task F.3.1, DF5)") {
    // THE MISTAKE: X11's refused drop leaving a session live forever.
    ed::FileDropSession moved;
    moved.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    moved.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);
    CHECK(moved.phase() == ed::FileDropPhase::Abandoned);
    CHECK_FALSE(moved.endedByComplete());

    ed::FileDropSession pressed;
    pressed.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    pressed.feed(mouseEvent(pf::EventType::MouseButtonDown), {}, false);
    CHECK(pressed.phase() == ed::FileDropPhase::Abandoned);

    ed::FileDropSession released;
    released.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    released.feed(mouseEvent(pf::EventType::MouseButtonUp), {}, false);
    CHECK(released.phase() == ed::FileDropPhase::Abandoned);

    moved.reset();
    CHECK(moved.phase() == ed::FileDropPhase::Idle);
    moved.feed(dropEvent(pf::EventType::DropPosition, 2.0F, 3.0F), {}, false);
    CHECK(moved.phase() == ed::FileDropPhase::Dragging);
    CHECK(moved.files().empty());
    CHECK(moved.pointerX() == 2.0F);
}

TEST_CASE("file drop: an empty path adds nothing, a finished session ignores more, reset clears (task F.3.1, DF6)") {
    // THE MISTAKE: a second drag merged into an undrained one.
    ed::FileDropSession session;
    session.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);  // Idle: nothing changes
    CHECK(session.phase() == ed::FileDropPhase::Idle);
    CHECK_FALSE(session.hasPointer());

    session.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    feedFile(session, "");
    CHECK(session.files().empty());
    feedFile(session, "/tmp/a.glb", 4.0F, 5.0F);
    session.feed(dropEvent(pf::EventType::DropComplete, 4.0F, 5.0F), {}, false);
    REQUIRE(session.phase() == ed::FileDropPhase::Dropped);

    feedFile(session, "/tmp/late.glb", 9.0F, 9.0F);
    session.feed(dropEvent(pf::EventType::DropPosition, 9.0F, 9.0F), {}, false);
    session.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Dropped);
    CHECK(session.files().size() == 1U);
    CHECK(session.pointerX() == 4.0F);

    session.reset();
    CHECK(session.phase() == ed::FileDropPhase::Idle);
    CHECK(session.files().empty());
    CHECK(session.textItems() == 0U);
    CHECK_FALSE(session.hasPointer());
    CHECK_FALSE(session.endedByComplete());
}

TEST_CASE("file drop: the verdict runs D14's rules in order, and the hover asks only three (task F.3.1, DF7)") {
    // THE MISTAKE: rules out of order; the hover refusing for want of files it cannot have.
    using ed::FileDropRefusal;
    using ed::FileDropStage;
    ed::FileDropFacts facts{
        .projectOpen = false, .gameRunning = true, .hasTarget = false, .hasFile = false, .copyBusy = true};
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::NoProject);
    facts.projectOpen = true;
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::GameRunning);
    facts.gameRunning = false;
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::NoTarget);
    facts.hasTarget = true;
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::NoFile);
    facts.hasFile = true;
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::CopyBusy);
    facts.copyBusy = false;
    CHECK(ed::fileDropVerdict(facts, FileDropStage::Commit) == FileDropRefusal::None);

    // Each rule alone.
    const ed::FileDropFacts clear{
        .projectOpen = true, .gameRunning = false, .hasTarget = true, .hasFile = true, .copyBusy = false};
    ed::FileDropFacts noProject = clear;
    noProject.projectOpen = false;
    CHECK(ed::fileDropVerdict(noProject, FileDropStage::Commit) == FileDropRefusal::NoProject);
    ed::FileDropFacts running = clear;
    running.gameRunning = true;
    CHECK(ed::fileDropVerdict(running, FileDropStage::Commit) == FileDropRefusal::GameRunning);
    ed::FileDropFacts noTarget = clear;
    noTarget.hasTarget = false;
    CHECK(ed::fileDropVerdict(noTarget, FileDropStage::Commit) == FileDropRefusal::NoTarget);
    ed::FileDropFacts noFile = clear;
    noFile.hasFile = false;
    CHECK(ed::fileDropVerdict(noFile, FileDropStage::Commit) == FileDropRefusal::NoFile);
    ed::FileDropFacts busy = clear;
    busy.copyBusy = true;
    CHECK(ed::fileDropVerdict(busy, FileDropStage::Commit) == FileDropRefusal::CopyBusy);

    // The hover: the target is the panel's own hover and the files arrive only at the drop.
    CHECK(ed::fileDropVerdict(noTarget, FileDropStage::Hover) == FileDropRefusal::None);
    CHECK(ed::fileDropVerdict(noFile, FileDropStage::Hover) == FileDropRefusal::None);
    CHECK(ed::fileDropVerdict(noProject, FileDropStage::Hover) == FileDropRefusal::NoProject);
    CHECK(ed::fileDropVerdict(running, FileDropStage::Hover) == FileDropRefusal::GameRunning);
    CHECK(ed::fileDropVerdict(busy, FileDropStage::Hover) == FileDropRefusal::CopyBusy);
    CHECK(ed::fileDropVerdict(clear, FileDropStage::Hover) == FileDropRefusal::None);
}

TEST_CASE("file drop: every refusal has its own sentence, with no stop (task F.3.1, DF8)") {
    // THE MISTAKE: two refusals sharing a sentence, so a WARN cannot say which.
    using ed::FileDropRefusal;
    CHECK(ed::fileDropRefusalReason(FileDropRefusal::None).empty());
    constexpr std::array<FileDropRefusal, 5> REFUSALS{FileDropRefusal::NoProject, FileDropRefusal::GameRunning,
                                                      FileDropRefusal::NoTarget, FileDropRefusal::NoFile,
                                                      FileDropRefusal::CopyBusy};
    std::set<std::string_view> seen;
    for (const FileDropRefusal refusal : REFUSALS) {
        const std::string_view reason = ed::fileDropRefusalReason(refusal);
        CAPTURE(reason);
        CHECK_FALSE(reason.empty());
        CHECK_FALSE(reason.ends_with('.'));
        CHECK(seen.insert(reason).second);
    }
    CHECK(seen.size() == REFUSALS.size());
}

TEST_CASE("file drop: the tooltip names the destination, or the refusal (task F.3.1, DF9)") {
    // THE MISTAKE: a root rendered `assets/`, or a refusal that still names a destination.
    using ed::FileDropRefusal;
    CHECK(ed::fileDropTooltipText("assets", "", FileDropRefusal::None) == "Copy into assets");
    CHECK(ed::fileDropTooltipText("assets", "models/props", FileDropRefusal::None) == "Copy into assets/models/props");
    const std::string refused = ed::fileDropTooltipText("assets", "models", FileDropRefusal::GameRunning);
    CHECK(refused == "Cannot drop here: " + std::string(ed::fileDropRefusalReason(FileDropRefusal::GameRunning)));
    CHECK(refused.find("models") == std::string::npos);
}

TEST_CASE("file drop: the pure session names no filesystem, log, ImGui or SDL symbol (task F.3.1, DF10)") {
    // THE MISTAKE: the pure session growing a side effect.
    const std::vector<std::string> code = sourceCodeLines(AERO_EDITOR_SRC_DIR "/file_drop.cpp");
    REQUIRE(code.size() > 10U);
    for (const std::string_view needle : {"std::filesystem", "AERO_LOG", "ImGui::", "SDL_"}) {
        CAPTURE(needle);
        for (const std::string& line : code) {
            CHECK(line.find(needle) == std::string::npos);
        }
    }
    const std::vector<std::string> header = sourceCodeLines(AERO_EDITOR_INCLUDE_DIR "/aero/editor/file_drop.hpp");
    for (const std::string& line : header) {
        CHECK(line.find("<filesystem>") == std::string::npos);
    }
}

// ================================================================================================
// The copy job: names, lock, classification, the worker (DF11-DF22)
// ================================================================================================

namespace {

class DropTempDir {
public:
    DropTempDir() {
        std::error_code ec;
        const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
        static int counter = 0;  // doctest runs serially in one process
        dirPath = base / ("aero_file_drop_test_" + std::to_string(++counter));
        std::filesystem::remove_all(dirPath, ec);
        std::filesystem::create_directories(dirPath, ec);
    }
    ~DropTempDir() {
        std::error_code ec;
        std::filesystem::permissions(dirPath, std::filesystem::perms::owner_all, std::filesystem::perm_options::add,
                                     ec);
        std::filesystem::remove_all(dirPath, ec);
    }
    DropTempDir(const DropTempDir&) = delete;
    DropTempDir& operator=(const DropTempDir&) = delete;
    DropTempDir(DropTempDir&&) = delete;
    DropTempDir& operator=(DropTempDir&&) = delete;

    [[nodiscard]] std::string utf8() const {
        const std::u8string bytes = dirPath.u8string();
        std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        for (char& c : text) {
            if (c == '\\') {
                c = '/';
            }
        }
        return text;
    }
    [[nodiscard]] std::string join(std::string_view leaf) const { return utf8() + '/' + std::string(leaf); }

private:
    std::filesystem::path dirPath;
};

[[nodiscard]] std::filesystem::path pathOf(std::string_view utf8) {
    const std::u8string bytes(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size());
    return std::filesystem::path(bytes);
}

void makeDirs(std::string_view absolute) {
    std::error_code ec;
    std::filesystem::create_directories(pathOf(absolute), ec);
    REQUIRE_FALSE(ec);
}

void writeBytes(std::string_view absolute, std::string_view bytes) {
    std::ofstream out(pathOf(absolute), std::ios::binary | std::ios::trunc);
    REQUIRE(static_cast<bool>(out));
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

[[nodiscard]] std::string readBytes(std::string_view absolute) {
    std::ifstream in(pathOf(absolute), std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

[[nodiscard]] bool existsPath(std::string_view absolute) {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::symlink_status(pathOf(absolute), ec));
}

// True when the link was made; a platform that refuses (Windows without Developer Mode) reports false.
[[nodiscard]] bool makeFileLink(std::string_view target, std::string_view link) {
    std::error_code ec;
    std::filesystem::create_symlink(pathOf(target), pathOf(link), ec);
    return !ec;
}
[[nodiscard]] bool makeDirectoryLink(std::string_view target, std::string_view link) {
    std::error_code ec;
    std::filesystem::create_directory_symlink(pathOf(target), pathOf(link), ec);
    return !ec;
}

// A named pipe through the shell, so no preprocessor arm is needed: where `mkfifo` is absent (Windows) the path is
// simply not a FIFO afterwards and the caller reports the skip.
[[nodiscard]] bool makeFifo(std::string_view absolute) {
    const std::string command = "mkfifo '" + std::string(absolute) + "' > /dev/null 2>&1";
    const int status = std::system(command.c_str());  // NOLINT(cert-env33-c, concurrency-mt-unsafe)
    std::error_code ec;
    return status == 0 && std::filesystem::is_fifo(pathOf(absolute), ec);
}

[[nodiscard]] std::vector<std::string_view> views(const std::vector<std::string>& names) {
    return {names.begin(), names.end()};
}

[[nodiscard]] std::string pseudoRandomBytes(std::size_t count, std::uint32_t seed) {
    std::mt19937 engine(seed);
    std::string bytes(count, '\0');
    for (char& byte : bytes) {
        byte = static_cast<char>(engine() & 0xFFU);
    }
    return bytes;
}

[[nodiscard]] ed::FileDropJobSpec specOver(const DropTempDir& assets, std::string_view destination) {
    ed::FileDropJobSpec spec;
    spec.projectRoot = assets.join("project");
    spec.assetsRoot = assets.utf8();
    spec.destinationRelative = std::string(destination);
    return spec;
}

[[nodiscard]] bool waitFinished(const ed::FileDropCopy& job, std::chrono::milliseconds cap) {
    const auto deadline = std::chrono::steady_clock::now() + cap;
    while (!job.finished()) {
        if (std::chrono::steady_clock::now() > deadline) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return true;
}

[[nodiscard]] std::string rawText(std::string_view absolutePathUtf8) {
    const ed::FileReadResult read = ed::readTextFile(absolutePathUtf8);
    REQUIRE(read.text.has_value());
    return *read.text;
}

}  // namespace

TEST_CASE("file drop: a copy locks the destination and the folders above it, nothing else (task F.3.1, DF11)") {
    // THE MISTAKE: a raw string prefix ("model" locking "models"), or a child of the destination refused.
    CHECK(ed::dropDestinationLocked("models/props", "models"));
    CHECK(ed::dropDestinationLocked("models/props", "models/props"));
    CHECK_FALSE(ed::dropDestinationLocked("models/props", "models/props/x"));
    CHECK_FALSE(ed::dropDestinationLocked("models/props", "model"));
    CHECK_FALSE(ed::dropDestinationLocked("models/props", "models2"));
    CHECK_FALSE(ed::dropDestinationLocked("models", ""));
    CHECK_FALSE(ed::dropDestinationLocked("", "models"));
    CHECK_FALSE(ed::dropDestinationLocked("", ""));
}

TEST_CASE("file drop: a leaf splits at its last dot, a free name stays and a taken one counts up (task F.3.1, DF12)") {
    // THE MISTAKE: an orphan sidecar adopted; a byte-wise compare on a case-insensitive volume; a folder split at its
    // dot.
    const auto parts = [](std::string_view leaf, bool isDirectory) {
        const ed::DropLeafParts split = ed::splitDropLeaf(leaf, isDirectory);
        return std::pair<std::string, std::string>(std::string(split.stem), std::string(split.suffix));
    };
    using Parts = std::pair<std::string, std::string>;
    CHECK(parts("boat.glb", false) == Parts("boat", ".glb"));
    CHECK(parts("a.tar.gz", false) == Parts("a.tar", ".gz"));
    CHECK(parts("noext", false) == Parts("noext", ""));
    CHECK(parts(".env", false) == Parts(".env", ""));
    CHECK(parts("trailing.", false) == Parts("trailing", "."));
    CHECK(parts("my.models", true) == Parts("my.models", ""));

    const std::vector<std::string> taken = {"Boat.GLB", "boat-2.glb.meta"};
    CHECK(ed::dropFinalLeaf("boat.glb", false, views(taken)) == "boat-3.glb");
    const std::vector<std::string> folders = {"Models"};
    CHECK(ed::dropFinalLeaf("models", true, views(folders)) == "models-2");
    CHECK(ed::dropFinalLeaf("free.png", false, views(taken)) == "free.png");
    // A name whose sidecar is present is taken even when the name itself is not listed.
    const std::vector<std::string> orphan = {"wood.png.meta"};
    CHECK(ed::dropFinalLeaf("wood.png", false, views(orphan)) == "wood-2.png");

    std::vector<std::string> crowded;
    crowded.emplace_back("a.bin");
    for (std::size_t n = 2; n <= ed::MAX_DROP_NAME_ATTEMPTS; ++n) {
        crowded.push_back("a-" + std::to_string(n) + ".bin");
    }
    CHECK(ed::dropFinalLeaf("a.bin", false, views(crowded)).empty());
}

TEST_CASE("file drop: staging leaves are distinct, free and hidden (task F.3.1, DF13)") {
    // THE MISTAKE: two items sharing one staging entry.
    const std::vector<std::string> listing = {".aero-drop", "x"};
    const std::vector<std::string> leaves = ed::dropStagingLeaves(3, views(listing));
    REQUIRE(leaves.size() == 3U);
    CHECK(leaves[0] == ".aero-drop-2");
    CHECK(leaves[1] == ".aero-drop-3");
    CHECK(leaves[2] == ".aero-drop-4");
    for (const std::string& leaf : leaves) {
        CHECK(ed::isHiddenName(leaf));
    }
    const std::vector<std::string> none;
    const std::vector<std::string> fresh = ed::dropStagingLeaves(2, views(none));
    REQUIRE(fresh.size() == 2U);
    CHECK(fresh[0] == ".aero-drop");
    CHECK(fresh[1] == ".aero-drop-2");
    CHECK(ed::dropStagingLeaves(0, views(none)).empty());
}

TEST_CASE("file drop: an item is judged by both containment directions and its own kind (task F.3.1, DF14)") {
    // THE MISTAKE: containment tested in one direction only; a trailing separator giving an empty leaf.
    const DropTempDir base;
    const std::string project = base.join("P");
    makeDirs(project + "/assets");
    writeBytes(project + "/project.json", "{}");
    writeBytes(project + "/assets/a.png", "png");
    makeDirs(base.join("outdir"));
    writeBytes(base.join("out.txt"), "text");
    writeBytes(base.join("x.meta"), "meta");

    CHECK(ed::classifyDropItem(project + "/assets/a.png", project).refusal == ed::DropItemRefusal::InsideProject);
    CHECK(ed::classifyDropItem(project + "/project.json", project).refusal == ed::DropItemRefusal::InsideProject);
    CHECK(ed::classifyDropItem(project, project).refusal == ed::DropItemRefusal::InsideProject);
    CHECK(ed::classifyDropItem(base.utf8(), project).refusal == ed::DropItemRefusal::ContainsProject);

    const ed::DropItemCheck file = ed::classifyDropItem(base.join("out.txt"), project);
    CHECK(file.refusal == ed::DropItemRefusal::None);
    CHECK(file.leaf == "out.txt");
    CHECK_FALSE(file.isDirectory);

    const ed::DropItemCheck folder = ed::classifyDropItem(base.join("outdir") + "/", project);
    CHECK(folder.refusal == ed::DropItemRefusal::None);
    CHECK(folder.leaf == "outdir");
    CHECK(folder.isDirectory);

    CHECK(ed::classifyDropItem(base.join("missing.png"), project).refusal == ed::DropItemRefusal::Gone);
    CHECK(ed::classifyDropItem(base.join("x.meta"), project).refusal == ed::DropItemRefusal::Sidecar);
}

TEST_CASE("file drop: no link is followed, yet a path through one into the project is caught (task F.3.1, DF15)") {
    // THE MISTAKE: lexical-only containment; a link followed into its target.
    const DropTempDir base;
    const std::string project = base.join("P");
    makeDirs(project + "/assets");
    writeBytes(project + "/assets/a.png", "png");
    writeBytes(base.join("real.txt"), "text");

    if (!makeDirectoryLink(project + "/assets", base.join("L"))) {
        MESSAGE("directory link skipped: this platform refuses create_directory_symlink");
    } else {
        CHECK(ed::classifyDropItem(base.join("L") + "/a.png", project).refusal == ed::DropItemRefusal::InsideProject);
        CHECK(ed::classifyDropItem(base.join("L"), project).refusal == ed::DropItemRefusal::SymbolicLink);
    }
    if (!makeFileLink(base.join("real.txt"), base.join("flink"))) {
        MESSAGE("file link skipped: this platform refuses create_symlink");
    } else {
        CHECK(ed::classifyDropItem(base.join("flink"), project).refusal == ed::DropItemRefusal::SymbolicLink);
    }
    if (!makeFifo(base.join("pipe"))) {
        MESSAGE("FIFO skipped: this platform has no mkfifo");
    } else {
        CHECK(ed::classifyDropItem(base.join("pipe"), project).refusal == ed::DropItemRefusal::Special);
    }
}

TEST_CASE("file drop: a folder copies whole, skipping links, sidecars and special files (task F.3.1, DF16)") {
    // THE MISTAKE: a symlink followed; a sidecar copied; a hidden or roster file dropped.
    const DropTempDir src;
    const DropTempDir assets;
    const std::string pack = src.join("pack");
    makeDirs(pack + "/sub");
    writeBytes(pack + "/a.png", "alpha");
    writeBytes(pack + "/.hidden", "secret");
    writeBytes(pack + "/Thumbs.db", "roster");
    writeBytes(pack + "/sub/b.txt", "beta");
    writeBytes(pack + "/sub/c.meta", "sidecar");
    const bool linked = makeFileLink(pack + "/a.png", pack + "/link");
    const bool piped = makeFifo(pack + "/pipe");

    ed::FileDropJobSpec spec = specOver(assets, "");
    spec.items.push_back(
        ed::FileDropItem{.sourceAbsolute = pack, .leaf = "pack", .isDirectory = true, .stagingLeaf = ".aero-drop"});
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Copied);
    CHECK(results[0].error.empty());
    CHECK(results[0].skippedLinks == (linked ? 1U : 0U));
    CHECK(results[0].skippedSidecars == 1U);
    CHECK(results[0].skippedSpecial == (piped ? 1U : 0U));
    const std::string staged = assets.join(".aero-drop");
    CHECK(readBytes(staged + "/a.png") == "alpha");
    CHECK(readBytes(staged + "/.hidden") == "secret");
    CHECK(readBytes(staged + "/Thumbs.db") == "roster");
    CHECK(readBytes(staged + "/sub/b.txt") == "beta");
    CHECK_FALSE(existsPath(staged + "/sub/c.meta"));
    CHECK_FALSE(existsPath(staged + "/link"));
    CHECK_FALSE(existsPath(staged + "/pipe"));
}

TEST_CASE("file drop: one unreadable file fails its item and no other (task F.3.1, DF17)") {
    // THE MISTAKE: an error swallowed into Copied, or one bad item failing the whole drop.
    const DropTempDir src;
    const DropTempDir assets;
    makeDirs(src.join("bad"));
    writeBytes(src.join("bad/ok.txt"), "fine");
    writeBytes(src.join("bad/bad.txt"), "locked");
    writeBytes(src.join("good.txt"), "good");
    std::error_code ec;
    std::filesystem::permissions(pathOf(src.join("bad/bad.txt")), std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace, ec);
    REQUIRE_FALSE(ec);
    {
        const std::ifstream probe(pathOf(src.join("bad/bad.txt")));
        if (probe.is_open()) {
            MESSAGE("skipped: the mode bits do not stop this process reading (root, or a platform without them)");
            return;
        }
    }

    ed::FileDropJobSpec spec = specOver(assets, "");
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = src.join("bad"), .leaf = "bad", .isDirectory = true, .stagingLeaf = ".aero-drop"});
    spec.items.push_back(ed::FileDropItem{.sourceAbsolute = src.join("good.txt"),
                                          .leaf = "good.txt",
                                          .isDirectory = false,
                                          .stagingLeaf = ".aero-drop-2"});
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 2U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK_FALSE(results[0].error.empty());
    CHECK(existsPath(assets.join(".aero-drop")));
    CHECK(results[1].status == ed::DropCopyStatus::Copied);
    CHECK(readBytes(assets.join(".aero-drop-2")) == "good");
}

TEST_CASE("file drop: a stopped copy creates nothing and a vanished source fails (task F.3.1, DF18)") {
    // THE MISTAKE: a cancelled copy that runs to completion; a vanished source reported Copied.
    const DropTempDir src;
    const DropTempDir assets;
    writeBytes(src.join("a.txt"), "a");
    writeBytes(src.join("b.txt"), "b");

    ed::FileDropJobSpec spec = specOver(assets, "");
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = src.join("a.txt"), .leaf = "a.txt", .isDirectory = false, .stagingLeaf = ".aero-drop"});
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = src.join("b.txt"), .leaf = "b.txt", .isDirectory = false, .stagingLeaf = ".aero-drop-2"});
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stopped{true};
    ed::runDropCopy(spec, results, stopped);
    REQUIRE(results.size() == 2U);
    CHECK(results[0].status == ed::DropCopyStatus::Stopped);
    CHECK(results[1].status == ed::DropCopyStatus::Stopped);
    CHECK_FALSE(existsPath(assets.join(".aero-drop")));
    CHECK_FALSE(existsPath(assets.join(".aero-drop-2")));

    std::error_code ec;
    std::filesystem::remove(pathOf(src.join("a.txt")), ec);
    const std::atomic<bool> running{false};
    ed::runDropCopy(spec, results, running);
    REQUIRE(results.size() == 2U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK_FALSE(results[0].error.empty());
    CHECK(results[1].status == ed::DropCopyStatus::Copied);
}

TEST_CASE("file drop: a big file copies byte-equal; no existing staging entry is overwritten (task F.3.1, DF19)") {
    // THE MISTAKE: overwrite_existing.
    const DropTempDir src;
    const DropTempDir assets;
    const std::string bytes = pseudoRandomBytes(std::size_t{3} * 1024U * 1024U, 19U);
    writeBytes(src.join("big.bin"), bytes);

    ed::FileDropJobSpec spec = specOver(assets, "");
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = src.join("big.bin"), .leaf = "big.bin", .isDirectory = false, .stagingLeaf = ".aero-drop"});
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);
    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Copied);
    CHECK(readBytes(assets.join(".aero-drop")) == bytes);

    writeBytes(assets.join(".aero-drop"), "precious");
    ed::runDropCopy(spec, results, stop);
    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK(readBytes(assets.join(".aero-drop")) == "precious");

    // A staging FOLDER that is already there is refused the same way: it is never adopted.
    const DropTempDir folderSrc;
    makeDirs(folderSrc.join("pack"));
    writeBytes(folderSrc.join("pack/a.txt"), "a");
    makeDirs(assets.join(".aero-drop-2"));
    ed::FileDropJobSpec folderSpec = specOver(assets, "");
    folderSpec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = folderSrc.join("pack"), .leaf = "pack", .isDirectory = true, .stagingLeaf = ".aero-drop-2"});
    ed::runDropCopy(folderSpec, results, stop);
    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK_FALSE(existsPath(assets.join(".aero-drop-2/a.txt")));
}

TEST_CASE("file drop: a held job waits for release; an unreleased one is destroyed uncopied (task F.3.1, DF20)") {
    // THE MISTAKE: a hold that copies anyway; a destructor that deadlocks on a held job.
    const DropTempDir src;
    const DropTempDir assets;
    writeBytes(src.join("a.txt"), "held");

    const auto makeSpec = [&] {
        ed::FileDropJobSpec spec = specOver(assets, "");
        spec.items.push_back(ed::FileDropItem{
            .sourceAbsolute = src.join("a.txt"), .leaf = "a.txt", .isDirectory = false, .stagingLeaf = ".aero-drop"});
        return spec;
    };
    {
        std::unique_ptr<ed::FileDropCopy> job = ed::FileDropCopy::start(makeSpec(), true);
        REQUIRE(job != nullptr);
        CHECK_FALSE(waitFinished(*job, std::chrono::milliseconds(200)));
        CHECK_FALSE(existsPath(assets.join(".aero-drop")));
        job->release();
        REQUIRE(waitFinished(*job, std::chrono::milliseconds(10000)));
        job->join();
        job->join();  // idempotent
        REQUIRE(job->results().size() == 1U);
        CHECK(job->results()[0].status == ed::DropCopyStatus::Copied);
        CHECK(readBytes(assets.join(".aero-drop")) == "held");
        CHECK(job->spec().items.size() == 1U);
    }
    const DropTempDir other;
    ed::FileDropJobSpec spec = specOver(other, "");
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = src.join("a.txt"), .leaf = "a.txt", .isDirectory = false, .stagingLeaf = ".aero-drop"});
    {
        const std::unique_ptr<ed::FileDropCopy> job = ed::FileDropCopy::start(std::move(spec), true);
        REQUIRE(job != nullptr);
    }
    CHECK_FALSE(existsPath(other.join(".aero-drop")));
}

TEST_CASE("file drop: the worker's source names no log, database, scene or UI and no delete (task F.3.1, DF21)") {
    // THE MISTAKE: a worker that logs or touches the database; a second thread site.
    const std::string worker = rawText(AERO_EDITOR_SRC_DIR "/file_drop_copy.cpp");
    REQUIRE(worker.size() > 500U);
    for (const std::string_view needle : {"AERO_LOG", "AssetDatabase", "World", "ImGui", "remove", "rename"}) {
        CAPTURE(needle);
        CHECK(worker.find(needle) == std::string::npos);
    }
    std::size_t threadSites = 0;
    std::set<std::string> namingFiles;
    std::error_code ec;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(AERO_EDITOR_SRC_DIR, ec)) {
        if (entry.path().extension() != ".cpp") {
            continue;
        }
        const std::u8string name = entry.path().filename().u8string();
        const std::string leaf(reinterpret_cast<const char*>(name.data()), name.size());
        for (const std::string& line : sourceCodeLines(std::string(AERO_EDITOR_SRC_DIR) + "/" + leaf)) {
            if (line.find("std::thread") != std::string::npos) {
                namingFiles.insert(leaf);
                ++threadSites;
            }
        }
    }
    CHECK_FALSE(ec);
    CHECK(threadSites >= 1U);
    CHECK(namingFiles == std::set<std::string>{"file_drop_copy.cpp"});
}

TEST_CASE(
    "file drop: a hidden folder and a roster file are refused by name, a sidecar by its kind (task F.3.1, DF22)") {
    // THE MISTAKE: a top-level item the final rename would refuse, copied and then trashed.
    const DropTempDir base;
    const std::string project = base.join("P");
    makeDirs(project + "/assets");
    makeDirs(base.join(".cache"));
    writeBytes(base.join("Thumbs.db"), "t");
    writeBytes(base.join("x.meta"), "m");

    const ed::DropItemCheck hidden = ed::classifyDropItem(base.join(".cache"), project);
    CHECK(hidden.refusal == ed::DropItemRefusal::BadName);
    CHECK(hidden.isDirectory);
    CHECK(hidden.leaf == ".cache");
    CHECK(ed::classifyDropItem(base.join("Thumbs.db"), project).refusal == ed::DropItemRefusal::BadName);
    CHECK(ed::classifyDropItem(base.join("x.meta"), project).refusal == ed::DropItemRefusal::Sidecar);
}

// ================================================================================================
// The worker judges each source again before it opens it (DF23-DF25)
// ================================================================================================

namespace {

// A project `P` under `base` with project.json and assets/, and a spec over it: root P, assets root P/assets.
[[nodiscard]] ed::FileDropJobSpec projectSpecOver(const DropTempDir& base) {
    makeDirs(base.join("P/assets"));
    writeBytes(base.join("P/project.json"), "{}");
    ed::FileDropJobSpec spec;
    spec.projectRoot = base.join("P");
    spec.assetsRoot = base.join("P/assets");
    return spec;
}

// Clears `leaf` under `base` so a link can take its place.
void clearEntry(const DropTempDir& base, std::string_view leaf) {
    std::error_code ec;
    std::filesystem::remove_all(pathOf(base.join(leaf)), ec);
    REQUIRE_FALSE(ec);
}

}  // namespace

TEST_CASE("file drop: a folder that became a link after the drop is never followed (task F.3.1, DF23)") {
    // THE MISTAKE: a worker that trusts the drop-time classification, or a re-check placed after the staging folder
    // is made.
    const DropTempDir base;
    ed::FileDropJobSpec spec = projectSpecOver(base);
    makeDirs(base.join("kit"));
    writeBytes(base.join("kit/k.txt"), "kit");
    makeDirs(base.join("elsewhere"));
    writeBytes(base.join("elsewhere/e.txt"), "elsewhere");

    const ed::DropItemCheck before = ed::classifyDropItem(base.join("kit"), spec.projectRoot);
    REQUIRE(before.refusal == ed::DropItemRefusal::None);
    REQUIRE(before.isDirectory);
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = base.join("kit"), .leaf = "kit", .isDirectory = true, .stagingLeaf = ".aero-drop"});

    clearEntry(base, "kit");
    if (!makeDirectoryLink(base.join("elsewhere"), base.join("kit"))) {
        MESSAGE("directory link skipped: this platform refuses create_directory_symlink");
        return;
    }
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK(results[0].error.find("it is a symbolic link") != std::string::npos);
    CHECK_FALSE(existsPath(base.join("P/assets/.aero-drop")));
}

TEST_CASE("file drop: a file whose folder became a link into the project is refused (task F.3.1, DF24)") {
    // THE MISTAKE: a re-check that reads only the item's own link bit and kind, which a link in a parent passes.
    const DropTempDir base;
    ed::FileDropJobSpec spec = projectSpecOver(base);
    writeBytes(base.join("P/assets/a.png"), "project bytes");
    makeDirs(base.join("stuff"));
    writeBytes(base.join("stuff/a.png"), "outside bytes");

    const ed::DropItemCheck before = ed::classifyDropItem(base.join("stuff/a.png"), spec.projectRoot);
    REQUIRE(before.refusal == ed::DropItemRefusal::None);
    REQUIRE_FALSE(before.isDirectory);
    spec.items.push_back(ed::FileDropItem{.sourceAbsolute = base.join("stuff/a.png"),
                                          .leaf = "a.png",
                                          .isDirectory = false,
                                          .stagingLeaf = ".aero-drop"});

    clearEntry(base, "stuff");
    if (!makeDirectoryLink(base.join("P/assets"), base.join("stuff"))) {
        MESSAGE("directory link skipped: this platform refuses create_directory_symlink");
        return;
    }
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK(results[0].error.find("already inside the project") != std::string::npos);
    CHECK_FALSE(existsPath(base.join("P/assets/.aero-drop")));
}

TEST_CASE("file drop: an item that changed kind after the drop fails alone and stages nothing (task F.3.1, DF25)") {
    // THE MISTAKE: the kind comparison left out of the re-check, so a folder item that became a file stages a folder
    // and reports the iterator's own error.
    const DropTempDir base;
    ed::FileDropJobSpec spec = projectSpecOver(base);
    makeDirs(base.join("kit"));
    writeBytes(base.join("kit/k.txt"), "kit");
    writeBytes(base.join("note.txt"), "note");

    const ed::DropItemCheck folder = ed::classifyDropItem(base.join("kit"), spec.projectRoot);
    const ed::DropItemCheck file = ed::classifyDropItem(base.join("note.txt"), spec.projectRoot);
    REQUIRE(folder.refusal == ed::DropItemRefusal::None);
    REQUIRE(folder.isDirectory);
    REQUIRE(file.refusal == ed::DropItemRefusal::None);
    REQUIRE_FALSE(file.isDirectory);
    spec.items.push_back(ed::FileDropItem{
        .sourceAbsolute = base.join("kit"), .leaf = "kit", .isDirectory = true, .stagingLeaf = ".aero-drop"});
    spec.items.push_back(ed::FileDropItem{.sourceAbsolute = base.join("note.txt"),
                                          .leaf = "note.txt",
                                          .isDirectory = false,
                                          .stagingLeaf = ".aero-drop-2"});

    std::error_code ec;
    std::filesystem::remove_all(pathOf(base.join("kit")), ec);
    REQUIRE_FALSE(ec);
    writeBytes(base.join("kit"), "now a file");
    std::filesystem::remove(pathOf(base.join("note.txt")), ec);
    REQUIRE_FALSE(ec);
    makeDirs(base.join("note.txt"));

    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 2U);
    CHECK(results[0].status == ed::DropCopyStatus::Failed);
    CHECK(results[0].error.find("it is now a file") != std::string::npos);
    CHECK(results[1].status == ed::DropCopyStatus::Failed);
    CHECK(results[1].error.find("it is now a folder") != std::string::npos);
    CHECK_FALSE(existsPath(base.join("P/assets/.aero-drop")));
    CHECK_FALSE(existsPath(base.join("P/assets/.aero-drop-2")));
}

TEST_CASE(
    "file drop: skipped links and skipped sidecars are counted apart, from an unequal sample (task F.3.1, DF26)") {
    // THE MISTAKE: the two counters swapped. DF16's sample holds one of each, where a swap reads the same; here the
    // sidecars outnumber the links (3 against 1, or 3 against 0 where the platform refuses a link).
    const DropTempDir src;
    const DropTempDir assets;
    const std::string pack = src.join("pack");
    makeDirs(pack + "/sub");
    writeBytes(pack + "/a.png", "alpha");
    writeBytes(pack + "/a.png.meta", "one");
    writeBytes(pack + "/sub/b.txt", "beta");
    writeBytes(pack + "/sub/b.txt.meta", "two");
    writeBytes(pack + "/sub/c.meta", "three");
    const bool linked = makeFileLink(pack + "/a.png", pack + "/link");

    ed::FileDropJobSpec spec = specOver(assets, "");
    spec.items.push_back(
        ed::FileDropItem{.sourceAbsolute = pack, .leaf = "pack", .isDirectory = true, .stagingLeaf = ".aero-drop"});
    std::vector<ed::DropItemResult> results;
    const std::atomic<bool> stop{false};
    ed::runDropCopy(spec, results, stop);

    REQUIRE(results.size() == 1U);
    CHECK(results[0].status == ed::DropCopyStatus::Copied);
    CHECK(results[0].skippedSidecars == 3U);
    CHECK(results[0].skippedLinks == (linked ? 1U : 0U));
    CHECK(results[0].skippedSpecial == 0U);
}

TEST_CASE("file drop: a stop that arrives between a folder's entries ends the walk early (task F.3.1, DF27)") {
    // THE MISTAKE: the stop flag read only between items, so a stop raised while one big folder copies is honoured
    // after the whole folder is on disk. A watcher raises the flag as soon as the first entry reaches the staged
    // folder; the folder holds far more entries than the watcher needs a moment to react to. A watcher that is
    // starved on a loaded machine loses the race, which a fresh attempt repairs: a defect that never reads the flag
    // between entries loses every attempt.
    constexpr std::size_t ENTRIES = 3000U;
    const DropTempDir src;
    const DropTempDir assets;
    const std::string big = src.join("big");
    makeDirs(big);
    for (std::size_t i = 0; i < ENTRIES; ++i) {
        writeBytes(big + "/f" + std::to_string(i) + ".txt", "x");
    }

    constexpr int ATTEMPTS = 5;
    bool stoppedMidWalk = false;
    for (int attempt = 0; attempt < ATTEMPTS && !stoppedMidWalk; ++attempt) {
        const std::string leaf = ".aero-drop-" + std::to_string(attempt);
        ed::FileDropJobSpec spec = specOver(assets, "");
        spec.items.push_back(
            ed::FileDropItem{.sourceAbsolute = big, .leaf = "big", .isDirectory = true, .stagingLeaf = leaf});
        std::vector<ed::DropItemResult> results;
        std::atomic<bool> stop{false};
        const std::filesystem::path staged = pathOf(assets.join(leaf));
        std::thread watcher([&stop, &staged] {
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
            while (std::chrono::steady_clock::now() < deadline) {
                std::error_code ec;
                const std::filesystem::directory_iterator it(staged, ec);
                if (!ec && it != std::filesystem::directory_iterator()) {
                    break;  // the first entry is staged: the walk is between entries now
                }
            }
            stop.store(true, std::memory_order_relaxed);
        });
        ed::runDropCopy(spec, results, stop);
        watcher.join();

        REQUIRE(results.size() == 1U);
        if (results[0].status != ed::DropCopyStatus::Stopped) {
            CHECK(results[0].status == ed::DropCopyStatus::Copied);  // the race was lost, never a failure
            continue;
        }
        stoppedMidWalk = true;
        CHECK(results[0].error.empty());
        std::size_t stagedEntries = 0;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(staged, ec); !ec && it != std::filesystem::directory_iterator();
             it.increment(ec)) {
            ++stagedEntries;
        }
        CHECK(stagedEntries < ENTRIES);  // the walk ended early; the main thread trashes what it left
    }
    CHECK(stoppedMidWalk);
}

// ================================================================================================
// A mouse event ends a drag only while no button is held (DF28, DF31)
// ================================================================================================

TEST_CASE("file drop: a mouse event ends a live drag only when the system holds no button (task F.3.1, DF28)") {
    // THE MISTAKE: the answer ignored (the old rule: macOS's activation motion, sent with the button held, ended the
    // drag), or read for a motion only, so a button event still ends a held drag.
    for (const pf::EventType type :
         {pf::EventType::MouseMoved, pf::EventType::MouseButtonDown, pf::EventType::MouseButtonUp}) {
        ed::FileDropSession session;
        session.feed(dropEvent(pf::EventType::DropPosition, 3.0F, 4.0F), {}, false);
        CHECK(session.needsSystemButton(type));
        session.feed(mouseEvent(type), {}, true);
        CHECK(session.phase() == ed::FileDropPhase::Dragging);
        CHECK(session.pointerX() == 3.0F);
        CHECK(session.pointerY() == 4.0F);
        session.feed(mouseEvent(type), {}, false);
        CHECK(session.phase() == ed::FileDropPhase::Abandoned);
        CHECK_FALSE(session.endedByComplete());
        CHECK_FALSE(session.needsSystemButton(type));
    }
    const ed::FileDropSession fresh;
    CHECK_FALSE(fresh.needsSystemButton(pf::EventType::MouseMoved));
    ed::FileDropSession dragging;
    dragging.feed(dropEvent(pf::EventType::DropPosition, 3.0F, 4.0F), {}, false);
    for (const pf::EventType type : {pf::EventType::DropPosition, pf::EventType::WindowFocusGained,
                                     pf::EventType::KeyDown, pf::EventType::MouseWheel}) {
        CHECK_FALSE(dragging.needsSystemButton(type));
    }
}

TEST_CASE(
    "file drop: the app asks the platform for the button once, for a mouse event that meets a drag (task F.3.1, "
    "DF31)") {
    // THE MISTAKE: handleEvent feeding a constant. `false` brings the activation failure back, `true` keeps X11's
    // refused drop live; every GPU case that holds the button replaces the platform's answer, so only this text sees
    // the call.
    const std::vector<std::string> code = sourceCodeLines(AERO_EDITOR_SRC_DIR "/editor_app.cpp");
    REQUIRE(code.size() > 100U);
    std::size_t platformCalls = 0;
    std::size_t feedLines = 0;
    std::size_t askLines = 0;
    std::size_t handleBegin = code.size();
    std::size_t firstSwitch = code.size();
    for (std::size_t i = 0; i < code.size(); ++i) {
        const std::string& line = code[i];
        if (line.find("ctx->systemMouseButtonHeld()") != std::string::npos) {
            ++platformCalls;
            CHECK(line.find("systemMouseButtonForTest") != std::string::npos);
        }
        if (line.find("fileDropSession.feed(") != std::string::npos) {
            ++feedLines;
            // The third argument is the answer the ask line computed, never a constant.
            CHECK(line.find("ctx->droppedText(), buttonHeld);") != std::string::npos);
        }
        if (line.find("void EditorApp::handleEvent(const platform::Event& ev) {") != std::string::npos) {
            handleBegin = i;
        }
        if (handleBegin < code.size() && firstSwitch == code.size() && i > handleBegin &&
            line.find("switch (ev.type) {") != std::string::npos) {
            firstSwitch = i;
        }
        if (line.find("fileDropSession.needsSystemButton(") != std::string::npos) {
            ++askLines;
            CHECK(line.find("const bool buttonHeld = ") != std::string::npos);
            CHECK(i > handleBegin);
            CHECK(i < firstSwitch);
        }
    }
    CHECK(platformCalls == 1U);
    CHECK(feedLines == 1U);
    CHECK(askLines == 1U);
    CHECK(handleBegin < firstSwitch);
}

// ================================================================================================
// A drop event resumes a drag that a mouse event ended (DF29, DF30)
// ================================================================================================

TEST_CASE("file drop: a drop event after a mouse end resumes the drag with its items and pointer (task F.3.1, DF29)") {
    // THE MISTAKE: a resume that starts the session over (the file fed before the end is lost, or the pointer
    // reset), or one set off by a mouse event or a BEGIN.
    ed::FileDropSession first;
    first.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    first.feed(mouseEvent(pf::EventType::MouseButtonUp), {}, false);
    CHECK(first.phase() == ed::FileDropPhase::Abandoned);
    first.feed(dropEvent(pf::EventType::DropPosition, 2.0F, 2.0F), {}, false);
    CHECK(first.phase() == ed::FileDropPhase::Dragging);
    CHECK(first.pointerX() == 2.0F);
    CHECK(first.pointerY() == 2.0F);
    feedFile(first, "/tmp/b.png", 2.0F, 2.0F);
    first.feed(dropEvent(pf::EventType::DropComplete, 2.0F, 2.0F), {}, false);
    CHECK(first.phase() == ed::FileDropPhase::Dropped);
    CHECK(first.endedByComplete());
    REQUIRE(first.files().size() == 1U);
    CHECK(first.files()[0] == "/tmp/b.png");

    ed::FileDropSession second;
    second.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    feedFile(second, "/tmp/a.png", 1.0F, 1.0F);
    second.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);
    CHECK(second.phase() == ed::FileDropPhase::Abandoned);
    feedFile(second, "/tmp/b.png", 1.0F, 1.0F);
    CHECK(second.phase() == ed::FileDropPhase::Dragging);
    second.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    CHECK(second.phase() == ed::FileDropPhase::Dropped);
    REQUIRE(second.files().size() == 2U);
    CHECK(second.files()[0] == "/tmp/a.png");
    CHECK(second.files()[1] == "/tmp/b.png");

    ed::FileDropSession third;
    third.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    third.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);
    REQUIRE(third.phase() == ed::FileDropPhase::Abandoned);
    third.feed(mouseEvent(pf::EventType::MouseMoved), {}, true);
    CHECK(third.phase() == ed::FileDropPhase::Abandoned);
    third.feed(dropEvent(pf::EventType::DropBegin, 0.0F, 0.0F), {}, false);
    CHECK(third.phase() == ed::FileDropPhase::Abandoned);
    third.feed(dropEvent(pf::EventType::DropText, 1.0F, 1.0F), "some words", false);
    CHECK(third.phase() == ed::FileDropPhase::Dragging);
    CHECK(third.textItems() == 1U);
}

TEST_CASE(
    "file drop: a COMPLETE right after a mouse end resumes the drag, then ends it by COMPLETE (task F.3.1, DF32)") {
    // THE MISTAKE: a COMPLETE left out of the events that prove a drag, so a leave's COMPLETE that follows a mouse end
    // in one tick is ignored: the session stays a mouse end, endedByComplete() stays false, and "the mouse left" is
    // never fed.
    ed::FileDropSession empty;
    empty.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    empty.feed(mouseEvent(pf::EventType::MouseMoved), {}, false);
    REQUIRE(empty.phase() == ed::FileDropPhase::Abandoned);
    REQUIRE_FALSE(empty.endedByComplete());
    empty.feed(dropEvent(pf::EventType::DropComplete, 6.0F, 7.0F), {}, false);
    CHECK(empty.phase() == ed::FileDropPhase::Abandoned);
    CHECK(empty.endedByComplete());
    CHECK(empty.files().empty());
    CHECK(empty.pointerX() == 6.0F);
    CHECK(empty.pointerY() == 7.0F);

    ed::FileDropSession withFile;
    withFile.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    feedFile(withFile, "/tmp/a.png", 1.0F, 1.0F);
    withFile.feed(mouseEvent(pf::EventType::MouseButtonUp), {}, false);
    REQUIRE(withFile.phase() == ed::FileDropPhase::Abandoned);
    withFile.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    CHECK(withFile.phase() == ed::FileDropPhase::Dropped);
    CHECK(withFile.endedByComplete());
    REQUIRE(withFile.files().size() == 1U);
    CHECK(withFile.files()[0] == "/tmp/a.png");
}

TEST_CASE("file drop: an end by COMPLETE is final until the reset, whatever follows (task F.3.1, DF30)") {
    // THE MISTAKE: the resume keyed on the Abandoned phase alone, so a leave's COMPLETE is undone by a drop event
    // later in the same tick and the leave's "mouse left" is never fed.
    ed::FileDropSession session;
    session.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    session.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    REQUIRE(session.phase() == ed::FileDropPhase::Abandoned);
    REQUIRE(session.endedByComplete());

    session.feed(dropEvent(pf::EventType::DropPosition, 5.0F, 5.0F), {}, false);
    feedFile(session, "/tmp/a.png", 5.0F, 5.0F);
    session.feed(dropEvent(pf::EventType::DropComplete, 5.0F, 5.0F), {}, false);
    CHECK(session.phase() == ed::FileDropPhase::Abandoned);
    CHECK(session.endedByComplete());
    CHECK(session.files().empty());
    CHECK(session.pointerX() == 1.0F);
    CHECK(session.pointerY() == 1.0F);

    ed::FileDropSession dropped;
    dropped.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {}, false);
    feedFile(dropped, "/tmp/a.png", 1.0F, 1.0F);
    dropped.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {}, false);
    REQUIRE(dropped.phase() == ed::FileDropPhase::Dropped);
    dropped.feed(dropEvent(pf::EventType::DropPosition, 7.0F, 7.0F), {}, false);
    feedFile(dropped, "/tmp/late.png", 7.0F, 7.0F);
    CHECK(dropped.phase() == ed::FileDropPhase::Dropped);
    CHECK(dropped.files().size() == 1U);
    CHECK(dropped.pointerX() == 1.0F);
}
