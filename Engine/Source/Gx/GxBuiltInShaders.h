#ifndef ENGINE_SOURCE_GX_GXBUILTINSHADERS_H
#define ENGINE_SOURCE_GX_GXBUILTINSHADERS_H

#include <cstdint>

// Not in the original: shader programs compiled into the client, found by the shader loader (CGxDevice::IShaderLoad)
// before the archives, under the file name a .bls of theirs would have ("Shaders\\Pixel\\ps_3_0\\Name.bls"). Each
// permutation's bytecode comes from the registered function; a permutation without code stays unloaded.

struct GxShaderCode {
    const uint8_t* data = nullptr;
    uint32_t size = 0;
};

using GxShaderCodeFor = GxShaderCode (*)(uint32_t permutation);

// The file name is matched case-insensitively. Registering a name again replaces it. Main thread.
void GxRegisterBuiltInShader(const char* fileName, GxShaderCodeFor codeFor);

// The registered function for a file name, or null.
GxShaderCodeFor GxFindBuiltInShader(const char* fileName);

#endif
