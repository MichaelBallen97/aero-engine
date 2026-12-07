// Aero Engine — editor_prefs.json's codec and file operations (task E.3.2, EP1-EP11). Tier 0:
// aero_editor_shell_test, no ImGui, no GPU, no window.
#include <aero/editor/editor_camera.hpp>
#include <aero/editor/editor_prefs.hpp>
#include <aero/editor/project.hpp>  // EP12: defaultEditorPrefsPath and its two siblings
#include <aero/editor/text_file.hpp>
#include <aero/editor/viewport_options.hpp>
#include <aero/render/tonemap.hpp>

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <optional>
#include <ostream>  // the 0.4.1 MSVC trap: this TU CHECKs std::string_view
#include <string>
#include <string_view>
#include <system_error>

using engine::editor::EditorPrefs;
using engine::editor::parseEditorPrefs;
using engine::editor::readEditorPrefs;
using engine::editor::ViewportOptions;
using engine::editor::WindowPrefs;
using engine::editor::writeEditorPrefs;
using engine::editor::writeEditorPrefsText;

namespace {

// The NINTH copy of this shape (text_file_test.cpp:50-86 is the eighth, and states the rule:
// scaffolding is copied, the assertion is shared). A unique temp directory that removes itself.
class TempDir {
public:
    TempDir() {
        std::error_code ec;
        const std::filesystem::path base = std::filesystem::temp_directory_path(ec);
        static int counter = 0;  // doctest runs serially in one process; a plain counter is unique enough
        dirPath = base / ("aero_editor_prefs_test_" + std::to_string(++counter));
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

    [[nodiscard]] std::string join(std::string_view leaf) const {
        const std::u8string bytes = dirPath.u8string();
        std::string result(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        result += '/';
        result += leaf;
        return result;
    }

private:
    std::filesystem::path dirPath;
};

}  // namespace

TEST_CASE("editor: EditorPrefs defaults to focus-follows-selection ON (EP1)") {
    const EditorPrefs prefs;
    CHECK(prefs.focusFollowsSelection);  // TRUE is the shipping behaviour, so it is the default
}

TEST_CASE("editor: writeEditorPrefsText is deterministic, version-first, one trailing newline (EP2)") {
    for (const bool value : {true, false}) {
        CAPTURE(value);
        const EditorPrefs prefs{.focusFollowsSelection = value};
        const std::string text = writeEditorPrefsText(prefs);
        CHECK(writeEditorPrefsText(prefs) == text);  // DETERMINISTIC

        const std::size_t versionAt = text.find("\"version\"");
        const std::size_t focusAt = text.find("\"focusFollowsSelection\"");
        REQUIRE(versionAt != std::string::npos);
        REQUIRE(focusAt != std::string::npos);
        CHECK(versionAt < focusAt);  // version FIRST, validated first

        REQUIRE_FALSE(text.empty());
        CHECK(text.back() == '\n');
        CHECK(text[text.size() - 2U] != '\n');  // exactly ONE

        // SABOTAGE-FORCED: THE CANONICAL FORM ITSELF. docs/09 section 8.5 says "JsonWriter's default
        // configuration (pretty, 2-space)", and nothing asserted it -- seeding a compact, 4-space
        // config left EP2, EP11 and the whole tier-0 suite green, because determinism, key order, the
        // trailing newline and the round trip all survive a different config. This is the one arm that
        // can tell the shipped form from a restated one, and it is deliberately spelled as the exact
        // bytes rather than as "contains a newline": a second spelling is a second truth.
        CHECK(text.rfind("{\n  \"version\": ", 0) == 0U);  // starts-with, so no hand-counted length
        CHECK(text.find("\n  \"focusFollowsSelection\": ") != std::string::npos);
        CHECK(text.find("\n}\n") != std::string::npos);

        // ...and it re-parses EQUAL, which is the only thing "canonical" means here.
        const std::optional<EditorPrefs> reparsed = parseEditorPrefs(text);
        REQUIRE(reparsed.has_value());
        CHECK(reparsed->focusFollowsSelection == value);
    }
}

TEST_CASE("editor: a wrong version is a MISS for the whole document (EP3)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":2,"focusFollowsSelection":false})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":0,"focusFollowsSelection":false})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"focusFollowsSelection":false})").has_value());  // absent
    CHECK_FALSE(parseEditorPrefs(R"({"version":"1","focusFollowsSelection":false})").has_value());
    // ANTI-VACUITY: the SAME document with version 1 parses.
    CHECK(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false})").has_value());
}

