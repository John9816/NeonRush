#pragma once

#include "trackdata.h"
#include <algorithm>
#include <cmath>

struct SplinePt { float x, y, z; float tx, tz; float nx, nz; float dist; float curvature; float width; };

struct Track {
    const TrackDef* def = nullptr;
    std::vector<SplinePt> pts;   // dense centreline (closed loop)
    float length = 0.f;
    float minX = 0, maxX = 0, minZ = 0, maxZ = 0;

    static float interpolate(float a, float b, float t) { return a + (b - a) * t; }

    static float catmull(float p0, float p1, float p2, float p3, float t) {
        float t2 = t * t, t3 = t2 * t;
        return 0.5f * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3);
    }

    void build(const TrackDef& d) {
        def = &d;
        pts.clear();
        int n = int(d.ctrl.size());
        const int SUB = 26;
        // sample spline
        std::vector<SplinePt> raw;
        for (int i = 0; i < n; i++) {
            auto p0 = d.ctrl[(i - 1 + n) % n], p1 = d.ctrl[i], p2 = d.ctrl[(i + 1) % n], p3 = d.ctrl[(i + 2) % n];
            for (int k = 0; k < SUB; k++) {
                float t = float(k) / SUB;
                SplinePt s{};
                s.x = catmull(p0.first, p1.first, p2.first, p3.first, t);
                s.z = catmull(p0.second, p1.second, p2.second, p3.second, t);
                raw.push_back(s);
            }
        }
        int m = int(raw.size());
        // arc length + tangents
        float total = 0;
        for (int i = 0; i < m; i++) {
            SplinePt& a = raw[i];
            SplinePt& b = raw[(i + 1) % m];
            float dx = b.x - a.x, dz = b.z - a.z;
            float l = sqrtf(dx * dx + dz * dz);
            a.tx = dx / (l + 1e-6f); a.tz = dz / (l + 1e-6f);
            a.nx = -a.tz; a.nz = a.tx; // left normal
            a.dist = total;
            a.width = d.halfWidth;
            total += l;
        }
        length = total;
        // curvature (signed) from heading change
        for (int i = 0; i < m; i++) {
            SplinePt& b = raw[i];
            SplinePt& c = raw[(i + 1) % m];
            float h0 = atan2f(b.tx, b.tz), h1 = atan2f(c.tx, c.tz);
            float dh = h1 - h0;
            while (dh > 3.14159265358979f) dh -= 2 * 3.14159265358979f;
            while (dh < -3.14159265358979f) dh += 2 * 3.14159265358979f;
            float seg = sqrtf((c.x - b.x) * (c.x - b.x) + (c.z - b.z) * (c.z - b.z)) + 1e-4f;
            b.curvature = dh / seg;
        }
        // smooth curvature a little
        for (int pass = 0; pass < 3; pass++) {
            std::vector<float> tmp(m);
            for (int i = 0; i < m; i++) tmp[i] = (raw[(i - 1 + m) % m].curvature + raw[i].curvature * 2.f + raw[(i + 1) % m].curvature) * 0.25f;
            for (int i = 0; i < m; i++) raw[i].curvature = tmp[i];
        }
        pts = raw;
        minX = maxX = pts[0].x; minZ = maxZ = pts[0].z;
        for (auto& p : pts) { minX = std::min(minX, p.x); maxX = std::max(maxX, p.x); minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z); }
    }

    int count() const { return int(pts.size()); }
    float ds() const { return length / float(pts.size()); }

    // wrap arc-length distance
    float wrap(float s) const { while (s < 0) s += length; while (s >= length) s -= length; return s; }
    float sDelta(float from, float to) const {
        float d = to - from;
        while (d > length * 0.5f) d -= length;
        while (d < -length * 0.5f) d += length;
        return d;
    }

    int segmentAt(float wrappedS) const {
        auto end = std::upper_bound(pts.begin(), pts.end(), wrappedS,
                [](float value, const SplinePt& p) { return value < p.dist; });
        return int(end - pts.begin()) - 1;
    }

    // sample interpolated point at arc-length s
    SplinePt sample(float s) const {
        s = wrap(s);
        int i0 = segmentAt(s);
        int i1 = (i0 + 1) % count();
        float end = i1 == 0 ? length : pts[i1].dist;
        float t = (s - pts[i0].dist) / (end - pts[i0].dist);
        const SplinePt& a = pts[i0];
        const SplinePt& b = pts[i1];
        SplinePt r{};
        r.x = interpolate(a.x, b.x, t); r.z = interpolate(a.z, b.z, t);
        r.tx = interpolate(a.tx, b.tx, t); r.tz = interpolate(a.tz, b.tz, t);
        float tl = sqrtf(r.tx * r.tx + r.tz * r.tz); r.tx /= tl; r.tz /= tl;
        r.nx = -r.tz; r.nz = r.tx;
        r.curvature = interpolate(a.curvature, b.curvature, t);
        r.dist = s;
        r.width = a.width;
        return r;
    }

    // closest centreline point to a world position; returns index & lateral offset
    void project(float x, float z, int hintIdx, float& outS, float& outLat, int& outIdx) const {
        int n = count();
        int best = hintIdx;
        float bestD = 1e30f;
        // search a window around the hint, then fall back to a full scan
        for (int k = -14; k <= 14; k++) {
            int i = (hintIdx + k + n * 4) % n;
            float dx = pts[i].x - x, dz = pts[i].z - z;
            float d = dx * dx + dz * dz;
            if (d < bestD) { bestD = d; best = i; }
        }
        if (bestD > 400.f) {
            bestD = 1e30f;
            for (int i = 0; i < n; i++) {
                float dx = pts[i].x - x, dz = pts[i].z - z;
                float d = dx * dx + dz * dz;
                if (d < bestD) { bestD = d; best = i; }
            }
        }
        // refine using the local tangent projection onto segment best-1..best+1
        const SplinePt& p = pts[best];
        float dx = x - p.x, dz = z - p.z;
        float along = dx * p.tx + dz * p.tz;
        float lat = dx * p.nx + dz * p.nz;
        outIdx = best;
        outS = wrap(p.dist + along);
        outLat = lat;
    }
};

