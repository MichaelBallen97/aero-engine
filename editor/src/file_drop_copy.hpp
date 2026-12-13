#pragma once
// Aero Engine — the file-drop copy job (task F.3.1). SRC-PRIVATE: the editor's one worker thread lives behind this
// header. The worker copies each accepted item into a hidden staging entry beside its final name and publishes once;
// it logs nothing, opens no database, reads no scene and names no ImGui symbol. Everything it must tell the main thread
// is in `results()`, read only after `finished()`. The final rename and the trash move belong to the main thread.
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace engine::editor {

enum class DropItemRefusal : std::uint8_t {
    None = 0,
    Gone,
    SymbolicLink,
    Special,
    Sidecar,
    BadName,
    InsideProject,
    ContainsProject
};

struct DropItemCheck {
    DropItemRefusal refusal = DropItemRefusal::None;
    bool isDirectory = false;
    std::string leaf;  // the source's last segment, a trailing separator ignored
};

// D15, in this order, on the main thread at the drop, and again on the worker before the item's copy begins: Gone
// (symlink_status fails or is not_found); SymbolicLink (the dropped path itself is a link -- never followed); Special
// (neither a regular file nor a directory); Sidecar (isMetaFileName(leaf)); BadName (validateAssetName(leaf) != None);
// InsideProject; ContainsProject.
[[nodiscard]] DropItemCheck classifyDropItem(std::string_view sourceAbsoluteUtf8, std::string_view projectRootUtf8);

// The words of a per-item refusal: lower case, no trailing stop; empty for None.
[[nodiscard]] std::string_view dropItemRefusalReason(DropItemRefusal refusal) noexcept;

struct FileDropItem {
    std::string sourceAbsolute;
    std::string leaf;
    bool isDirectory = false;
    std::string stagingLeaf;
};

struct FileDropJobSpec {
    std::string projectRoot;          // captured at start: a cancel trashes into THIS project
    std::string assetsRoot;           // the panel's root at start
    std::string destinationRelative;  // "" == the assets root
    std::vector<FileDropItem> items;  // only the accepted ones, in drop order
};

enum class DropCopyStatus : std::uint8_t { Copied = 0, Failed, Stopped };

struct DropItemResult {
    DropCopyStatus status = DropCopyStatus::Stopped;
    std::uint32_t skippedLinks = 0;
    std::uint32_t skippedSidecars = 0;
    std::uint32_t skippedSpecial = 0;
    std::string error;  // the first error's message; "" unless Failed
};

// The worker's body, callable on any thread. Copies each item into <assetsRoot>/<destination>/<stagingLeaf>; `results`
// is resized to items.size() first. Reads `stop` before each item and between entries.
void runDropCopy(const FileDropJobSpec& spec, std::vector<DropItemResult>& results, const std::atomic<bool>& stop);

// Owned through std::unique_ptr; neither copyable nor movable (the thread holds its address).
class FileDropCopy {
private:
    struct Key {
        explicit Key() = default;
    };

public:
    FileDropCopy(Key key, FileDropJobSpec jobSpec, bool startHeld);
    ~FileDropCopy();
    FileDropCopy(const FileDropCopy&) = delete;
    FileDropCopy& operator=(const FileDropCopy&) = delete;
    FileDropCopy(FileDropCopy&&) = delete;
    FileDropCopy& operator=(FileDropCopy&&) = delete;

    // nullptr when the thread cannot be started (std::system_error is caught HERE and nowhere else). `held`: the worker
    // waits for release() before it copies a byte (the GPU tier's hold).
    [[nodiscard]] static std::unique_ptr<FileDropCopy> start(FileDropJobSpec spec, bool held);

    [[nodiscard]] bool finished() const noexcept;  // acquire load of the publish flag
    void requestStop() noexcept;                   // the worker stops between entries
    void release() noexcept;                       // a held job begins
    void join() noexcept;                          // idempotent
    [[nodiscard]] const FileDropJobSpec& spec() const noexcept { return jobSpec; }
    [[nodiscard]] const std::vector<DropItemResult>& results() const noexcept {
        return resultList;
    }  // after finished()

private:
    void run();

    FileDropJobSpec jobSpec;
    std::vector<DropItemResult> resultList;
    std::atomic<bool> stopFlag{false};
    std::atomic<bool> done{false};
    std::mutex gate;
    std::condition_variable wake;
    bool held = false;  // guarded by `gate`
    std::thread worker;
};

}  // namespace engine::editor
