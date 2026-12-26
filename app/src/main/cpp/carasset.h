// Offline glTF vehicles, aftermarket workshop parts, interactive door/hood/trunk
// animation, procedural high-res lamp/tire/rim/brake textures, anisotropic filtering,
// and static Kenney Racing Kit prop baking; GPU uploads occur only on GL thread.
#pragma once
#include "glrender.h"
#include "carcustom.h"
#include <android/asset_manager.h>
#include <cstdint>
#include <vector>

class CarAsset {
public:
    enum class ModelKind { None, XiaomiSU7, LynkCo08, Ferrari458, TeslaModel3, TeslaModelY, ToyCar };

    bool load(AAssetManager* assets);
    // Lazy-load high-poly vehicle showcase GLB on GL thread when entering workshop.
    bool ensurePreview(AAssetManager* assets, int body);
    // Update anisotropic filtering level on all mipmapped textures when quality tier changes.
    void setAnisotropy(float maxAniso);

    bool ready() const {
        if (program == 0) return false;
        for (int i = 0; i < CarCustom::BODY_COUNT; i++) {
            if (vehicles[i].ready) return true;
        }
        return fallback.ready;
    }
    bool hasModel(int bodyModel) const;
    ModelKind resolvedKind(int bodyModel) const;
    bool isSu7(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::XiaomiSU7; }
    bool isLynk08(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::LynkCo08; }
    bool isFerrari(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::Ferrari458; }
    bool isModel3(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::TeslaModel3; }
    bool isModelY(int bodyModel) const { return resolvedKind(bodyModel) == ModelKind::TeslaModelY; }

    void castShadow(const Renderer& r, const Mat4& root, int model, float spin, float steer,
                    const CarCustom::InteractState* interact = nullptr) const;
    void updatePlateTexture(const uint8_t* rgba, int w, int h);

    // Draw a vehicle with full workshop customization, wheel roll, interactive door/hood/trunk
    // open animations, headlight switch, quality-scaled reflections, optional showroom/mirror mode,
    // and optional part pop-in scales for instant modification feedback.
    void draw(const Renderer& renderer, const Mat4& root, const CarCustom::Config& cfg,
              float wheelSpin, bool showPlate, bool glassPass,
              const CarCustom::InteractState* interact = nullptr,
              bool usePreviewModel = false,
              float reflectQuality = 1.f,
              bool showroomMode = false,
              float mirrorFlip = 1.f,
              float mirrorPlaneY = -100.f,
              float spoilerPopScale = 1.f,
              float wheelPopScale = 1.f,
              float wheelSteer = 0.f, float brake = 0.f,
              float signal = 0.f, bool rain = false) const;

    // Convenience overload for default/AI vehicles (solid paint, stock rims, rolling wheels).
    void draw(const Renderer& renderer, const Mat4& root, int bodyModel, Color paint,
              bool glassPass, float wheelSpin = 0.f, float reflectQuality = 1.f) const;

