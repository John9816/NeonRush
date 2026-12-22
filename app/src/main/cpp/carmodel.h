// Realistic sports-car mesh builder.
// Right-handed, +Z is forward, Y is up, X is left/right; units are metres.
//
// The body is a smooth loft: 17 key cross-sections are interpolated with a
// Catmull-Rom spline to ~45 sections, and each 16-point ring is shaded with
// smooth vertex normals so the shell reads as a curved painted surface rather
// than a faceted box. Glass, trim, wheels, wing, mirrors and lights are added
// as separate parts.
#pragma once
#include "glrender.h"

static const int KEY_SECTIONS = 17;
static const int PROFILE_PTS = 16;
static const int LOFTS = 44;          // interpolated sections

struct CarDims {
    float halfW, roofH, beltH, sillH, noseDrop, tailDrop, wheelR, axleF, axleR;
};
static inline CarDims carDims(int style) {
    if (style == 1) return { 1.00f, 1.10f, 0.76f, 0.14f, 0.10f, 0.02f, 0.355f, 1.46f, -1.42f };
    return { 0.97f, 1.28f, 0.82f, 0.16f, 0.16f, 0.05f, 0.340f, 1.40f, -1.40f };
}

// Key section table: {z, widthFactor, roofFactor, beltFactor, shoulderFactor}
static const float KEY[KEY_SECTIONS][5] = {
    { -2.32f, 0.66f, 0.02f, 0.05f, 0.80f },  // 0  rear bumper face
    { -2.26f, 0.86f, 0.22f, 0.28f, 0.90f },  // 1
    { -2.14f, 0.95f, 0.42f, 0.48f, 0.95f },  // 2  tail
    { -1.96f, 1.00f, 0.60f, 0.66f, 1.00f },  // 3  deck lid
    { -1.72f, 1.00f, 0.78f, 0.82f, 1.00f },  // 4  rear screen base
    { -1.42f, 1.00f, 0.94f, 0.92f, 1.00f },  // 5  roof rear
    { -1.02f, 1.00f, 1.00f, 0.96f, 1.00f },  // 6  roof
    { -0.58f, 1.00f, 1.00f, 0.97f, 1.00f },  // 7  roof
    { -0.18f, 1.00f, 0.97f, 0.97f, 1.00f },  // 8  roof front
    { 0.14f, 1.00f, 0.88f, 0.96f, 1.00f },   // 9  screen mid
    { 0.42f, 1.00f, 0.72f, 0.95f, 1.00f },   // 10 cowl / windscreen base
    { 0.82f, 1.00f, 0.66f, 0.94f, 1.00f },   // 11 hood
    { 1.22f, 0.99f, 0.62f, 0.92f, 0.99f },   // 12 hood
    { 1.62f, 0.97f, 0.57f, 0.88f, 0.97f },   // 13 hood front
    { 1.94f, 0.93f, 0.50f, 0.80f, 0.93f },   // 14 nose top
    { 2.14f, 0.87f, 0.40f, 0.66f, 0.88f },   // 15 nose
    { 2.26f, 0.78f, 0.28f, 0.46f, 0.80f },   // 16 bumper
};
// The last four key sections collapse the nose to a point; appended here so the
// table above stays readable (indices 16..20).
static const float KEY_NOSE[4][5] = {
    { 2.32f, 0.64f, 0.16f, 0.24f, 0.68f },   // 17 bumper face
    { 2.30f, 0.48f, 0.07f, 0.10f, 0.52f },   // 18 lower lip
    { 2.24f, 0.30f, 0.03f, 0.04f, 0.34f },   // 19 chin
    { 2.18f, 0.00f, 0.00f, 0.00f, 0.00f },   // 20 chin centre
};
static const int KEY_ALL = KEY_SECTIONS + 4;

static inline void keyAt(int i, float out[5]) {
    if (i < KEY_SECTIONS) { for (int k = 0; k < 5; k++) out[k] = KEY[i][k]; }
    else { for (int k = 0; k < 5; k++) out[k] = KEY_NOSE[i - KEY_SECTIONS][k]; }
}