TEST_CASE("editor: structurally wrong text is a MISS, never a partial value (EP4)") {
    SUBCASE("unparseable") {
        CHECK_FALSE(parseEditorPrefs("{not json").has_value());
        CHECK_FALSE(parseEditorPrefs("{\"version\":1,").has_value());
    }
    SUBCASE("a NON-OBJECT root") {
        CHECK_FALSE(parseEditorPrefs("[]").has_value());
        CHECK_FALSE(parseEditorPrefs("1").has_value());
        CHECK_FALSE(parseEditorPrefs("\"version\"").has_value());
        CHECK_FALSE(parseEditorPrefs("null").has_value());
    }
    SUBCASE("an EMPTY string") { CHECK_FALSE(parseEditorPrefs("").has_value()); }
}

TEST_CASE("editor: an ABSENT focusFollowsSelection is the DEFAULT, not a miss (EP5)") {
    // THE rule that makes appending a key to this file a non-breaking change: E.6.1's theme and the
    // per-user viewport toggles both land here, and neither may need a version bump.
    const std::optional<EditorPrefs> parsed = parseEditorPrefs(R"({"version":1})");
    REQUIRE(parsed.has_value());
    CHECK(parsed->focusFollowsSelection);  // the DEFAULT, not false

    SUBCASE("and an UNKNOWN key is ignored rather than refused") {
        const std::optional<EditorPrefs> forward =
            parseEditorPrefs(R"({"version":1,"somethingFromTheFuture":42,"focusFollowsSelection":false})");
        REQUIRE(forward.has_value());
        CHECK_FALSE(forward->focusFollowsSelection);
    }
}

TEST_CASE("editor: a PRESENT-but-non-bool focusFollowsSelection is a MISS, never coerced (EP6)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":0})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":1})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":"false"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":null})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":[]})").has_value());
    // ANTI-VACUITY: both real bools parse, so "miss" is about the TYPE and not about the key.
    CHECK(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":true})").has_value());
    CHECK(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false})").has_value());
}

TEST_CASE("editor: the text round trip preserves both values (EP7)") {
    for (const bool value : {true, false}) {
        CAPTURE(value);
        const EditorPrefs written{.focusFollowsSelection = value};
        const std::optional<EditorPrefs> read = parseEditorPrefs(writeEditorPrefsText(written));
        REQUIRE(read.has_value());
        CHECK(read->focusFollowsSelection == value);
    }
    // The writer emits a JSON BOOL, not the string "true": a string form would round-trip through
    // writeEditorPrefsText only to be REFUSED by the parser's own optionalBool.
    CHECK(writeEditorPrefsText(EditorPrefs{.focusFollowsSelection = true}).find("\"true\"") == std::string::npos);
    CHECK(writeEditorPrefsText(EditorPrefs{.focusFollowsSelection = true}).find("true") != std::string::npos);
}

TEST_CASE("editor: a MISSING preferences file is defaults, SILENTLY (EP8)") {
    const TempDir tmp;
    bool corrupt = true;  // seeded WRONG on purpose: the function must clear it
    const EditorPrefs prefs = readEditorPrefs(tmp.join("nothing-here.json"), corrupt);
    CHECK(prefs.focusFollowsSelection);
    CHECK_FALSE(corrupt);  // a missing file is the NORMAL state -- never a warning

    SUBCASE("an EMPTY path is the same: read nothing, warn about nothing") {
        bool emptyCorrupt = true;
        const EditorPrefs none = readEditorPrefs("", emptyCorrupt);
        CHECK(none.focusFollowsSelection);
        CHECK_FALSE(emptyCorrupt);
    }
}

TEST_CASE("editor: a file that EXISTS and does not parse is defaults PLUS corrupt (EP9)") {
    const TempDir tmp;
    const std::string path = tmp.join("editor_prefs.json");
    REQUIRE(engine::editor::writeTextFileAtomic(path, "{ not json at all").empty());

    bool corrupt = false;
    const EditorPrefs prefs = readEditorPrefs(path, corrupt);
    CHECK(prefs.focusFollowsSelection);  // defaults
    CHECK(corrupt);                      // ...PLUS the out-flag the caller turns into ONE warning

    SUBCASE("a wrong VERSION is corrupt too, not silently ignored") {
        REQUIRE(engine::editor::writeTextFileAtomic(path, "{\"version\":99}\n").empty());
        bool versionCorrupt = false;
        const EditorPrefs wrongVersion = readEditorPrefs(path, versionCorrupt);
        CHECK(wrongVersion.focusFollowsSelection);
        CHECK(versionCorrupt);
    }
    SUBCASE("a VALID file is not corrupt -- the flag is about the document, not about existing") {
        REQUIRE(
            engine::editor::writeTextFileAtomic(path, writeEditorPrefsText(EditorPrefs{.focusFollowsSelection = false}))
                .empty());
        bool validCorrupt = true;
        const EditorPrefs valid = readEditorPrefs(path, validCorrupt);
        CHECK_FALSE(valid.focusFollowsSelection);
        CHECK_FALSE(validCorrupt);
    }
}