    // Bake a static self-contained GLB (e.g., Kenney Racing Kit CC0 prop) directly into a MeshBatch.
    static size_t bakeGlbIntoMeshBatch(AAssetManager* assets, const char* assetPath,
                                       const Mat4& xform, MeshBatch& out,
                                       float scaleX = 1.f, float scaleY = 1.f, float scaleZ = 1.f);

private:
    enum class PaintMode { None = 0, GreenMask = 1, ReplaceBase = 2, WheelTint = 3 };
    enum class AlphaStyle { Opaque = 0, Mask = 1, TransmissionGlass = 2, BlendGlass = 3, BlendTexture = 4 };
    enum class PartGroup : uint8_t {
        Body = 0,
        WheelFL, WheelFR, WheelRL, WheelRR,
        DoorFL, DoorFR, DoorRL, DoorRR,
        Hood, Trunk, FactoryWing
    };
    // Shader detail role passed in uDetailFlags.x
    enum class DetailRole : uint8_t {
        General = 0,
        BodyPaint = 1,
        GrilleTrim = 2,
        Rim = 3,
        Tire = 4,
        Lamp = 5,
        Carbon = 6,
        BrakeDisc = 7,
        Caliper = 8,
        ChromeTrim = 9, Indicator = 10, Leather = 11, Suede = 12
    };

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
        bool isTire = false;
        bool isHeadlight = false;
        bool isTaillight = false;
        bool isBrakeDisc = false;
        bool isCaliper = false;
        bool isGrille = false;
        bool useProcLampUV = false;
        AlphaStyle alphaStyle = AlphaStyle::Opaque;
        PaintMode paintMode = PaintMode::None;
        PartGroup group = PartGroup::Body;
        DetailRole detailRole = DetailRole::General;
    };

    struct MeshBundle {
        ModelKind kind = ModelKind::None;
        bool ready = false;
        std::vector<Part> parts;
    };

    struct Uniforms {
        GLint finish = -1, probe = -1;
        GLint hdr = -1;
        GLint vp = -1, root = -1, cam = -1, sun = -1;
        GLint sky = -1, horizon = -1, fogColor = -1, fog = -1;
        GLint paint = -1, paint2 = -1, wrapStyle = -1, wheelTint = -1;
        GLint base = -1, emissive = -1, material = -1;
        GLint uv = -1, normalScale = -1, tint = -1, alphaMode = -1;
        GLint reflectQuality = -1, showroomMode = -1, mirror = -1;
        GLint bodyStyle = -1, detailFlags = -1, driving = -1;
        GLint samplers[5] = { -1, -1, -1, -1, -1 };
    };

    struct LoadProfile {
        const char* assetPath;
        const char* label;
        const char* paintMaterials[2];
        const char* rimMaterials[4];
        const char* tireMaterials[4];
        const char* headlightMaterials[4];
        const char* taillightMaterials[4];
        const char* brakeDiscMaterials[2];
        const char* caliperMaterials[2];
        const char* grilleMaterials[4];
        const char* chromeMaterials[3];
        const char* excludeNode;
        ModelKind kind;
        PaintMode paintMode;
        float targetLength;
        bool flipZ;
    };

    GLuint finish = 0, probes[2]{};
    GLuint program = 0;
    GLuint whiteTex = 0;
    GLuint normalTex = 0;
    GLuint plateTex = 0;
    GLuint plateQuadVbo = 0;
    GLuint plateFrameVbo = 0;
    Uniforms u{};

    // Procedural high-resolution detail textures (generated once on GL init via proctex.h)
    GLuint headBaseTex[CarCustom::BODY_COUNT]{};
    GLuint headEmisTex[CarCustom::BODY_COUNT]{};
    GLuint headNormTex[CarCustom::BODY_COUNT]{};
    GLuint tailBaseTex[CarCustom::BODY_COUNT]{};
    GLuint tailEmisTex[CarCustom::BODY_COUNT]{};
    GLuint tailNormTex[CarCustom::BODY_COUNT]{};
    GLuint tireBaseTex = 0, tireNormTex = 0;
    GLuint rimBaseTex = 0, rimNormTex = 0;
    GLuint brakeBaseTex = 0, brakeNormTex = 0;

    bool anisoSupported = false;
    float hwMaxAniso = 1.f;
    float currentAniso = 4.f;
    std::vector<GLuint> mipmappedTextures;

    MeshBundle vehicles[CarCustom::BODY_COUNT]; // 0 = XiaomiSU7, 1 = LynkCo08, 2 = Ferrari458-race
    static LoadProfile heroProfile(int body, bool preview);
    MeshBundle previews[CarCustom::BODY_COUNT];
    bool previewAttempted[CarCustom::BODY_COUNT]{};
    MeshBundle fallback;                        // ToyCar fallback if all fail
    MeshBundle spoilers[CarCustom::SPOILER_COUNT - 1]; // 0..3 -> styles 1..4
    MeshBundle wheels[CarCustom::WHEEL_COUNT - 1];     // 0 = wheel-rim, 1 = work-emotion
    std::vector<GLuint> ownedTextures;

    GLuint createSolidTexture(unsigned char r, unsigned char g, unsigned char b);
    GLuint uploadRgbaTexture(const uint8_t* rgba, int w, int h, bool repeatS, bool repeatT);
    void initProceduralTextures();
    bool loadVehicleProfile(AAssetManager* assets, const LoadProfile& profile, MeshBundle& out);
    void loadSpoilers(AAssetManager* assets);
    void loadWheelAsset(AAssetManager* assets, const char* assetPath, const char* label,
                        bool swapZToX, const char* skipNode, const char* tintMatName, MeshBundle& out);
    void buildPlateGeometry();
    const MeshBundle* resolveBundle(int bodyModel, bool usePreviewModel) const;
    static PartGroup parsePartGroup(const char* nodeName);
    static int bodyIndexFromKind(ModelKind kind);
    static Mat4 groupMatrix(PartGroup grp, const Mat4& root,
                            const CarCustom::VehicleMounts& mounts,
                            const CarCustom::VehicleInteract& inter,
                            float wheelSpin,
                            const CarCustom::InteractState* interact,
                            float wheelSteer = 0.f);
    void drawPartList(const std::vector<Part>& list, const Mat4& root, int wrapMode,
                      bool hideOriginalRim, bool tintOriginalRim, bool isSpoiler,
                      const CarCustom::VehicleMounts* mounts,
                      const CarCustom::VehicleInteract* inter,
                      float wheelSpin,
                      const CarCustom::InteractState* interact,
                      float wheelSteer = 0.f, bool hideFactoryWing = false) const;
    void drawPlate(const Mat4& root, const CarCustom::VehicleMounts& mounts) const;
    void cacheUniforms();
    void resetState();
};
