#include "DevStreamWatch.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <windows.h>
#include <cstdint>
#include <mutex>
#include <set>
#include <thread>
#include "WoW/Source/DevStreamPath.h"

static const DWORD WATCH_BUFFER_SIZE = 64 * 1024;
static const DWORD WATCH_FILTER = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE;

static std::mutex s_lock;
static std::vector<DevStreamChange> s_changes;
static std::set<std::string> s_roots;

static std::string Narrow(const WCHAR* text, DWORD bytes) {
    int32_t length = static_cast<int32_t>(bytes / sizeof(WCHAR));
    int32_t size = WideCharToMultiByte(CP_ACP, 0, text, length, nullptr, 0, nullptr, nullptr);
    std::string out(size, '\0');
    WideCharToMultiByte(CP_ACP, 0, text, length, &out[0], size, nullptr, nullptr);
    return out;
}

static void Push(const std::string& root, const std::string& relative, bool removed) {
    std::lock_guard<std::mutex> guard(s_lock);
    s_changes.push_back({ root, relative, removed });
}

static void Watch(HANDLE folder, std::string root, bool recursive) {
    // DWORD-aligned, as ReadDirectoryChangesW requires.
    std::vector<DWORD> buffer(WATCH_BUFFER_SIZE / sizeof(DWORD));

    for (;;) {
        DWORD bytes = 0;

        if (!ReadDirectoryChangesW(folder, buffer.data(), WATCH_BUFFER_SIZE, recursive, WATCH_FILTER, &bytes, nullptr, nullptr)) {
            break;
        }

        // Zero bytes: more changed than the buffer holds, so the caller has to look at the whole root again.
        if (!bytes) {
            Push(root, "", false);
            continue;
        }

        const uint8_t* cursor = reinterpret_cast<const uint8_t*>(buffer.data());

        for (;;) {
            const FILE_NOTIFY_INFORMATION* info = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(cursor);
            bool removed = info->Action == FILE_ACTION_REMOVED || info->Action == FILE_ACTION_RENAMED_OLD_NAME;
            Push(root, Narrow(info->FileName, info->FileNameLength), removed);

            if (!info->NextEntryOffset) {
                break;
            }

            cursor += info->NextEntryOffset;
        }
    }

    CloseHandle(folder);
    std::lock_guard<std::mutex> guard(s_lock);
    s_roots.erase(DevStreamPathKey(root));
}

bool DevStreamWatchAdd(const std::string& root, bool recursive) {
    {
        std::lock_guard<std::mutex> guard(s_lock);

        if (!s_roots.insert(DevStreamPathKey(root)).second) {
            return true;
        }
    }

    HANDLE folder = CreateFileA(root.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);

    if (folder == INVALID_HANDLE_VALUE) {
        std::lock_guard<std::mutex> guard(s_lock);
        s_roots.erase(DevStreamPathKey(root));
        return false;
    }

    std::thread(Watch, folder, root, recursive).detach();
    return true;
}

void DevStreamWatchTake(std::vector<DevStreamChange>& out) {
    std::lock_guard<std::mutex> guard(s_lock);
    out.insert(out.end(), s_changes.begin(), s_changes.end());
    s_changes.clear();
}

#else

bool DevStreamWatchAdd(const std::string& root, bool recursive) {
    return false;
}

void DevStreamWatchTake(std::vector<DevStreamChange>& out) {
}

#endif