TEST_CASE("editor: writeEditorPrefs round-trips through a real file, and reports a real failure (EP10)") {
    const TempDir tmp;
    const std::string path = tmp.join("editor_prefs.json");

    CHECK(writeEditorPrefs(path, EditorPrefs{.focusFollowsSelection = false}).empty());
    bool corrupt = true;
    const EditorPrefs read = readEditorPrefs(path, corrupt);
    CHECK_FALSE(read.focusFollowsSelection);
    CHECK_FALSE(corrupt);

    SUBCASE("an UNWRITABLE path returns a non-empty reason and creates nothing") {
        // A path whose PARENT does not exist -- portable across all three lanes, unlike a permission
        // bit. writeTextFileAtomic writes <path>.aero-tmp first, so neither file may appear.
        const std::string bad = tmp.join("no-such-directory/editor_prefs.json");
        const std::string reason = writeEditorPrefs(bad, EditorPrefs{});
        CHECK_FALSE(reason.empty());
        CHECK_FALSE(engine::editor::fileExists(bad));
        CHECK_FALSE(engine::editor::fileExists(bad + ".aero-tmp"));
    }
    SUBCASE("an EMPTY path writes nothing and is NOT a failure") { CHECK(writeEditorPrefs("", EditorPrefs{}).empty()); }
}

TEST_CASE("editor: two writes of the same value produce BYTE-IDENTICAL files (EP11)") {
    const TempDir tmp;
    const std::string first = tmp.join("a.json");
    const std::string second = tmp.join("b.json");
    const EditorPrefs prefs{.focusFollowsSelection = false};
    REQUIRE(writeEditorPrefs(first, prefs).empty());
    REQUIRE(writeEditorPrefs(second, prefs).empty());

    const engine::editor::FileReadResult a = engine::editor::readTextFile(first);
    const engine::editor::FileReadResult b = engine::editor::readTextFile(second);
    REQUIRE(a.text.has_value());
    REQUIRE(b.text.has_value());
    CHECK(*a.text == *b.text);
    // ANTI-VACUITY: the two DIFFERENT values are not byte-identical, so the check above is about
    // determinism and not about the writer emitting a constant.
    const std::string other = tmp.join("c.json");
    REQUIRE(writeEditorPrefs(other, EditorPrefs{.focusFollowsSelection = true}).empty());
    const engine::editor::FileReadResult c = engine::editor::readTextFile(other);
    REQUIRE(c.text.has_value());
    CHECK(*c.text != *a.text);
}

TEST_CASE("editor: defaultEditorPrefsPath names ITS OWN file, beside its two siblings (EP12)") {
    // SABOTAGE-FORCED. Nothing anywhere exercised this resolver: the two test call sites that set
    // persistLayout TRUE both supply an explicit editorPrefsPath, and every other one resolves "" --
    // which is the whole point of D14's gate, and which left the function body uncovered. Seeding it
    // to return TOOL_PREFS_FILE_NAME reddened no test at all, so this is the case that says what the
    // three machine-local files are: three DIFFERENT names under one directory.
    const std::string prefs = engine::editor::defaultEditorPrefsPath();
    const std::string tools = engine::editor::defaultToolPrefsPath();
    const std::string recents = engine::editor::defaultRecentProjectsPath();
    REQUIRE_FALSE(prefs.empty());
    REQUIRE_FALSE(tools.empty());
    REQUIRE_FALSE(recents.empty());

    const std::string_view leaf = "editor_prefs.json";
    REQUIRE(prefs.size() >= leaf.size());
    CHECK(std::string_view(prefs).substr(prefs.size() - leaf.size()) == leaf);

    // THREE DISTINCT FILES. The ANTI-VACUITY half is the shared prefix below: without it "they differ"
    // would also be satisfied by a resolver that returned a completely unrelated path.
    CHECK(prefs != tools);
    CHECK(prefs != recents);
    CHECK(tools != recents);
    const std::size_t prefsDir = prefs.find_last_of("/\\");
    const std::size_t toolsDir = tools.find_last_of("/\\");
    const std::size_t recentsDir = recents.find_last_of("/\\");
    if (prefsDir != std::string::npos && toolsDir != std::string::npos && recentsDir != std::string::npos) {
        CHECK(prefs.substr(0, prefsDir) == tools.substr(0, toolsDir));
        CHECK(prefs.substr(0, prefsDir) == recents.substr(0, recentsDir));
    }

    CHECK(engine::editor::defaultEditorPrefsPath() == prefs);  // deterministic within a process
}

