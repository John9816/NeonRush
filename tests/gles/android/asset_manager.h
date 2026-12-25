#pragma once
#include <cstdio>
#include <string>
struct AAssetManager {};
using AAsset = FILE;
constexpr int AASSET_MODE_BUFFER = 3;
inline FILE* AAssetManager_open(AAssetManager*, const char* path, int) {
    return fopen((std::string("app/src/main/assets/") + path).c_str(), "rb");
}
inline long AAsset_getLength(FILE* f) {
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    return n;
}
inline int AAsset_read(FILE* f, void* p, size_t size) { return int(fread(p, 1, size, f)); }
inline void AAsset_close(FILE* f) { fclose(f); }
