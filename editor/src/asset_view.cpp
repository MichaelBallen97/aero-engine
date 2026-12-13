// Aero Engine — the asset browser's presentation model (task 3.1.3). PURE: no ImGui, no
// <filesystem>, no GPU, no logging (INV-V8). Every rule here is provable from a std::vector or
// std::span literal with no context of any kind.
#include <aero/editor/asset_view.hpp>
#include <aero/editor/editor_glyphs.hpp>
#include <aero/editor/editor_theme.hpp>   // task E.6.1 -- iconColorFor's seven colours
#include <aero/editor/esbuild_tool.hpp>   // task 4.4.1 -- isScriptAssetName (pure)
#include <aero/editor/project_files.hpp>  // task F.2.3 -- leafOf
#include <aero/editor/project_state.hpp>  // task F.2.3 -- isSceneFileName

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace engine::editor {
namespace {

// ASCII-only, locale-independent. NEVER std::tolower(char): UTF-8 continuation bytes are NEGATIVE as
// char, which is UB and trips bugprone-signed-char-misuse (project_files.cpp:44-46's precedent,
// copied TU-locally -- there is no shared header for a two-line function).
constexpr unsigned char foldAscii(unsigned char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<unsigned char>(c + ('a' - 'A')) : c;
}

// task E.6.1: a theme colour as the browser's icon colour -- designated, in declaration order.
[[nodiscard]] constexpr IconColor iconColorOf(Srgb8 c) noexcept {
    return IconColor{.r = c.r, .g = c.g, .b = c.b, .a = c.a};
}

// The RAW bytes of the extension (no case folding), or empty when there is none, OR when the last
// '.' is the final byte ("x." has no extension -- a trailing dot is Unknown/FILE).
[[nodiscard]] std::string_view rawExtensionOf(std::string_view fileName) noexcept {
    const std::size_t dot = fileName.find_last_of('.');
    if (dot == std::string_view::npos || dot + 1 == fileName.size()) {
        return {};
    }
    // The pointer+size constructor NEVER throws, unlike substr (bugprone-exception-escape in a
    // noexcept function) -- the same idiom the header's own implementation notes require.
    return std::string_view(fileName.data() + dot + 1, fileName.size() - dot - 1);
}

// ASCII-case-insensitive compare between a raw (possibly mixed-case) extension and an all-lowercase
// literal. `noexcept` and allocation-free -- bugprone-exception-escape forbids a `substr` here.
[[nodiscard]] bool extensionEqualsFolded(std::string_view rawExt, std::string_view lowerLiteral) noexcept {
    if (rawExt.size() != lowerLiteral.size()) {
        return false;
    }
    for (std::size_t i = 0; i < rawExt.size(); ++i) {
        if (foldAscii(static_cast<unsigned char>(rawExt[i])) != static_cast<unsigned char>(lowerLiteral[i])) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool extensionIn(std::string_view rawExt, std::span<const std::string_view> table) noexcept {
    for (const std::string_view lit : table) {
        if (extensionEqualsFolded(rawExt, lit)) {
            return true;
        }
    }
    return false;
}

// modernize-avoid-c-arrays is live; <array> is included EXPLICITLY -- it is not transitive on
// libstdc++ or MSVC (3.1.1's BLOCKING-1).
constexpr std::array<std::string_view, 10> TEXTURE_EXTENSIONS{"png", "jpg", "jpeg", "tga",  "bmp",
                                                              "gif", "hdr", "psd",  "ktx2", "dds"};
constexpr std::array<std::string_view, 8> MODEL_EXTENSIONS{"gltf", "glb", "fbx", "obj", "blend", "dae", "ply", "stl"};
constexpr std::array<std::string_view, 4> AUDIO_EXTENSIONS{"wav", "mp3", "ogg", "flac"};
constexpr std::array<std::string_view, 7> TEXT_EXTENSIONS{"json", "txt", "md", "hlsl", "glsl", "ts", "js"};
// task 3.4.2 (D9): the FIFTH kind table. Deliberately not folded into TEXT_EXTENSIONS even though an
// .aeromat IS JSON: the browser's job here is to say what a file MEANS, and a material is an editable
// asset with its own panel, not a text file.
constexpr std::array<std::string_view, 1> MATERIAL_EXTENSIONS{"aeromat"};
// task 4.4.4: the SIXTH kind table. A .aeroprefab is scene-format JSON, and like a material it is not a text file.
constexpr std::array<std::string_view, 1> PREFAB_EXTENSIONS{"aeroprefab"};

// The stb-decodable SUBSET of TEXTURE_EXTENSIONS -- deliberately a SEPARATE table (D7/seed S32), not
// derived from it: .ktx2 and .dds are textures that get an icon, never a decode attempt.
constexpr std::array<std::string_view, 8> THUMBNAIL_DECODABLE_EXTENSIONS{"png", "jpg", "jpeg", "tga",
                                                                         "bmp", "gif", "hdr",  "psd"};

}  // namespace

AssetKind classifyAssetKind(std::string_view fileName, bool isDirectory, ProjectLanguage language) noexcept {
    if (isDirectory) {
        return AssetKind::Folder;
    }
    // task 4.4.1: before the tables, so a .ts the transpiler bundles is never Text. Task 4.6.1: only a TypeScript
    // project transpiles, so a C++ project's .ts falls through to TEXT_EXTENSIONS.
    if (language == ProjectLanguage::Ts && isScriptAssetName(fileName)) {
        return AssetKind::Script;
    }
    const std::string_view ext = rawExtensionOf(fileName);
    if (ext.empty()) {
        return AssetKind::Unknown;
    }
    if (extensionIn(ext, TEXTURE_EXTENSIONS)) {
        return AssetKind::Texture;
    }
    if (extensionIn(ext, MODEL_EXTENSIONS)) {
        return AssetKind::Model;
    }
    if (extensionIn(ext, AUDIO_EXTENSIONS)) {
        return AssetKind::Audio;
    }
    if (extensionIn(ext, TEXT_EXTENSIONS)) {
        return AssetKind::Text;
    }
    if (extensionIn(ext, MATERIAL_EXTENSIONS)) {
        return AssetKind::Material;
    }
    if (extensionIn(ext, PREFAB_EXTENSIONS)) {
        return AssetKind::Prefab;
    }
    return AssetKind::Unknown;
}

bool isThumbnailDecodable(std::string_view fileName) noexcept {
    const std::string_view ext = rawExtensionOf(fileName);
    if (ext.empty()) {
        return false;
    }
    return extensionIn(ext, THUMBNAIL_DECODABLE_EXTENSIONS);
}

std::string_view assetKindLabel(AssetKind kind) noexcept {
    switch (kind) {
        case AssetKind::Folder:
            return "Folder";
        case AssetKind::Texture:
            return "Texture";
        case AssetKind::Model:
            return "Model";
        case AssetKind::Audio:
            return "Audio";
        case AssetKind::Text:
            return "Text";
        case AssetKind::Material:
            return "Material";
        case AssetKind::Script:
            return "Script";
        case AssetKind::Prefab:
            return "Prefab";
        case AssetKind::Unknown:
            return "Unknown";
    }
    return "Unknown";  // unreachable; enumerated so a new AssetKind is a -Wswitch warning, not silent
}

std::string importNotNeededText(std::string_view relativePath, bool isFolder, ProjectLanguage language) {
    const std::string_view leaf = leafOf(relativePath);
    std::string_view noun;
    if (!isFolder && isSceneFileName(leaf)) {
        noun = "a scene";  // before the kind: a scene is Text by kind
    } else {
        switch (classifyAssetKind(leaf, isFolder, language)) {
            case AssetKind::Folder:
                noun = "a folder";
                break;
            case AssetKind::Texture:
                noun = "a texture";
                break;
            case AssetKind::Audio:
                noun = "an audio file";
                break;
            case AssetKind::Text:
                noun = "a text file";
                break;
            case AssetKind::Material:
                noun = "a material";
                break;
            case AssetKind::Script:
                noun = "a script";
                break;
            case AssetKind::Prefab:
                noun = "a prefab";
                break;
            case AssetKind::Model:
            case AssetKind::Unknown:
                break;
        }
    }
    if (noun.empty()) {
        return std::format("'{}': no importer claims this file type.", relativePath);
    }
    return std::format("'{}' is {}: it needs no import.", relativePath, noun);
}

namespace {
constexpr std::size_t ICON_LABEL_MAX_LENGTH = 4;

[[nodiscard]] char upperAscii(unsigned char c) noexcept {
    return static_cast<char>((c >= 'a' && c <= 'z') ? static_cast<unsigned char>(c - ('a' - 'A')) : c);
}
}  // namespace

std::string iconLabelFor(std::string_view fileName) {
    // task 4.4.4: ahead of the extension rule, which would keep "AERB" of a long extension.
    if (classifyAssetKind(fileName, /*isDirectory=*/false, KIND_LANGUAGE_NEUTRAL) == AssetKind::Prefab) {
        return "PFAB";
    }
    const std::string_view ext = rawExtensionOf(fileName);
    if (ext.empty()) {
        return "FILE";  // no extension, or a trailing dot ("x.")
    }
    for (const unsigned char c : ext) {
        if (c > 0x7FU) {
            return "FILE";  // a non-ASCII byte ANYWHERE in the extension -- never mangle bytes (AV23)
        }
    }
    std::string label;
    if (ext.size() <= ICON_LABEL_MAX_LENGTH) {
        label.reserve(ext.size());
        for (const unsigned char c : ext) {
            label.push_back(upperAscii(c));
        }
        return label;
    }
    // Longer than 4: keep the first 3 characters plus the LAST one, so a numbered extension
    // ("model.blend1", "model.blend2", …) keeps its distinguishing digit instead of losing it to a
    // plain head-truncation -- "model.blend1" -> "BLE1" (AV21, seed S18). ASCII-only, so slicing by
    // byte count never risks cutting a multi-byte UTF-8 sequence (already refused above).
    label.reserve(ICON_LABEL_MAX_LENGTH);
    label.push_back(upperAscii(static_cast<unsigned char>(ext[0])));
    label.push_back(upperAscii(static_cast<unsigned char>(ext[1])));
    label.push_back(upperAscii(static_cast<unsigned char>(ext[2])));
    label.push_back(upperAscii(static_cast<unsigned char>(ext.back())));
    return label;
}

IconColor iconColorFor(AssetKind kind) noexcept {
    // task E.6.1: the seven colours are EDITOR_THEME.assetKind (editor_theme.hpp), byte-identical.
    switch (kind) {
        case AssetKind::Folder:
            return iconColorOf(EDITOR_THEME.assetKind.folder);
        case AssetKind::Texture:
            return iconColorOf(EDITOR_THEME.assetKind.texture);
        case AssetKind::Model:
            return iconColorOf(EDITOR_THEME.assetKind.model);
        case AssetKind::Audio:
            return iconColorOf(EDITOR_THEME.assetKind.audio);
        case AssetKind::Text:
            return iconColorOf(EDITOR_THEME.assetKind.text);
        case AssetKind::Material:
            return iconColorOf(EDITOR_THEME.assetKind.material);
        case AssetKind::Script:
            return iconColorOf(EDITOR_THEME.assetKind.script);
        case AssetKind::Prefab:
            return iconColorOf(EDITOR_THEME.assetKind.prefab);
        case AssetKind::Unknown:
            return iconColorOf(EDITOR_THEME.assetKind.unknown);
    }
    return IconColor{};  // unreachable; enumerated so a new AssetKind is a -Wswitch warning
}

float tileEdgeFontMultiple(TileSize size) noexcept {
    switch (size) {
        case TileSize::Small:
            return 4.0F;
        case TileSize::Medium:
            return 6.0F;
        case TileSize::Large:
            return 8.0F;
    }
    return 6.0F;  // unreachable; enumerated so a new TileSize is a -Wswitch warning
}

int gridColumnsFor(float availWidth, float tileWidth, float spacing) noexcept {
    const float denom = tileWidth + spacing;
    if (!(availWidth > 0.0F) || !(denom > 0.0F)) {
        return 1;  // NaN-safe (every `>` on NaN is false) and division-safe -- NEVER 0
    }
    const float columnsF = (availWidth + spacing) / denom;
    if (!(columnsF >= 1.0F)) {
        return 1;
    }
    // An infinite availWidth (or a subnormal denom) produces an infinite quotient, and casting +inf
    // to int is UNDEFINED BEHAVIOUR -- an UBSan abort, not a warning (AV31). Clamp to the largest
    // value a caller's `(n + columns - 1) / columns` can use safely; still >= 1, which is all AV31
    // asserts.
    constexpr float MAX_REPRESENTABLE_COLUMNS = 1'000'000.0F;
    if (!(columnsF < MAX_REPRESENTABLE_COLUMNS)) {
        return static_cast<int>(MAX_REPRESENTABLE_COLUMNS);
    }
    return static_cast<int>(columnsF);  // floor: a positive float truncates toward zero, i.e. floors
}

bool matchesFilter(std::string_view leafName, bool isDirectory, const AssetFilter& filter,
                   ProjectLanguage language) noexcept {
    if (!filter.anyKind) {
        const AssetKind kind = classifyAssetKind(leafName, isDirectory, language);
        if (kind != filter.kind) {
            return false;
        }
    }
    if (filter.query.empty()) {
        return true;
    }
    if (filter.query.size() > leafName.size()) {
        return false;
    }
    // ASCII-case-insensitive substring search, allocation-free (noexcept forbids substr/string).
    const std::size_t queryLen = filter.query.size();
    const std::size_t last = leafName.size() - queryLen;
    for (std::size_t start = 0; start <= last; ++start) {
        bool matched = true;
        for (std::size_t i = 0; i < queryLen; ++i) {
            const unsigned char a = foldAscii(static_cast<unsigned char>(leafName[start + i]));
            const unsigned char b = foldAscii(static_cast<unsigned char>(filter.query[i]));
            if (a != b) {
                matched = false;
                break;
            }
        }
        if (matched) {
            return true;
        }
    }
    return false;
}

// task E.4.4 -- the rationale for both terms is at the declaration (asset_view.hpp).
bool isBrowserVisibleName(std::string_view leafName, bool isDirectory) noexcept {
    return isDirectory || (!isMetaFileName(leafName) && !isIgnoredAssetName(leafName));
}

std::vector<std::size_t> filterEntriesByKind(std::span<const FileEntry> entries, const AssetFilter& filter,
                                             ProjectLanguage language) {
    std::vector<std::size_t> indices;
    indices.reserve(entries.size());
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (matchesFilter(entries[i].name, entries[i].isDirectory, filter, language)) {
            indices.push_back(i);
        }
    }
    return indices;
}

SearchResult searchAssets(std::span<const AssetRecord> records, const AssetFilter& filter, ProjectLanguage language,
                          std::size_t cap) {
    SearchResult result;
    for (std::size_t i = 0; i < records.size(); ++i) {
        const AssetRecord& record = records[i];
        const std::size_t lastSlash = record.relativePath.find_last_of('/');
        const std::string_view leaf = lastSlash == std::string::npos
                                          ? std::string_view(record.relativePath)
                                          : std::string_view(record.relativePath).substr(lastSlash + 1);
        // A record never carries its own isDirectory flag (AssetDatabase records only FILES) -- every
        // record here is a file, so `isDirectory` is always false at this call site.
        if (!matchesFilter(leaf, /*isDirectory=*/false, filter, language)) {
            continue;
        }
        ++result.total;  // UNCAPPED (seed S15) -- incremented for every match, capped or not
        if (result.hits.size() < cap) {
            result.hits.push_back(SearchHit{.relativePath = record.relativePath, .recordIndex = i});
        }
    }
    result.truncated = result.total > result.hits.size();
    return result;
}

namespace {

// A metric that is not a finite, positive number contributes NOTHING. `value > 0.0F` is false for a NaN.
[[nodiscard]] float usableMetric(float value) noexcept {
    const bool usable = std::isfinite(value) && value > 0.0F;
    return usable ? value : 0.0F;
}

}  // namespace

AssetBrowserLayout assetBrowserLayout(const AssetBrowserLayoutMetrics& metrics) noexcept {
    const float avail = usableMetric(metrics.availHeight);
    const float frame = usableMetric(metrics.frameHeight);
    const float spacing = usableMetric(metrics.itemSpacingY);
    // ImGui draws neither pane's child shorter than 4 points (IMGUI_WINDOW_HARD_MIN_SIZE: neither has ResizeY), so no
    // pane is shorter; asset_browser_panel.cpp static_asserts the macro and the rounding term beside it.
    constexpr float CHILD_MIN_HEIGHT = 4.0F;  // asset_browser_chrome.cpp's CONTENTS_MIN_HEIGHT, for its reason
    // task E.6.3 (the code-review round, rounds 2 and 3): the contents pane draws its crumb row, rule and spacing above
    // its child INSIDE paneHeight, so this is the shortest pane the row shows in: that chrome and one frame height of
    // contents below it, never under ImGui's child -- a height, not a whole entry (in List view the frozen column
    // headers and the top of the first entry; the header's THE FOLD). Elsewhere the row folds. The body yields to keep
    // it in both modes, so the mode moves no height in this budget.
    const float rowFloor = usableMetric(metrics.paneChromeHeight) + std::max(frame, CHILD_MIN_HEIGHT);
    const float bodyFloor = std::max(usableMetric(metrics.textLineHeight), 1.0F);
    AssetBrowserLayout layout;
    // The footer's reservation is today's GetFrameHeightWithSpacing(): the spacing after the region above
    // it plus a frame-height line, which the footer's one text line fits inside.
    layout.footerHeight = spacing + frame;
    // The Issues region the list takes OPEN at its one-row floor, whatever its state. The mode reads it, so opening or
    // closing the list never shows or folds the row, and closing it never shrinks the ##contents child.
    float issuesAtFloor = 0.0F;
    if (metrics.issuesShown) {
        layout.issuesHeight = frame + spacing;  // the CollapsingHeader is one frame tall
        // Summed as the open arm sums it below, so at the body's floor the two agree exactly.
        issuesAtFloor = layout.issuesHeight + (bodyFloor + spacing);
        if (metrics.issuesOpen) {
            // Whole points, so every height here stays exact for whole-point metrics.
            const float cap = std::max(std::floor(ASSET_ISSUES_BODY_MAX_FRACTION * avail), bodyFloor);
            const float wanted = std::min(std::max(usableMetric(metrics.issuesContentHeight), bodyFloor), cap);
            const float paneMin = std::max(ASSET_PANES_MIN_FONT * usableMetric(metrics.fontSize), rowFloor);
            const float room = avail - layout.footerHeight - layout.issuesHeight - spacing - paneMin;
            layout.issuesBodyHeight = std::max(std::min(wanted, room), bodyFloor);
            layout.issuesHeight += layout.issuesBodyHeight + spacing;
        }
    }
    const float remainder = avail - layout.footerHeight - layout.issuesHeight;
    layout.crumbRowShown = avail - layout.footerHeight - issuesAtFloor >= rowFloor;
    layout.paneHeight = std::max(remainder, CHILD_MIN_HEIGHT);  // == remainder >= rowFloor whenever the row shows
    return layout;
}

// ---- task E.4.5 (the code-review round): caption lines ------------------------------------------------------
namespace {

constexpr std::string_view CAPTION_ELLIPSIS = AERO_GLYPH_ELLIPSIS;  // U+2026, one glyph in the editor's font

[[nodiscard]] bool isUtf8Continuation(char byte) noexcept {
    return (static_cast<unsigned char>(byte) & 0xC0U) == 0x80U;
}

}  // namespace

std::string elideCaptionRight(std::string_view text, const CaptionLineFits& fits) {
    if (fits(text)) {
        return std::string(text);
    }
    // Every prefix a cut may keep ends on a UTF-8 boundary: the start of each code point after the first, and the
    // text's own end. A longer prefix is never easier to fit than a shorter one, so the longest that fits beside
    // the ellipsis is found by bisection over THIS list -- the second code-review round. elideForCaption's old
    // bisection ran over BYTES and stepped each probe back to a boundary, and a probe inside the FIRST code point
    // stepped back to byte 0, where it gave up: "\xF0\x9F\x98\x80ab" at two code points answered the ellipsis
    // alone. Wherever the old body did not give up, this answers exactly what it answered.
    std::vector<std::size_t> ends;
    for (std::size_t at = 1; at < text.size(); ++at) {
        if (!isUtf8Continuation(text[at])) {
            ends.push_back(at);
        }
    }
    ends.push_back(text.size());
    // `fitting` counts the ends whose prefix fits: the first `fitting` of them do, the rest do not.
    std::size_t fitting = 0;
    std::size_t hi = ends.size();
    std::string candidate;
    while (fitting < hi) {
        const std::size_t mid = fitting + ((hi - fitting) / 2);
        candidate.assign(text.substr(0, ends[mid]));
        candidate += CAPTION_ELLIPSIS;
        if (fits(candidate)) {
            fitting = mid + 1;
        } else {
            hi = mid;
        }
    }
    std::string result(fitting == 0 ? std::string_view{} : text.substr(0, ends[fitting - 1]));
    result += CAPTION_ELLIPSIS;
    return result;
}

std::string subtitledTileCaptionLine(std::string_view captionSource, std::string_view leaf,
                                     const CaptionLineFits& fits) {
    if (fits(captionSource)) {
        return std::string(captionSource);
    }
    if (leaf.empty() || leaf.size() >= captionSource.size() || !captionSource.ends_with(leaf)) {
        return elideCaptionRight(captionSource, fits);  // no folder to drop: today's caption rule
    }
    std::string candidate(CAPTION_ELLIPSIS);
    candidate += leaf;
    if (!fits(candidate)) {
        return elideCaptionRight(leaf, fits);  // not even the whole name fits: keep its FRONT
    }
    // Every start a kept suffix may take: each UTF-8 boundary after the first byte, then the leaf's own start,
    // which fits (measured just above). A longer suffix is never easier to fit than a shorter one, so the first
    // start that fits is found by bisection over this list -- never over raw bytes, which may split a sequence.
    const std::size_t leafStart = captionSource.size() - leaf.size();
    std::vector<std::size_t> starts;
    for (std::size_t at = 1; at < leafStart; ++at) {
        if (!isUtf8Continuation(captionSource[at])) {
            starts.push_back(at);
        }
    }
    starts.push_back(leafStart);
    std::size_t lo = 0;
    std::size_t hi = starts.size() - 1;
    while (lo < hi) {
        const std::size_t mid = lo + ((hi - lo) / 2);
        candidate.assign(CAPTION_ELLIPSIS);
        candidate += captionSource.substr(starts[mid]);
        if (fits(candidate)) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    std::string result(CAPTION_ELLIPSIS);
    result += captionSource.substr(starts[lo]);
    return result;
}

}  // namespace engine::editor
