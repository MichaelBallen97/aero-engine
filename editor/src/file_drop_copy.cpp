// Aero Engine — the file-drop copy job (task F.3.1). The ONE thread site in the editor. The worker copies bytes and
// nothing else: it writes no log line, opens no database and no scene, and names no UI symbol. Anything that must be
// reported is left in the results for the main thread, which also performs the final move and the trash move.
//
// Every path is built from UTF-8 bytes, every filesystem call takes an error code, and no iterator or stream is alive
// when a result is published (Windows cannot move an entry whose handle is still open).
#include "file_drop_copy.hpp"

#include <aero/editor/asset_actions.hpp>
#include <aero/editor/asset_meta.hpp>
#include <aero/editor/project_files.hpp>
#include <aero/editor/scene_containment.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace engine::editor {

namespace {

std::filesystem::path pathFromUtf8(std::string_view utf8) {
    const std::u8string bytes(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size());
    return std::filesystem::path(bytes);
}

std::string utf8Of(const std::filesystem::path& path) {
    const std::u8string bytes = path.u8string();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::string genericUtf8Of(const std::filesystem::path& path) {
    const std::u8string bytes = path.generic_u8string();
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

bool isSeparator(char c) noexcept { return c == '/' || c == '\\'; }

// The source without its trailing separators, keeping one character so a bare root stays a root.
std::string_view trimTrailingSeparators(std::string_view path) noexcept {
    while (path.size() > 1U && isSeparator(path.back())) {
        path = path.substr(0U, path.size() - 1U);
    }
    return path;
}

// One sentence for a failed call: the code's own message, or a fixed phrase when the call left none.
std::string failureText(const std::error_code& ec, std::string_view fallback) {
    return ec ? ec.message() : std::string(fallback);
}

struct DirectoryStep {
    bool failed = false;   // `item.error` says why
    bool stopped = false;  // the stop flag ended the walk
};

// The copy of ONE directory's entries into its staged twin; folders found are pushed on `pending`. The iterator dies
// before this function returns.
DirectoryStep copyDirectoryEntries(const std::filesystem::path& sourceDir, const std::filesystem::path& stagedDir,
                                   std::vector<std::pair<std::filesystem::path, std::filesystem::path>>& pending,
                                   DropItemResult& item, const std::atomic<bool>& stop) {
    std::error_code ec;
    // A folder found earlier is opened only while it is still a folder: one that has become a link since is never
    // followed. The status of the entry itself, never is_directory(path), which reads through a link.
    const std::filesystem::file_status own = std::filesystem::symlink_status(sourceDir, ec);
    if (ec || !std::filesystem::is_directory(own)) {
        item.error = failureText(ec, "a folder changed during the copy");
        return {.failed = true, .stopped = false};
    }
    std::filesystem::directory_iterator iterator(sourceDir, ec);
    if (ec) {
        item.error = failureText(ec, "the folder cannot be read");
        return {.failed = true, .stopped = false};
    }
    const std::filesystem::directory_iterator end;
    for (; iterator != end; iterator.increment(ec)) {
        if (ec) {
            break;
        }
        if (stop.load(std::memory_order_relaxed)) {
            return {.failed = false, .stopped = true};
        }
        const std::filesystem::path entryPath = iterator->path();
        const std::filesystem::path name = entryPath.filename();
        const std::filesystem::file_status status = std::filesystem::symlink_status(entryPath, ec);
        if (ec) {
            item.error = failureText(ec, "an entry cannot be read");
            return {.failed = true, .stopped = false};
        }
        if (std::filesystem::is_symlink(status)) {
            ++item.skippedLinks;
        } else if (std::filesystem::is_regular_file(status)) {
            if (isMetaFileName(utf8Of(name))) {
                ++item.skippedSidecars;
            } else {
                std::filesystem::copy_file(entryPath, stagedDir / name, std::filesystem::copy_options::none, ec);
                if (ec) {
                    item.error = failureText(ec, "a file cannot be copied");
                    return {.failed = true, .stopped = false};
                }
            }
        } else if (std::filesystem::is_directory(status)) {
            const std::filesystem::path stagedChild = stagedDir / name;
            const bool created = std::filesystem::create_directory(stagedChild, ec);
            if (ec || !created) {
                item.error = failureText(ec, "a staged folder is already there");
                return {.failed = true, .stopped = false};
            }
            pending.emplace_back(entryPath, stagedChild);
        } else {
            ++item.skippedSpecial;
        }
    }
    if (ec) {
        item.error = failureText(ec, "the folder cannot be read");
        return {.failed = true, .stopped = false};
    }
    return {.failed = false, .stopped = false};
}

// The sentence for an item that was accepted at the drop and no longer passes: the refusal's own words when there is
// one, else the kind it has become.
std::string changedSourceText(const DropItemCheck& again) {
    std::string text = "it changed after the drop, and ";
    if (again.refusal != DropItemRefusal::None) {
        text += dropItemRefusalReason(again.refusal);
    } else {
        text += again.isDirectory ? "it is now a folder" : "it is now a file";
    }
    return text;
}

void copyOneItem(const FileDropItem& source, std::string_view projectRootUtf8,
                 const std::filesystem::path& destinationDir, DropItemResult& item, const std::atomic<bool>& stop) {
    // The drop-time classification is stale by now: earlier items have copied, and a held job has waited. The item is
    // judged again, by the same rules and against the same root, before anything is staged for it.
    const DropItemCheck again = classifyDropItem(source.sourceAbsolute, projectRootUtf8);
    if (again.refusal != DropItemRefusal::None || again.isDirectory != source.isDirectory) {
        item.status = DropCopyStatus::Failed;
        item.error = changedSourceText(again);
        return;
    }
    std::error_code ec;
    const std::filesystem::path from = pathFromUtf8(trimTrailingSeparators(source.sourceAbsolute));
    const std::filesystem::path staged = destinationDir / pathFromUtf8(source.stagingLeaf);
    if (!source.isDirectory) {
        std::filesystem::copy_file(from, staged, std::filesystem::copy_options::none, ec);
        if (ec) {
            item.status = DropCopyStatus::Failed;
            item.error = failureText(ec, "the file cannot be copied");
            return;
        }
        item.status = DropCopyStatus::Copied;
        return;
    }
    const bool created = std::filesystem::create_directory(staged, ec);
    if (ec || !created) {
        item.status = DropCopyStatus::Failed;
        item.error = failureText(ec, "the staging folder is already there");
        return;
    }
    // An explicit stack of (source, staged) folder pairs: the walk never recurses.
    std::vector<std::pair<std::filesystem::path, std::filesystem::path>> pending;
    pending.emplace_back(from, staged);
    while (!pending.empty()) {
        const std::pair<std::filesystem::path, std::filesystem::path> pair = std::move(pending.back());
        pending.pop_back();
        const DirectoryStep step = copyDirectoryEntries(pair.first, pair.second, pending, item, stop);
        if (step.failed) {
            item.status = DropCopyStatus::Failed;
            return;
        }
        if (step.stopped) {
            item.status = DropCopyStatus::Stopped;
            return;
        }
    }
    item.status = DropCopyStatus::Copied;
}

}  // namespace

DropItemCheck classifyDropItem(std::string_view sourceAbsoluteUtf8, std::string_view projectRootUtf8) {
    DropItemCheck check;
    const std::string_view trimmed = trimTrailingSeparators(sourceAbsoluteUtf8);
    const std::filesystem::path source = pathFromUtf8(trimmed);
    std::error_code ec;
    const std::filesystem::file_status status = std::filesystem::symlink_status(source, ec);
    if (ec || status.type() == std::filesystem::file_type::not_found ||
        status.type() == std::filesystem::file_type::none) {
        check.refusal = DropItemRefusal::Gone;
        return check;
    }
    check.isDirectory = std::filesystem::is_directory(status);
    check.leaf = utf8Of(source.filename());
    if (std::filesystem::is_symlink(status)) {
        check.refusal = DropItemRefusal::SymbolicLink;
        return check;
    }
    if (!std::filesystem::is_regular_file(status) && !std::filesystem::is_directory(status)) {
        check.refusal = DropItemRefusal::Special;
        return check;
    }
    if (isMetaFileName(check.leaf)) {
        check.refusal = DropItemRefusal::Sidecar;
        return check;
    }
    if (validateAssetName(check.leaf) != AssetNameRefusal::None) {
        check.refusal = DropItemRefusal::BadName;
        return check;
    }
    if (projectRootUtf8.empty()) {
        return check;
    }
    // The lexical test first, then the same test on the physical paths, which catches a path that reaches the project
    // through a link in one of its parents.
    const std::string src = normalizeForContainment(trimmed);
    const std::string root = normalizeForContainment(projectRootUtf8);
    const std::string srcDir = check.isDirectory ? src : genericUtf8Of(pathFromUtf8(src).parent_path());
    if (directoryWithin(srcDir, root)) {
        check.refusal = DropItemRefusal::InsideProject;
        return check;
    }
    if (check.isDirectory && directoryWithin(root, src)) {
        check.refusal = DropItemRefusal::ContainsProject;
        return check;
    }
    const std::string physicalDir = canonicalDirectory(srcDir);
    const std::string physicalRoot = canonicalDirectory(root);
    if (!physicalDir.empty() && !physicalRoot.empty()) {
        if (directoryWithin(physicalDir, physicalRoot)) {
            check.refusal = DropItemRefusal::InsideProject;
        } else if (check.isDirectory && directoryWithin(physicalRoot, physicalDir)) {
            check.refusal = DropItemRefusal::ContainsProject;
        }
    }
    return check;
}

// The words of a per-item refusal, after "drop: refused '<path>', " at the drop and after "it changed after the drop,
// and " on the worker.
std::string_view dropItemRefusalReason(DropItemRefusal refusal) noexcept {
    switch (refusal) {
        case DropItemRefusal::None:
            return {};
        case DropItemRefusal::Gone:
            return "it no longer exists";
        case DropItemRefusal::SymbolicLink:
            return "it is a symbolic link";
        case DropItemRefusal::Special:
            return "it is neither a regular file nor a folder";
        case DropItemRefusal::Sidecar:
            return "a .meta file belongs to an asset and is never copied on its own";
        case DropItemRefusal::BadName:
            return "its name cannot be an asset's name";
        case DropItemRefusal::InsideProject:
            return "it is already inside the project; move it in the Assets panel instead";
        case DropItemRefusal::ContainsProject:
            return "it contains the project, so copying it would copy it into itself";
    }
    return {};
}

void runDropCopy(const FileDropJobSpec& spec, std::vector<DropItemResult>& results, const std::atomic<bool>& stop) {
    results.assign(spec.items.size(), DropItemResult{});
    std::filesystem::path destinationDir = pathFromUtf8(spec.assetsRoot);
    if (!spec.destinationRelative.empty()) {
        destinationDir /= pathFromUtf8(spec.destinationRelative);
    }
    for (std::size_t index = 0; index < spec.items.size(); ++index) {
        if (stop.load(std::memory_order_relaxed)) {
            continue;  // every remaining result stays Stopped
        }
        copyOneItem(spec.items[index], spec.projectRoot, destinationDir, results[index], stop);
    }
}

FileDropCopy::FileDropCopy(Key /*key*/, FileDropJobSpec job, bool startHeld)
    : jobSpec(std::move(job)), held(startHeld) {}

FileDropCopy::~FileDropCopy() {
    requestStop();
    release();
    join();
}

std::unique_ptr<FileDropCopy> FileDropCopy::start(FileDropJobSpec spec, bool held) {
    std::unique_ptr<FileDropCopy> job = std::make_unique<FileDropCopy>(Key{}, std::move(spec), held);
    try {
        FileDropCopy* const self = job.get();
        job->worker = std::thread([self] { self->run(); });
    } catch (const std::system_error&) {
        return nullptr;
    }
    return job;
}

void FileDropCopy::run() {
    {
        std::unique_lock<std::mutex> lock(gate);
        wake.wait(lock, [this] { return !held || stopFlag.load(std::memory_order_relaxed); });
    }
    runDropCopy(jobSpec, resultList, stopFlag);
    done.store(true, std::memory_order_release);
}

bool FileDropCopy::finished() const noexcept { return done.load(std::memory_order_acquire); }

void FileDropCopy::requestStop() noexcept {
    {
        const std::lock_guard<std::mutex> lock(gate);
        stopFlag.store(true, std::memory_order_relaxed);
    }
    wake.notify_all();
}

void FileDropCopy::release() noexcept {
    {
        const std::lock_guard<std::mutex> lock(gate);
        held = false;
    }
    wake.notify_all();
}

void FileDropCopy::join() noexcept {
    if (worker.joinable()) {
        worker.join();
    }
}

}  // namespace engine::editor