TEST_CASE("editor: a file that EXISTS and cannot be READ is corrupt, not 'missing' (EP13)") {
    // THE CODE-REVIEW ROUND'S FINDING. readTextFile disengages its `text` for a MISSING file, a
    // DIRECTORY and an UNREADABLE file alike, so before fileExists() joined the arm a root-owned or
    // ACL-blocked editor_prefs.json silently produced defaults with corrupt = false and NO warning --
    // the user's preference reset to ON with nothing to read in the log. The header says those two
    // states must never be conflated; this is the case that holds it.
    //
    // A DIRECTORY named editor_prefs.json is the portable way to make an existing-but-unreadable path:
    // it needs no permission bit, no privileged user and no umask assumption, so it behaves identically
    // on all three lanes. std::filesystem::create_directories with the error_code overload never
    // throws, and the REQUIRE below is what makes a lane where it somehow failed a loud failure rather
    // than a vacuous pass.
    const TempDir tmp;
    const std::string path = tmp.join("editor_prefs.json");
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path), ec);
    REQUIRE_FALSE(ec);
    REQUIRE(std::filesystem::is_directory(std::filesystem::path(path), ec));
    // MEASURED, not assumed: fileExists is std::filesystem::exists (text_file.cpp:103-106), so it is
    // TRUE for a directory. That is exactly the property this arm needs -- the path EXISTS and cannot
    // be read -- and it is why a directory is a legitimate stand-in for a permission-refused file.
    REQUIRE(engine::editor::fileExists(path));
    REQUIRE_FALSE(engine::editor::readTextFile(path).text.has_value());  // ...and it does not read

    bool corrupt = false;
    const EditorPrefs prefs = readEditorPrefs(path, corrupt);
    CHECK(prefs.focusFollowsSelection);  // defaults...
    CHECK(corrupt);                      // ...PLUS the out-flag that becomes the one WARN

    SUBCASE("a REGULAR file the OS refuses reads as corrupt") {
        // The arm the finding is actually about. chmod 000 is skipped when it does not take effect --
        // running as root, or on a filesystem that ignores the mode -- rather than asserting something
        // the platform did not do. The DIRECTORY arm above is the unconditional half.
        const TempDir refusedDir;
        const std::string refused = refusedDir.join("editor_prefs.json");
        REQUIRE(engine::editor::writeTextFileAtomic(refused, writeEditorPrefsText(EditorPrefs{})).empty());
        REQUIRE(engine::editor::fileExists(refused));
        std::error_code permEc;
        std::filesystem::permissions(std::filesystem::path(refused), std::filesystem::perms::none,
                                     std::filesystem::perm_options::replace, permEc);
        const engine::editor::FileReadResult probe = engine::editor::readTextFile(refused);
        if (!permEc && !probe.text.has_value()) {
            bool refusedCorrupt = false;
            const EditorPrefs refusedPrefs = readEditorPrefs(refused, refusedCorrupt);
            CHECK(refusedPrefs.focusFollowsSelection);
            CHECK(refusedCorrupt);  // EXISTS and unreadable -> the one WARN
        } else {
            MESSAGE("EP13: chmod 000 did not make the file unreadable here; the directory arm stands");
        }
        std::filesystem::permissions(std::filesystem::path(refused), std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace, permEc);
    }

    // ANTI-VACUITY, and the arm that fails if fileExists() is dropped again: a path that does NOT
    // exist at all, in the same directory, on the same run, is SILENT.
    bool missingCorrupt = true;
    const EditorPrefs missing = readEditorPrefs(tmp.join("not-here.json"), missingCorrupt);
    CHECK(missing.focusFollowsSelection);
    CHECK_FALSE(missingCorrupt);
}

TEST_CASE("editor: absent snap keys are their defaults, beside a read focusFollowsSelection (task E.6.2, EP14)") {
    const std::optional<EditorPrefs> parsed = parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false})");
    REQUIRE(parsed.has_value());
    CHECK_FALSE(parsed->focusFollowsSelection);
    CHECK_FALSE(parsed->snapEnabled);
    CHECK(parsed->snapTranslateStep == 0.5F);
    CHECK(parsed->snapRotateStepDegrees == 15.0F);
    CHECK(parsed->snapScaleStep == 0.1F);
}

