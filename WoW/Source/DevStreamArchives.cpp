#include "DevStreamArchives.h"

#if defined(WOWDECOMP_DEV_REMOTE)

#include <windows.h>
#include <map>
#include "Engine/Source/BlizzardCore/SFile2-Core.h"
#include "Engine/Source/BlizzardCore/Source/Packages/Mopaq/MPQGlobals.h"
#include "Engine/Source/BlizzardCore/Source/Packages/Mopaq/SFileArchives.h"
#include "Engine/Source/ConsoleBase/ConsoleVar.h"
#include "WoW/Source/DevStreamPath.h"
#include "WoW/Source/WowServices/PatchFiles.h"

// The priority the client gives its base archives (Client.cpp OpenArchives). A patch opened below every open patch
// takes it: equal priorities rank the newer archive first, which puts it above the base archives.
static const int32_t BASE_ARCHIVE_PRIORITY = 63;

// The flags OpenArchives opens patches with.
static const uint32_t PATCH_ARCHIVE_FLAGS = 0xC00;

// Archives opened here stay open for the session, as the client's own do.
static std::vector<SArchive*> s_mounted;

struct OpenArchive {
    int32_t priority;
    int32_t id;
    const void* handle;
    bool folder;
    std::string path;
};

static std::string Absolute(const std::string& path) {
    char buffer[260];
    bool rooted = path.size() > 1 && (path[1] == ':' || (path[0] == '\\' && path[1] == '\\'));

    if (rooted) {
        return path;
    }

    System_SFile::ConvertRelativePathName(path.c_str(), buffer);
    return buffer;
}

// Every folder handed out is absolute with backslashes and one trailing separator, so the watcher's change paths and
// the client paths built from them line up.
static std::string WithSeparator(const std::string& path) {
    std::string out = DevStreamBackslashed(path);

    if (!out.empty() && out.back() != '\\') {
        out += '\\';
    }

    return out;
}

static std::string Key(const std::string& path) {
    return DevStreamPathKey(Absolute(path));
}

// Copied out under the archive lock; paths are made absolute after it, since that takes the Mopaq globals lock.
static std::vector<OpenArchive> ListOpenArchives() {
    std::vector<OpenArchive> archives;
    Blizzard::Lock::ScopedMutex lock(System_MPQGlobals::GetArchiveLock()->m_mutex);

    for (System_SFile::ARCHIVEREC* record : *System_MPQGlobals::GetArchiveList()) {
        if (record->m_externalRefs.m_value <= 0 || record->m_parent) {
            continue;
        }

        bool folder = !record->m_file;
        std::string path = folder ? record->m_directPath : std::string(record->m_name);

        if (!path.empty()) {
            archives.push_back({ record->m_priority, record->m_id, record, folder, path });
        }
    }

    return archives;
}

std::vector<DevStreamFolder> DevStreamListFolders() {
    std::vector<DevStreamFolder> folders;

    for (const OpenArchive& archive : ListOpenArchives()) {
        if (archive.folder) {
            folders.push_back({ archive.handle, archive.priority, archive.id, WithSeparator(Absolute(archive.path)) });
        }
    }

    return folders;
}

static const char* Locale() {
    CVar* locale = CVar::Lookup("locale");
    return locale && locale->m_stringValue.m_str ? locale->m_stringValue.m_str : "enUS";
}

static bool IsDirectory(const std::string& path) {
    DWORD attributes = GetFileAttributesA(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

std::string DevStreamLooseRoot(const char* folder) {
    std::string path = WithSeparator(Absolute(folder));
    return IsDirectory(path) ? path : "";
}

std::vector<std::string> DevStreamPatchDirectories() {
    std::vector<std::string> directories;
    std::string candidates[] = { "Data\\", std::string("Data\\") + Locale() + "\\" };

    for (const std::string& candidate : candidates) {
        std::string path = WithSeparator(Absolute(candidate));

        if (IsDirectory(path)) {
            directories.push_back(path);
        }
    }

    return directories;
}

// A packed archive still being copied in is left for a later look: opening it now would read half a file.
static bool Settled(const std::string& path) {
    if (IsDirectory(path)) {
        return true;
    }

    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }

    CloseHandle(file);
    return true;
}

std::vector<std::string> DevStreamMountNewPatches() {
    std::map<std::string, int32_t> open;

    for (const OpenArchive& archive : ListOpenArchives()) {
        open[Key(archive.path)] = archive.priority;
    }

    // Highest priority first, as OpenArchives walks it from the back.
    PatchFiles patches(Locale(), false);
    std::vector<std::string> mounted;

    for (uint32_t i = 0; i < patches.m_files.Count(); i++) {
        std::string path = patches.m_files[i];

        if (open.count(Key(path)) || !Settled(path)) {
            continue;
        }

        int32_t priority = BASE_ARCHIVE_PRIORITY;

        for (uint32_t j = i + 1; j < patches.m_files.Count(); j++) {
            auto below = open.find(Key(patches.m_files[j]));

            if (below != open.end()) {
                priority = below->second;
                break;
            }
        }

        SArchive* handle = nullptr;

        if (SFile::OpenArchive(path.c_str(), priority, PATCH_ARCHIVE_FLAGS, &handle) && handle) {
            s_mounted.push_back(handle);
            open[Key(path)] = priority;
            mounted.push_back(IsDirectory(path) ? WithSeparator(Absolute(path)) : Absolute(path));
        }
    }

    return mounted;
}

bool DevStreamShadowed(const DevStreamFolder& folder, const char* name) {
    System_SFile::ARCHIVEREC* found = nullptr;

    if (!Blizzard::Mopaq::SFileFileExists(nullptr, name, 0, &found) || !found || found == folder.handle) {
        return false;
    }

    return found->m_priority > folder.priority || (found->m_priority == folder.priority && found->m_id > folder.id);
}

#else

std::vector<DevStreamFolder> DevStreamListFolders() {
    return {};
}

std::string DevStreamLooseRoot(const char* folder) {
    return "";
}

std::vector<std::string> DevStreamPatchDirectories() {
    return {};
}

std::vector<std::string> DevStreamMountNewPatches() {
    return {};
}

bool DevStreamShadowed(const DevStreamFolder& folder, const char* name) {
    return false;
}

#endif
