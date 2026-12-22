// Offline glTF vehicles & aftermarket workshop parts shared across instances;
// GPU uploads occur only on the GL thread.
#pragma once
#include "glrender.h"
#include "carcustom.h"
#include <android/asset_manager.h>
#include <cstdint>
#include <vector>

class CarAsset {
public:
    enum class ModelKind { None, XiaomiSU7, LynkCo08, ToyCar };

    bool load(AAssetManager* assets);
    bool ready() const { return program != 0 && (vehicles[0].ready || vehicles[1].ready || fallback.ready); }
    bool hasModel(int bodyModel) const;
    ModelKind resolvedKind(int bodyModel) const;
    bool isSu7(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::XiaomiSU7; }
    bool isLynk08(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::LynkCo08; }

    void updatePlateTexture(const uint8_t* rgba, int w, int h);

    // Draw a vehicle with full workshop customization (paint, wrap, spoiler, rims, plate).
    void draw(const Renderer& renderer, const Mat4& root, const CarCustom::Config& cfg,
              float wheelSpin, bool showPlate, bool glassPass) const;

    // Convenience overload for default/AI vehicles (solid paint, stock rims, no spoiler/plate).
    void draw(const Renderer& renderer, const Mat4& root, int bodyModel, Color paint, bool glassPass) const;

private:
    enum class PaintMode { None = 0, GreenMask = 1, ReplaceBase = 2, WheelTint = 3 };
    enum class AlphaStyle { Opaque = 0, Mask = 1, TransmissionGlass = 2, BlendGlass = 3, BlendTexture = 4 };

    struct Part {
        GLuint vbo = 0;
        GLsizei count = 0;
        GLuint textures[5]{}; // base, ORM, normal, emissive, clearcoat
        float base[4] = { 1.f, 1.f, 1.f, 1.f };
        float metallic = 1.f, roughness = 1.f, clearcoat = 0.f;
        float emissive[3]{};
        float uvScale[2] = { 1.f, 1.f }, uvOffset[2]{};
        float normalScale = 1.f;
        float alphaCutoff = 0.5f;
        float center[3]{}; // local-space AABB center for far-to-near transparent sorting
        bool hasAO = false;
        bool transparent = false;
        bool isRim = false;
        AlphaStyle alphaStyle = AlphaStyle::Opaque;
        PaintMode paintMode = PaintMode::None;
    };

    struct MeshBundle {
        ModelKind kind = ModelKind::None;
        bool ready = false;
        std::vector<Part> parts;
    };

    struct Uniforms {
        GLint vp = -1, root = -1, cam = -1, sun = -1;
        GLint sky = -1, horizon = -1, fogColor = -1, fog = -1;
        GLint paint = -1, paint2 = -1, wrapStyle = -1, wheelTint = -1;
        GLint base = -1, emissive = -1, material = -1;
        GLint uv = -1, normalScale = -1, tint = -1, alphaMode = -1;
        GLint samplers[5] = { -1, -1, -1, -1, -1 };
    };

    struct LoadProfile {
        const char* assetPath;
        const char* label;
        const char* paintMaterial;
        const char* rimMaterial;
        const char* excludeNode;
        ModelKind kind;
        PaintMode paintMode;
        float targetLength;
        bool flipZ;
    };

    GLuint program = 0;
    GLuint whiteTex = 0;
    GLuint normalTex = 0;
    GLuint plateTex = 0;
    GLuint plateQuadVbo = 0;
    GLuint plateFrameVbo = 0;
    Uniforms u{};

    MeshBundle vehicles[CarCustom::BODY_COUNT]; // 0 = XiaomiSU7, 1 = LynkCo08
    MeshBundle fallback;                        // ToyCar fallback if both fail
    MeshBundle spoilers[CarCustom::SPOILER_COUNT - 1]; // 0..3 -> styles 1..4
    MeshBundle wheels[CarCustom::WHEEL_COUNT - 1];     // 0 = wheel-rim, 1 = work-emotion
    std::vector<GLuint> ownedTextures;

    GLuint createSolidTexture(unsigned char r, unsigned char g, unsigned char b);
    bool loadVehicleProfile(AAssetManager* assets, const LoadProfile& profile, MeshBundle& out);
    void loadSpoilers(AAssetManager* assets);
    void loadWheelAsset(AAssetManager* assets, const char* assetPath, const char* label,
                        bool swapZToX, const char* skipNode, const char* tintMatName, MeshBundle& out);
    void buildPlateGeometry();
    const MeshBundle* resolveBundle(int bodyModel) const;
    void drawPartList(const std::vector<Part>& list, const Mat4& root, int wrapMode,
                      bool hideOriginalRim, bool tintOriginalRim, bool isSpoiler) const;
    void drawPlate(const Mat4& root, const CarCustom::VehicleMounts& mounts) const;
    void cacheUniforms();
    void resetState();
};