TEST_CASE("editor: the snap keys round-trip as these exact bytes, in this order (task E.6.2, EP15)") {
    const EditorPrefs written{.focusFollowsSelection = false,
                              .snapEnabled = true,
                              .snapTranslateStep = 2.5F,
                              .snapRotateStepDegrees = 30.0F,
                              .snapScaleStep = 0.25F};
    const std::string text = writeEditorPrefsText(written);
    // The canonical form EP2 pins in fragments, whole: pretty, 2-space, ", " never -- JsonWriter's ",\n".
    const std::string expected =
        "{\n  \"version\": 1,\n  \"focusFollowsSelection\": false,\n  \"snapEnabled\": true,\n"
        "  \"snapTranslateStep\": 2.5,\n  \"snapRotateStepDegrees\": 30,\n  \"snapScaleStep\": 0.25,\n"
        "  \"windowFullScreen\": true,\n  \"windowMaximized\": false,\n"
        "  \"viewportProjection\": \"perspective\",\n  \"viewportFovDegrees\": 60,\n"
        "  \"viewportTonemap\": \"aces\",\n  \"viewportExposure\": 1,\n  \"viewportGrid\": true,\n"
        "  \"viewportGizmos\": true,\n  \"viewportViewAxis\": true,\n  \"viewportStats\": true\n}\n";
    CHECK(text == expected);
    const std::optional<EditorPrefs> read = parseEditorPrefs(text);
    REQUIRE(read.has_value());
    CHECK_FALSE(read->focusFollowsSelection);
    CHECK(read->snapEnabled);
    CHECK(read->snapTranslateStep == 2.5F);
    CHECK(read->snapRotateStepDegrees == 30.0F);
    CHECK(read->snapScaleStep == 0.25F);
}

TEST_CASE("editor: a snap key of the wrong JSON type is a MISS for the document (task E.6.2, EP16)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapEnabled":"true"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapEnabled":1})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":"0.5"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":true})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapRotateStepDegrees":null})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapScaleStep":[0.1]})").has_value());
    // ANTI-VACUITY: the same keys with the right types parse.
    CHECK(parseEditorPrefs(R"({"version":1,"snapEnabled":true,"snapScaleStep":0.1})").has_value());
}

TEST_CASE("editor: an out-of-range, zero or negative step is a MISS; both boundaries are legal (task E.6.2, EP17)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":0})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":-3})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":1000.5})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapTranslateStep":0.0009})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapRotateStepDegrees":180.5})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapRotateStepDegrees":0.05})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapScaleStep":100.5})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"snapScaleStep":1e40})").has_value());  // rounds to inf
    // One bad key costs EVERY preference: focusFollowsSelection's false is not kept (seed S35's other half).
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false,"snapScaleStep":0})").has_value());
    const std::string_view lowText =
        R"({"version":1,"snapTranslateStep":0.001,"snapRotateStepDegrees":0.1,"snapScaleStep":0.001})";
    const std::optional<EditorPrefs> low = parseEditorPrefs(lowText);
    REQUIRE(low.has_value());
    CHECK(low->snapTranslateStep == 0.001F);
    CHECK(low->snapRotateStepDegrees == 0.1F);
    CHECK(low->snapScaleStep == 0.001F);
    const std::string_view highText =
        R"({"version":1,"snapTranslateStep":1000,"snapRotateStepDegrees":180,"snapScaleStep":100})";
    const std::optional<EditorPrefs> high = parseEditorPrefs(highText);
    REQUIRE(high.has_value());
    CHECK(high->snapTranslateStep == 1000.0F);
    CHECK(high->snapRotateStepDegrees == 180.0F);
    CHECK(high->snapScaleStep == 100.0F);
}

TEST_CASE("editor: an integral number is legal for a step (task E.6.2, EP18)") {
    const std::optional<EditorPrefs> parsed =
        parseEditorPrefs(R"({"version":1,"snapTranslateStep":1,"snapRotateStepDegrees":30,"snapScaleStep":2})");
    REQUIRE(parsed.has_value());
    CHECK(parsed->snapTranslateStep == 1.0F);
    CHECK(parsed->snapRotateStepDegrees == 30.0F);
    CHECK(parsed->snapScaleStep == 2.0F);
}