static inline float cr(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 + (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}

// Sample the interpolated section parameters at u in [0, KEY_ALL-1).
static inline void sampleKey(float u, float out[5]) {
    int i = int(u); if (i > KEY_ALL - 2) i = KEY_ALL - 2;
    float t = u - float(i);
    float a[5], b[5], c[5], d[5];
    keyAt(i == 0 ? 0 : i - 1, a);
    keyAt(i, b);
    keyAt(i + 1, c);
    keyAt(i + 2 <= KEY_ALL - 1 ? i + 2 : KEY_ALL - 1, d);
    for (int k = 0; k < 5; k++) out[k] = cr(a[k], b[k], c[k], d[k], t);
}

// Build the closed 16-point ring of a section from its parameters.
static inline void ringFromKey(const float key[5], const CarDims& d, float out[PROFILE_PTS][2]) {
    float z = key[0], wf = key[1], rf = key[2], bf = key[3], sf = key[4];
    float w = d.halfW * wf;
    float drop = z > 0 ? d.noseDrop * smoothstepf(1.5f, 2.32f, z) : d.tailDrop * smoothstepf(-1.5f, -2.32f, z);
    float sill = d.sillH + drop;
    float belt = lerpf(sill + 0.26f, d.beltH, bf);
    float roof = lerpf(belt, d.roofH, rf);
    if (rf < 0.06f) roof = belt;
    float shoulder = w * sf;
    out[0][0] = 0.00f;            out[0][1] = sill;
    out[1][0] = w * 0.74f;        out[1][1] = sill;
    out[2][0] = w * 0.95f;        out[2][1] = sill + 0.055f;
    out[3][0] = w * 1.00f;        out[3][1] = sill + 0.20f;
    out[4][0] = w * 1.00f;        out[4][1] = lerpf(sill + 0.30f, belt, 0.60f);
    out[5][0] = shoulder;         out[5][1] = belt;
    out[6][0] = w * 0.84f;        out[6][1] = belt + (roof - belt) * 0.18f;
    out[7][0] = w * 0.70f;        out[7][1] = lerpf(belt, roof, 0.50f);
    out[8][0] = w * 0.585f;       out[8][1] = roof - 0.045f;
    out[9][0] = w * 0.44f;        out[9][1] = roof - 0.008f;
    out[10][0] = w * 0.25f;       out[10][1] = roof;
    out[11][0] = 0.00f;           out[11][1] = roof + 0.008f;
    out[12][0] = -out[9][0];      out[12][1] = out[9][1];
    out[13][0] = -out[7][0];      out[13][1] = out[7][1];
    out[14][0] = -out[4][0];      out[14][1] = out[4][1];
    out[15][0] = -out[1][0];      out[15][1] = out[1][1];
}

enum CarRegion { RG_PAINT, RG_GLASS, RG_TRIM, RG_UNDER };

// Material for loft quad (profile edge i..i+1, between loft rings a..a+1).
// `u` is the interpolated key-space position, used to find the cabin.
static inline CarRegion carRegion(int i, float u) {
    if (i == 0 || i == 14 || i == 15) return RG_UNDER;
    if (i <= 2) return RG_TRIM;                       // sills
    // cabin glass: side windows between the A and C pillars
    if (u >= 4.6f && u <= 10.0f && i >= 6 && i <= 8) return RG_GLASS;
    // windscreen (key 9..10) and rear screen (key 4..5)
    if (i == 7 && ((u >= 8.8f && u <= 10.2f) || (u >= 3.9f && u <= 5.1f))) return RG_GLASS;
    if (i == 8 && ((u >= 9.2f && u <= 10.1f) || (u >= 4.0f && u <= 5.0f))) return RG_GLASS;
    return RG_PAINT;
}

// Build one car into `mb`. `root` places the car (translation + yaw + roll).
static inline void buildCarMesh(MeshBatch& mb, const Mat4& root, Color paint, Color accent, int style, bool headlights) {
    CarDims d = carDims(style);

    // --- interpolate the loft rings ---
    static const int N = LOFTS + 1;
    float ring[N][PROFILE_PTS][2];
    float uOf[N];
    for (int s = 0; s < N; s++) {
        float u = float(s) / LOFTS * float(KEY_ALL - 1);
        uOf[s] = u;
        float key[5];
        sampleKey(u, key);
        ringFromKey(key, d, ring[s]);
    }

    Color cGlass = col(0x0E1720);
    Color cTrim = col(0x131519);
    Color cUnder = col(0x0A0B0D);
    Color cPaint = paint;
    Color cAccent = accent;

    // world-space body centre for outward-normal checks
    const float bcx = root.m[12], bcy = root.m[13] + d.beltH * 0.42f, bcz = root.m[14];
    auto toWorld = [&](const float lx, const float ly, const float lz, float* o) {
        o[0] = root.m[0] * lx + root.m[4] * ly + root.m[8] * lz + root.m[12];
        o[1] = root.m[1] * lx + root.m[5] * ly + root.m[9] * lz + root.m[13];
        o[2] = root.m[2] * lx + root.m[6] * ly + root.m[10] * lz + root.m[14];
    };

    // --- body loft with smooth normals ---
    for (int s = 0; s < N - 1; s++) {
        float z0 = ring[s][0][1] * 0.f + uOf[s] * 0.f; // (z comes from the ring points)
        (void)z0;
        for (int i = 0; i < PROFILE_PTS - 1; i++) {
            float a[3] = { ring[s][i][0], ring[s][i][1], ring[s][PROFILE_PTS - 1][0] };
            // z of ring s: recover from the key (same for all points in the ring)
            float keyA[5]; sampleKey(uOf[s], keyA);
            float keyB[5]; sampleKey(uOf[s + 1], keyB);
            a[2] = keyA[0];
            float b[3] = { ring[s + 1][i][0], ring[s + 1][i][1], keyB[0] };
            float c[3] = { ring[s + 1][i + 1][0], ring[s + 1][i + 1][1], keyB[0] };
            float e[3] = { ring[s][i + 1][0], ring[s][i + 1][1], keyA[0] };

            CarRegion rg = carRegion(i, uOf[s]);
            Color cc = rg == RG_GLASS ? cGlass : (rg == RG_TRIM ? cTrim : (rg == RG_UNDER ? cUnder : cPaint));

            // world-space positions
            float A[3], B[3], C[3], E[3];
            toWorld(a[0], a[1], a[2], A);
            toWorld(b[0], b[1], b[2], B);
            toWorld(c[0], c[1], c[2], C);
            toWorld(e[0], e[1], e[2], E);
            // geometric normal (for the smooth shading we blend with neighbours)
            float ux = B[0] - A[0], uy = B[1] - A[1], uz = B[2] - A[2];
            float vx = E[0] - A[0], vy = E[1] - A[1], vz = E[2] - A[2];
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
            float l = sqrtf(nx * nx + ny * ny + nz * nz); if (l < 1e-7f) l = 1.f;
            nx /= l; ny /= l; nz /= l;
            // make it point away from the body centre
            float mx = (A[0] + B[0] + C[0] + E[0]) * 0.25f - bcx;
            float my = (A[1] + B[1] + C[1] + E[1]) * 0.25f - bcy;
            float mz = (A[2] + B[2] + C[2] + E[2]) * 0.25f - bcz;
            if (nx * mx + ny * my + nz * mz < 0.f) { nx = -nx; ny = -ny; nz = -nz; }

            // approximate smooth vertex normals: bend the flat normal toward the
            // "up/out" direction for the roof and toward horizontal for the sides
            float upness = clampf((ring[s][i][1] - (d.sillH + 0.15f)) / (d.roofH - d.sillH), 0.f, 1.f);
            float vn[4][3];
            const float* P[4] = { A, B, C, E };
            for (int k = 0; k < 4; k++) {
                float dx = P[k][0] - bcx, dy = P[k][1] - bcy, dz = P[k][2] - bcz;
                float dl = sqrtf(dx * dx + dy * dy + dz * dz) + 1e-6f;
                dx /= dl; dy /= dl; dz /= dl;
                // blend the face normal with the radial direction: gives a rounded look
                float bx2 = nx * 0.55f + dx * 0.45f;
                float by2 = ny * 0.55f + dy * 0.45f;
                float bz2 = nz * 0.55f + dz * 0.45f;
                float bl = sqrtf(bx2 * bx2 + by2 * by2 + bz2 * bz2) + 1e-6f;
                vn[k][0] = bx2 / bl; vn[k][1] = by2 / bl; vn[k][2] = bz2 / bl;
            }
            (void)upness;
            mb.quadN(A, vn[0], B, vn[1], C, vn[2], E, vn[3], cc);
        }
    }

    // --- roof panel (caps the top centre line) ---
    for (int s = 10; s < N - 6; s++) {
        float keyA[5]; sampleKey(uOf[s], keyA);
        float keyB[5]; sampleKey(uOf[s + 1], keyB);
        if (keyA[2] < 0.9f) continue; // only where the roof exists
        float r0 = ring[s][11][1], r1 = ring[s + 1][11][1];
        float w0 = ring[s][9][0], w1 = ring[s + 1][9][0];
        float A[3] = { -w0, r0 - 0.004f, keyA[0] }, B[3] = { w0, r0 - 0.004f, keyA[0] };
        float C[3] = { w1, r1 - 0.004f, keyB[0] }, D[3] = { -w1, r1 - 0.004f, keyB[0] };
        float nrm[3] = { 0.f, 1.f, 0.f };
        mb.quadN(A, nrm, B, nrm, C, nrm, D, nrm, cPaint);
    }

    // --- wheels ---
    const float wheelR = d.wheelR, wheelW = 0.27f;
    const float axleX = d.halfW - 0.10f;
    const float axleY = wheelR;
    const float frontZ = d.axleF, rearZ = d.axleR;
    const int seg = 16;
    for (int side = -1; side <= 1; side += 2) {
        for (int w = 0; w < 2; w++) {
            float zc = w == 0 ? frontZ : rearZ;
            float cx = side * axleX;
            Color rim = col(0x8E97A3), tyre = col(0x0F1013), hub = col(0xBFC6CF);
            for (int i = 0; i < seg; i++) {
                float a0 = 2.f * PI_F * i / seg, a1 = 2.f * PI_F * (i + 1) / seg;
                float x0 = cx - wheelW * 0.5f, x1 = cx + wheelW * 0.5f;
                float y0 = axleY + sinf(a0) * wheelR, z0 = zc + cosf(a0) * wheelR;
                float y1 = axleY + sinf(a1) * wheelR, z1 = zc + cosf(a1) * wheelR;
                // tread with outward radial normals for a rounded tyre
                float n0[3] = { 0.f, sinf(a0), cosf(a0) }, n1[3] = { 0.f, sinf(a1), cosf(a1) };
                float A[3] = { x0, y0, z0 }, B[3] = { x1, y0, z0 }, C[3] = { x1, y1, z1 }, D[3] = { x0, y1, z1 };
                mb.quadN(A, n0, B, n0, C, n1, D, n1, tyre);
                float ox = side > 0 ? x1 : x0;
                float n[3] = { float(side), 0, 0 };
                mb.tri(ox, axleY, zc, ox, y0, z0, ox, y1, z1, n[0], n[1], n[2], i % 2 ? rim : hub);
            }
        }
    }

    // --- rear wing ---
    {
        float wy = d.roofH * 0.70f, wz = -2.06f;
        Mat4 wxf = Mat4::mul(root, Mat4::translate(0.f, wy, wz));
        mb.box(wxf, -0.86f, 0.f, -0.16f, 0.86f, 0.04f, 0.14f, cAccent);
        mb.box(wxf, -0.84f, -0.05f, -0.02f, 0.84f, 0.0f, 0.04f, cTrim);
        mb.box(wxf, -0.92f, -0.12f, -0.17f, -0.86f, 0.10f, 0.15f, cTrim);
        mb.box(wxf, 0.86f, -0.12f, -0.17f, 0.92f, 0.10f, 0.15f, cTrim);
        for (int side = -1; side <= 1; side += 2) {
            Mat4 sxf = Mat4::mul(root, Mat4::translate(side * 0.42f, wy - 0.14f, wz + 0.04f));
            mb.box(sxf, -0.03f, 0.f, -0.06f, 0.03f, 0.15f, 0.06f, cTrim);
        }
    }

    // --- side mirrors ---
    for (int side = -1; side <= 1; side += 2) {
        Mat4 mxf = Mat4::mul(root, Mat4::translate(side * (d.halfW + 0.06f), d.beltH + 0.05f, 0.72f));
        mb.box(mxf, -0.06f, -0.035f, -0.05f, 0.06f, 0.05f, 0.06f, cPaint);
    }

    // --- front splitter / rear diffuser ---
    {
        Mat4 fxf = Mat4::mul(root, Mat4::translate(0.f, 0.07f, 2.26f));
        mb.box(fxf, -0.84f, 0.f, -0.12f, 0.84f, 0.03f, 0.06f, cTrim);
        Mat4 rxf = Mat4::mul(root, Mat4::translate(0.f, 0.12f, -2.26f));
        mb.box(rxf, -0.80f, 0.f, -0.05f, 0.80f, 0.04f, 0.10f, cTrim);
    }

    // --- lights ---
    {
        Color cHead = colEmissive(0xFFF5DC), cTail = colEmissive(0xE01828);
        for (int side = -1; side <= 1; side += 2) {
            Mat4 hxf = Mat4::mul(root, Mat4::translate(side * (d.halfW * 0.58f), d.beltH * 0.74f, 2.20f));
            mb.box(hxf, -0.20f, -0.05f, -0.05f, 0.20f, 0.05f, 0.05f, headlights ? cHead : col(0xE8EEF5));
            Mat4 txf = Mat4::mul(root, Mat4::translate(side * (d.halfW * 0.60f), d.beltH * 0.84f, -2.30f));
            mb.box(txf, -0.22f, -0.045f, -0.04f, 0.22f, 0.045f, 0.04f, cTail);
        }
        Mat4 bxf = Mat4::mul(root, Mat4::translate(0.f, d.beltH * 0.84f, -2.295f));
        mb.box(bxf, -d.halfW * 0.44f, -0.018f, -0.03f, d.halfW * 0.44f, 0.018f, 0.03f, cTail);
    }
}
