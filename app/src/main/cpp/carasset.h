// Offline glTF vehicle shared by all instances; GPU uploads occur only at GL init.
#pragma once
#include "glrender.h"
#include <android/asset_manager.h>

class CarAsset {
public:
    bool load(AAssetManager* assets);
    bool ready() const { return program != 0 && !parts.empty(); }
    void draw(const Renderer& renderer, const Mat4& root, Color paint, bool glassPass) const;
private:
    struct Part {
        GLuint vbo = 0;
        GLsizei count = 0;
        GLuint textures[5]{}; // base, ORM, normal, emissive, clearcoat
        float base[4] = {1,1,1,1};
        float metallic = 1, roughness = 1, clearcoat = 0;
        float emissive[3]{};
        float uvScale[2] = {1,1}, uvOffset[2]{};
        float normalScale = 1;
        bool glass = false, tint = false;
    };
    GLuint program = 0;
    std::vector<Part> parts;
    std::vector<GLuint> textures;
    void release();
};