TEST_CASE("editor: absent window keys are the first-run window: full screen, no position, no size (task F.2.1, EP19)") {
    const std::optional<EditorPrefs> parsed =
        parseEditorPrefs(R"({"version":1,"focusFollowsSelection":true,"snapEnabled":false,)"
                         R"("snapTranslateStep":0.5,"snapRotateStepDegrees":15,"snapScaleStep":0.1})");
    REQUIRE(parsed.has_value());
    CHECK(parsed->window == WindowPrefs{});
    CHECK(parsed->window.fullScreen);
    CHECK_FALSE(parsed->window.maximized);
    CHECK_FALSE(parsed->window.position.has_value());
    CHECK_FALSE(parsed->window.size.has_value());
    const std::optional<EditorPrefs> windowed = parseEditorPrefs(R"({"version":1,"windowFullScreen":false})");
    REQUIRE(windowed.has_value());
    CHECK_FALSE(windowed->window.fullScreen);
    CHECK_FALSE(windowed->window.maximized);
    CHECK_FALSE(windowed->window.position.has_value());
    CHECK_FALSE(windowed->window.size.has_value());
    CHECK(windowed->focusFollowsSelection);
}

TEST_CASE("editor: the window keys write in this order, as pairs, and read back equal (task F.2.1, EP20)") {
    const EditorPrefs written{.focusFollowsSelection = false,
                              .snapEnabled = true,
                              .snapTranslateStep = 2.5F,
                              .snapRotateStepDegrees = 30.0F,
                              .snapScaleStep = 0.25F,
                              .window = WindowPrefs{.fullScreen = false,
                                                    .maximized = true,
                                                    .position = engine::platform::WindowPosition{-1080, -213},
                                                    .size = engine::platform::WindowSize{1920, 1080}}};
    const std::string text = writeEditorPrefsText(written);
    const std::string anchor = "\"snapScaleStep\": 0.25,\n  ";
    const std::size_t at = text.find(anchor);
    REQUIRE(at != std::string::npos);
    const std::string fragment = text.substr(at + anchor.size());
    // The window keys end where the viewport keys (task F.2.2) begin.
    CHECK(
        fragment.starts_with("\"windowFullScreen\": false,\n  \"windowMaximized\": true,\n  \"windowX\": -1080,\n"
                             "  \"windowY\": -213,\n  \"windowWidth\": 1920,\n  \"windowHeight\": 1080,\n"
                             "  \"viewportProjection\""));
    const std::optional<EditorPrefs> read = parseEditorPrefs(text);
    REQUIRE(read.has_value());
    CHECK(read->window == written.window);
    CHECK(read->window.position.has_value());
    CHECK(read->window.size.has_value());

    // An absent pair is four keys absent, never zeros.
    EditorPrefs bare = written;
    bare.window.position.reset();
    bare.window.size.reset();
    const std::string bareText = writeEditorPrefsText(bare);
    CHECK(bareText.find("\"windowX\"") == std::string::npos);
    CHECK(bareText.find("\"windowY\"") == std::string::npos);
    CHECK(bareText.find("\"windowWidth\"") == std::string::npos);
    CHECK(bareText.find("\"windowHeight\"") == std::string::npos);
    CHECK(bareText.find("\"windowMaximized\": true,\n  \"viewportProjection\"") != std::string::npos);
    const std::optional<EditorPrefs> bareRead = parseEditorPrefs(bareText);
    REQUIRE(bareRead.has_value());
    CHECK(bareRead->window == bare.window);

    // One pair engaged, the other not: only the engaged pair is written.
    EditorPrefs onlySize = bare;
    onlySize.window.size = engine::platform::WindowSize{800, 600};
    const std::string sizeText = writeEditorPrefsText(onlySize);
    CHECK(sizeText.find("\"windowX\"") == std::string::npos);
    CHECK(sizeText.find("\"windowMaximized\": true,\n  \"windowWidth\": 800,\n  \"windowHeight\": 600,\n"
                        "  \"viewportProjection\"") != std::string::npos);
    const std::optional<EditorPrefs> sizeRead = parseEditorPrefs(sizeText);
    REQUIRE(sizeRead.has_value());
    CHECK(sizeRead->window == onlySize.window);
}

TEST_CASE("editor: half a window pair is a MISS for the document (task F.2.1, EP21)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowX":10})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowY":10})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowWidth":800})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowHeight":600})").has_value());
    // The whole document is lost, not just the window: a read focus value is not kept.
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false,"windowX":10})").has_value());
    // ANTI-VACUITY: the same keys as complete pairs parse.
    const std::optional<EditorPrefs> whole =
        parseEditorPrefs(R"({"version":1,"windowX":10,"windowY":20,"windowWidth":800,"windowHeight":600})");
    REQUIRE(whole.has_value());
    REQUIRE(whole->window.position.has_value());
    REQUIRE(whole->window.size.has_value());
    CHECK(whole->window.position->x == 10);
    CHECK(whole->window.position->y == 20);
    CHECK(whole->window.size->width == 800);
    CHECK(whole->window.size->height == 600);
}

