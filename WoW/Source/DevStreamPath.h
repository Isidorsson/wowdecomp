#ifndef WOW_SOURCE_DEVSTREAMPATH_H
#define WOW_SOURCE_DEVSTREAMPATH_H

#include <string>

// Dev stream only: the path spellings its pieces compare. Client paths are case-insensitive and take either slash.

inline std::string DevStreamLower(const std::string& text) {
    std::string out = text;

    for (char& c : out) {
        c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }

    return out;
}

inline std::string DevStreamBackslashed(std::string path) {
    for (char& c : path) {
        c = c == '/' ? '\\' : c;
    }

    return path;
}

// Lowercase, backslashes, no trailing separator: two spellings of one folder give the same key.
inline std::string DevStreamPathKey(const std::string& path) {
    std::string key = DevStreamLower(DevStreamBackslashed(path));

    while (!key.empty() && key.back() == '\\') {
        key.pop_back();
    }

    return key;
}

// The lowercase extension after the last dot of the file name, or empty.
inline std::string DevStreamExtension(const std::string& name) {
    size_t dot = name.rfind('.');
    size_t slash = name.find_last_of("\\/");
    return dot == std::string::npos || (slash != std::string::npos && dot < slash) ? "" : DevStreamLower(name.substr(dot + 1));
}

#endif
