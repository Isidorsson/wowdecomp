#include "WoW/Source/Glue/SavedLoginList.h"

#include <cctype>

static const char ENTRY_SEPARATOR = '|';
static const char FIELD_SEPARATOR = ':';

static std::string ToHex(const std::string& text) {
    static const char digits[] = "0123456789ABCDEF";
    std::string hex;
    hex.reserve(text.size() * 2);
    for (unsigned char c : text) {
        hex += digits[c >> 4];
        hex += digits[c & 0xF];
    }
    return hex;
}

static int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// false when hex is not an even run of hex digits
static bool FromHex(const std::string& hex, std::string& text) {
    if (hex.size() % 2) {
        return false;
    }
    text.clear();
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int high = HexValue(hex[i]);
        int low = HexValue(hex[i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        text += static_cast<char>((high << 4) | low);
    }
    return true;
}

static bool DecodeEntry(const std::string& piece, SavedLogin& entry) {
    std::size_t colon = piece.find(FIELD_SEPARATOR);
    if (colon == std::string::npos || colon == 0) {
        return false;
    }
    return FromHex(piece.substr(0, colon), entry.name) && FromHex(piece.substr(colon + 1), entry.password) && !entry.name.empty();
}

std::string NormalizeLoginName(const std::string& name) {
    std::string upper = name;
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return upper;
}

SavedLoginList DecodeSavedLogins(const char* value) {
    SavedLoginList list;
    if (!value) {
        return list;
    }

    std::string text = value;
    std::size_t start = 0;
    while (start <= text.size()) {
        std::size_t end = text.find(ENTRY_SEPARATOR, start);
        if (end == std::string::npos) {
            end = text.size();
        }
        SavedLogin entry;
        if (DecodeEntry(text.substr(start, end - start), entry)) {
            list.push_back(entry);
        }
        start = end + 1;
    }
    return list;
}

std::string EncodeSavedLogins(const SavedLoginList& list) {
    std::string value;
    for (const SavedLogin& entry : list) {
        if (!value.empty()) {
            value += ENTRY_SEPARATOR;
        }
        value += ToHex(entry.name) + FIELD_SEPARATOR + ToHex(entry.password);
    }
    return value;
}

SavedLoginList ForgetLogin(const SavedLoginList& list, const std::string& name) {
    std::string key = NormalizeLoginName(name);
    SavedLoginList kept;
    for (const SavedLogin& entry : list) {
        if (entry.name != key) {
            kept.push_back(entry);
        }
    }
    return kept;
}

SavedLoginList RememberLogin(const SavedLoginList& list, const std::string& name, const std::string& password) {
    std::string key = NormalizeLoginName(name);
    if (key.empty()) {
        return list;
    }

    SavedLoginList updated = ForgetLogin(list, key);
    updated.insert(updated.begin(), SavedLogin { key, password });
    while (updated.size() > 1 && EncodeSavedLogins(updated).size() > SAVED_LOGINS_MAX_VALUE) {
        updated.pop_back();
    }
    return updated;
}

const SavedLogin* FindLogin(const SavedLoginList& list, const std::string& name) {
    std::string key = NormalizeLoginName(name);
    for (const SavedLogin& entry : list) {
        if (entry.name == key) {
            return &entry;
        }
    }
    return nullptr;
}