TEST_CASE("editor: the window keys' ranges are inclusive and integral (task F.2.1, EP22)") {
    for (const char* const key : {"windowX", "windowY"}) {
        CAPTURE(key);
        const std::string other = std::string(key) == "windowX" ? "windowY" : "windowX";
        const auto doc = [&](const std::string& value) {
            std::string out = R"({"version":1,")";
            out += key;
            out += R"(":)";
            out += value;
            out += R"(,")";
            out += other;
            out += R"(":0})";
            return out;
        };
        CHECK(parseEditorPrefs(doc("-32768")).has_value());
        CHECK(parseEditorPrefs(doc("32768")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("-32769")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("32769")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("1.5")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("1920.0")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("\"10\"")).has_value());
    }
    for (const char* const key : {"windowWidth", "windowHeight"}) {
        CAPTURE(key);
        const std::string other = std::string(key) == "windowWidth" ? "windowHeight" : "windowWidth";
        const auto doc = [&](const std::string& value) {
            std::string out = R"({"version":1,")";
            out += key;
            out += R"(":)";
            out += value;
            out += R"(,")";
            out += other;
            out += R"(":800})";
            return out;
        };
        CHECK(parseEditorPrefs(doc("1")).has_value());
        CHECK(parseEditorPrefs(doc("32768")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("0")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("-1")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("32769")).has_value());
        CHECK_FALSE(parseEditorPrefs(doc("1920.0")).has_value());
    }
}

TEST_CASE("editor: a window flag of the wrong JSON type is a MISS for the document (task F.2.1, EP23)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowFullScreen":"true"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowFullScreen":1})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"windowMaximized":null})").has_value());
    // ANTI-VACUITY: the right type parses.
    CHECK(parseEditorPrefs(R"({"version":1,"windowFullScreen":true,"windowMaximized":false})").has_value());
}

TEST_CASE("editor: absent viewport keys are the viewport's defaults (task F.2.2, EP24)") {
    const std::optional<EditorPrefs> parsed =
        parseEditorPrefs(R"({"version":1,"focusFollowsSelection":true,"snapEnabled":false,)"
                         R"("snapTranslateStep":0.5,"snapRotateStepDegrees":15,"snapScaleStep":0.1})");
    REQUIRE(parsed.has_value());
    CHECK(parsed->viewport == ViewportOptions{});
    CHECK(parsed->viewport.grid);
    CHECK(parsed->viewport.gizmos);
    CHECK(parsed->viewport.viewAxis);
    CHECK(parsed->viewport.stats);
    CHECK(parsed->viewport.fovDegrees == 60);
    // ANTI-VACUITY: one present key moves only itself.
    const std::optional<EditorPrefs> one = parseEditorPrefs(R"({"version":1,"viewportGrid":false})");
    REQUIRE(one.has_value());
    CHECK_FALSE(one->viewport.grid);
    CHECK(one->viewport.gizmos);
    CHECK(one->viewport.fovDegrees == 60);
}

TEST_CASE(
    "editor: the viewport keys write in this order, spelled as their own keys, and read back (task F.2.2, EP25)") {
    EditorPrefs written;
    written.viewport = ViewportOptions{
        .projection = engine::editor::ProjectionMode::Orthographic,
        .fovDegrees = 75,
        .tonemap = engine::render::TonemapParams{.exposure = 0.5F, .curve = engine::render::TonemapOperator::Reinhard},
        .grid = false,
        .gizmos = true,
        .viewAxis = false,
        .stats = true};
    const std::string text = writeEditorPrefsText(written);
    const std::string anchor = "\"windowMaximized\": false,\n  ";
    const std::size_t at = text.find(anchor);
    REQUIRE(at != std::string::npos);
    CHECK(text.substr(at + anchor.size()) ==
          "\"viewportProjection\": \"orthographic\",\n  \"viewportFovDegrees\": 75,\n"
          "  \"viewportTonemap\": \"reinhard\",\n  \"viewportExposure\": 0.5,\n  \"viewportGrid\": false,\n"
          "  \"viewportGizmos\": true,\n  \"viewportViewAxis\": false,\n  \"viewportStats\": true\n}\n");
    const std::optional<EditorPrefs> read = parseEditorPrefs(text);
    REQUIRE(read.has_value());
    CHECK(read->viewport == written.viewport);
    CHECK(read->viewport.projection == engine::editor::ProjectionMode::Orthographic);
    CHECK(read->viewport.tonemap.curve == engine::render::TonemapOperator::Reinhard);
    // The third curve, spelled "aces", reads back too.
    EditorPrefs aces;
    aces.viewport.tonemap.curve = engine::render::TonemapOperator::AcesApprox;
    const std::string acesText = writeEditorPrefsText(aces);
    CHECK(acesText.find("\"viewportTonemap\": \"aces\"") != std::string::npos);
    const std::optional<EditorPrefs> acesRead = parseEditorPrefs(acesText);
    REQUIRE(acesRead.has_value());
    CHECK(acesRead->viewport.tonemap.curve == engine::render::TonemapOperator::AcesApprox);
    // The first curve, spelled "none".
    EditorPrefs none;
    none.viewport.tonemap.curve = engine::render::TonemapOperator::None;
    const std::string noneText = writeEditorPrefsText(none);
    CHECK(noneText.find("\"viewportTonemap\": \"none\"") != std::string::npos);
    const std::optional<EditorPrefs> noneRead = parseEditorPrefs(noneText);
    REQUIRE(noneRead.has_value());
    CHECK(noneRead->viewport.tonemap.curve == engine::render::TonemapOperator::None);
}

