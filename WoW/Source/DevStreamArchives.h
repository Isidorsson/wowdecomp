#ifndef WOW_SOURCE_DEVSTREAMARCHIVES_H
#define WOW_SOURCE_DEVSTREAMARCHIVES_H

#include <cstdint>
#include <string>
#include <vector>

// Dev stream only: the client's folder archives (a patch-?.MPQ that is a folder, or any other archive the client opened
// from a folder), found in the client's own archive list so no folder name is fixed here.
struct DevStreamFolder {
    const void* handle;  // the archive record, compared and never read
    int32_t priority;
    int32_t id;
    std::string root;    // absolute, with a trailing backslash
};

std::vector<DevStreamFolder> DevStreamListFolders();

// A folder under the client's base path the client reads loose files from (Interface\ for addons), absolute with a
// trailing backslash, or empty when it does not exist.
std::string DevStreamLooseRoot(const char* folder);

// The folders new patch archives can appear in (Data\ and Data\<locale>\), absolute, with a trailing backslash.
std::vector<std::string> DevStreamPatchDirectories();

// Opens every patch-?.MPQ folder the client would open at start and has not, at the priority its name gives it among
// the open ones. Returns the roots it opened.
std::vector<std::string> DevStreamMountNewPatches();

// Whether an archive ranked above folder serves name, so a change to folder's copy doesn't show.
bool DevStreamShadowed(const DevStreamFolder& folder, const char* name);

#endif
