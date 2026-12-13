// Aero Engine — the file-drop session, its verdict and its words (task F.3.1, DF1-DF10). Tier 0:
// aero_editor_shell_test, no ImGui, no GPU, no window. Every case here is a statement about file_drop.hpp alone.
#include <aero/editor/file_drop.hpp>
#include <aero/editor/text_file.hpp>
#include <aero/platform/event.hpp>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <ostream>  // the 0.4.1 MSVC trap: this TU CHECKs std::string_view
#include <set>
#include <string>
#include <string_view>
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
    session.feed(dropEvent(pf::EventType::DropFile, x, y), path);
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
    session.feed(dropEvent(pf::EventType::DropPosition, 10.0F, 20.0F), {});
    CHECK(session.phase() == ed::FileDropPhase::Dragging);
    feedFile(session, "/tmp/a.glb");
    feedFile(session, "/tmp/b.png");
    session.feed(dropEvent(pf::EventType::DropComplete, 30.0F, 40.0F), {});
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
    session.feed(dropEvent(pf::EventType::DropBegin, 0.0F, 0.0F), {});
    CHECK(session.phase() == ed::FileDropPhase::Dragging);
    CHECK_FALSE(session.hasPointer());
    session.feed(dropEvent(pf::EventType::DropPosition, 5.0F, 6.0F), {});
    CHECK(session.hasPointer());
    CHECK(session.pointerX() == 5.0F);
    CHECK(session.pointerY() == 6.0F);
}

TEST_CASE("file drop: a COMPLETE with nothing dropped is an abandoned drag (task F.3.1, DF3)") {
    // THE MISTAKE: a leave read as an empty drop, so it logs a refusal.
    ed::FileDropSession session;
    session.feed(dropEvent(pf::EventType::DropBegin, 0.0F, 0.0F), {});
    session.feed(dropEvent(pf::EventType::DropPosition, 5.0F, 6.0F), {});
    session.feed(dropEvent(pf::EventType::DropComplete, 7.0F, 8.0F), {});
    CHECK(session.phase() == ed::FileDropPhase::Abandoned);
    CHECK(session.endedByComplete());
    CHECK(session.files().empty());
    CHECK(session.textItems() == 0U);
}

TEST_CASE("file drop: text is counted, never kept as a path (task F.3.1, DF4)") {
    // THE MISTAKE: a text-only drop dropped silently (rule 4 owes a WARN), or text kept as a path.
    ed::FileDropSession textOnly;
    textOnly.feed(dropEvent(pf::EventType::DropText, 1.0F, 1.0F), "some words");
    textOnly.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {});
    CHECK(textOnly.phase() == ed::FileDropPhase::Dropped);
    CHECK(textOnly.files().empty());
    CHECK(textOnly.textItems() == 1U);

    ed::FileDropSession both;
    both.feed(dropEvent(pf::EventType::DropText, 1.0F, 1.0F), "some words");
    feedFile(both, "/tmp/a.glb");
    both.feed(dropEvent(pf::EventType::DropComplete, 1.0F, 1.0F), {});
    CHECK(both.phase() == ed::FileDropPhase::Dropped);
    CHECK(both.files().size() == 1U);
    CHECK(both.textItems() == 1U);
}

TEST_CASE("file drop: a mouse event ends a live drag as abandoned (task F.3.1, DF5)") {
    // THE MISTAKE: X11's refused drop leaving a session live forever.
    ed::FileDropSession moved;
    moved.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {});
    moved.feed(mouseEvent(pf::EventType::MouseMoved), {});
    CHECK(moved.phase() == ed::FileDropPhase::Abandoned);
    CHECK_FALSE(moved.endedByComplete());

    ed::FileDropSession pressed;
    pressed.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {});
    pressed.feed(mouseEvent(pf::EventType::MouseButtonDown), {});
    CHECK(pressed.phase() == ed::FileDropPhase::Abandoned);

    ed::FileDropSession released;
    released.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {});
    released.feed(mouseEvent(pf::EventType::MouseButtonUp), {});
    CHECK(released.phase() == ed::FileDropPhase::Abandoned);

    moved.reset();
    CHECK(moved.phase() == ed::FileDropPhase::Idle);
    moved.feed(dropEvent(pf::EventType::DropPosition, 2.0F, 3.0F), {});
    CHECK(moved.phase() == ed::FileDropPhase::Dragging);
    CHECK(moved.files().empty());
    CHECK(moved.pointerX() == 2.0F);
}

TEST_CASE("file drop: an empty path adds nothing, a finished session ignores more, reset clears (task F.3.1, DF6)") {
    // THE MISTAKE: a second drag merged into an undrained one.
    ed::FileDropSession session;
    session.feed(mouseEvent(pf::EventType::MouseMoved), {});  // Idle: nothing changes
    CHECK(session.phase() == ed::FileDropPhase::Idle);
    CHECK_FALSE(session.hasPointer());

    session.feed(dropEvent(pf::EventType::DropPosition, 1.0F, 1.0F), {});
    feedFile(session, "");
    CHECK(session.files().empty());
    feedFile(session, "/tmp/a.glb", 4.0F, 5.0F);
    session.feed(dropEvent(pf::EventType::DropComplete, 4.0F, 5.0F), {});
    REQUIRE(session.phase() == ed::FileDropPhase::Dropped);

    feedFile(session, "/tmp/late.glb", 9.0F, 9.0F);
    session.feed(dropEvent(pf::EventType::DropPosition, 9.0F, 9.0F), {});
    session.feed(mouseEvent(pf::EventType::MouseMoved), {});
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