TEST_CASE("editor: a projection or curve spelled any other way, and a non-bool toggle, are a MISS (task F.2.2, EP26)") {
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportProjection":"Perspective"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportProjection":"ortho"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportProjection":1})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportTonemap":"ACES"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportTonemap":"acesapprox"})").has_value());
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"viewportTonemap":2})").has_value());
    for (const char* const key : {"viewportGrid", "viewportGizmos", "viewportViewAxis", "viewportStats"}) {
        CAPTURE(key);
        CHECK_FALSE(parseEditorPrefs(std::string(R"({"version":1,")") + key + R"(":"true"})").has_value());
        // ANTI-VACUITY: the same key as a bool parses.
        CHECK(parseEditorPrefs(std::string(R"({"version":1,")") + key + R"(":false})").has_value());
    }
    // ANTI-VACUITY: the exact spellings parse.
    CHECK(parseEditorPrefs(R"({"version":1,"viewportProjection":"perspective","viewportTonemap":"none"})").has_value());
    CHECK(
        parseEditorPrefs(R"({"version":1,"viewportProjection":"orthographic","viewportTonemap":"aces"})").has_value());
}

TEST_CASE("editor: the viewport's field of view is an integer in [10, 120] (task F.2.2, EP27)") {
    const auto doc = [](const std::string& value) { return R"({"version":1,"viewportFovDegrees":)" + value + "}"; };
    const std::optional<EditorPrefs> low = parseEditorPrefs(doc("10"));
    REQUIRE(low.has_value());
    CHECK(low->viewport.fovDegrees == 10);
    const std::optional<EditorPrefs> high = parseEditorPrefs(doc("120"));
    REQUIRE(high.has_value());
    CHECK(high->viewport.fovDegrees == 120);
    CHECK_FALSE(parseEditorPrefs(doc("9")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("121")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("60.0")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("60.5")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("\"60\"")).has_value());
}

TEST_CASE(
    "editor: the viewport's exposure is a number in [2^-6, 2^6], validated and never clamped (task F.2.2, EP28)") {
    const auto doc = [](const std::string& value) { return R"({"version":1,"viewportExposure":)" + value + "}"; };
    const std::optional<EditorPrefs> low = parseEditorPrefs(doc("0.015625"));
    REQUIRE(low.has_value());
    CHECK(low->viewport.tonemap.exposure == engine::render::MIN_EXPOSURE);
    const std::optional<EditorPrefs> high = parseEditorPrefs(doc("64"));
    REQUIRE(high.has_value());
    CHECK(high->viewport.tonemap.exposure == engine::render::MAX_EXPOSURE);
    const std::optional<EditorPrefs> half = parseEditorPrefs(doc("0.5"));
    REQUIRE(half.has_value());
    CHECK(half->viewport.tonemap.exposure == 0.5F);
    CHECK_FALSE(parseEditorPrefs(doc("0.0156")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("64.5")).has_value());
    CHECK_FALSE(parseEditorPrefs(doc("1e39")).has_value());  // rounds to an infinity
    CHECK_FALSE(parseEditorPrefs(doc("\"1\"")).has_value());
    // One bad value costs every preference, as the snap steps do.
    CHECK_FALSE(parseEditorPrefs(R"({"version":1,"focusFollowsSelection":false,"viewportExposure":0})").has_value());
}
