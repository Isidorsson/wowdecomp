#include "Engine/Source/Gx/GxBuiltInShaders.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <unordered_map>

namespace {

std::string Key(const char* fileName) {
    std::string key = fileName ? fileName : "";
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
        return c == '/' ? '\\' : static_cast<char>(std::tolower(c));
    });
    return key;
}

std::unordered_map<std::string, GxShaderCodeFor>& Registry() {
    static std::unordered_map<std::string, GxShaderCodeFor> s_registry;
    return s_registry;
}

}

void GxRegisterBuiltInShader(const char* fileName, GxShaderCodeFor codeFor) {
    Registry()[Key(fileName)] = codeFor;
}

GxShaderCodeFor GxFindBuiltInShader(const char* fileName) {
    auto it = Registry().find(Key(fileName));
    return it == Registry().end() ? nullptr : it->second;
}
