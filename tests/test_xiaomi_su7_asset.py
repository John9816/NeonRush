"""Offline regression checks for the Xiaomi SU7 GLB asset, transform bounds, materials, and CC-BY attribution.

Run: PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
"""
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
SU7_MODEL = ROOT / "app/src/main/assets/models/XiaomiSU7.glb"
SU7_LICENSE = ROOT / "app/src/main/assets/models/XiaomiSU7-LICENSE.txt"
TOYCAR_MODEL = ROOT / "app/src/main/assets/models/ToyCar.glb"
NOTICES = ROOT / "app/src/main/assets/THIRD_PARTY_NOTICES.txt"


def _mat4_mul(a, b):
    out = [0.0] * 16
    for c in range(4):
        for r in range(4):
            out[c * 4 + r] = sum(a[k * 4 + r] * b[c * 4 + k] for k in range(4))
    return out


def _mat4_mul_point(m, p):
    return (
        m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12],
        m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
        m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14],
    )


def _node_local_matrix(node):
    if "matrix" in node:
        return node["matrix"]
    t = node.get("translation", [0.0, 0.0, 0.0])
    qx, qy, qz, qw = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    sx, sy, sz = node.get("scale", [1.0, 1.0, 1.0])
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    return [
        (1.0 - 2.0 * (yy + zz)) * sx, (2.0 * (xy + wz)) * sx, (2.0 * (xz - wy)) * sx, 0.0,
        (2.0 * (xy - wz)) * sy, (1.0 - 2.0 * (xx + zz)) * sy, (2.0 * (yz + wx)) * sy, 0.0,
        (2.0 * (xz + wy)) * sz, (2.0 * (yz - wx)) * sz, (1.0 - 2.0 * (xx + yy)) * sz, 0.0,
        t[0], t[1], t[2], 1.0,
    ]


class XiaomiSu7AssetTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = SU7_MODEL.read_bytes()
        magic, version, total_len = struct.unpack_from("<III", cls.raw, 0)
        assert (magic, version, total_len) == (0x46546C67, 2, len(cls.raw))
        jlen, jtype = struct.unpack_from("<II", cls.raw, 12)
        assert jtype == 0x4E4F534A
        cls.doc = json.loads(cls.raw[20:20 + jlen])
        cls.bin_offset = 28 + jlen
        blen, btype = struct.unpack_from("<II", cls.raw, cls.bin_offset - 8)
        assert btype == 0x004E4942
        cls.binary = cls.raw[cls.bin_offset:cls.bin_offset + blen]

    def _world_matrices(self):
        nodes = self.doc["nodes"]
        parents = {}
        for i, n in enumerate(nodes):
            for ch in n.get("children", []):
                parents[ch] = i
        mats = []
        for i in range(len(nodes)):
            m = _node_local_matrix(nodes[i])
            cur = i
            while cur in parents:
                cur = parents[cur]
                m = _mat4_mul(_node_local_matrix(nodes[cur]), m)
            mats.append(m)
        return mats

    def _read_positions(self, acc_idx):
        acc = self.doc["accessors"][acc_idx]
        bv = self.doc["bufferViews"][acc["bufferView"]]
        stride = bv.get("byteStride", 12)
        offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        return [struct.unpack_from("<fff", self.binary, offset + k * stride) for k in range(acc["count"])]

    def test_glb_structure_and_counts(self):
        self.assertEqual(len(self.doc["nodes"]), 32)
        self.assertEqual(len(self.doc["meshes"]), 30)
        self.assertEqual(len(self.doc["materials"]), 24)
        self.assertEqual(len(self.doc["textures"]), 18)
        self.assertEqual(len(self.doc["images"]), 18)
        self.assertEqual(self.doc.get("extensionsUsed"), ["KHR_materials_emissive_strength"])
        for buf in self.doc["buffers"]:
            self.assertNotIn("uri", buf)
        for bv in self.doc["bufferViews"]:
            self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], len(self.binary))

        triangles = 0
        for node in self.doc["nodes"]:
            if "mesh" not in node:
                continue
            for prim in self.doc["meshes"][node["mesh"]]["primitives"]:
                self.assertEqual(prim.get("mode", 4), 4)
                for attr in ("POSITION", "NORMAL", "TEXCOORD_0"):
                    self.assertIn(attr, prim["attributes"])
                idx_acc = self.doc["accessors"][prim["indices"]]
                self.assertEqual(idx_acc["count"] % 3, 0)
                triangles += idx_acc["count"] // 3
        self.assertEqual(triangles, 92410)

    def test_transformed_bounds_proportions_and_orientation(self):
        mats = self._world_matrices()
        root = self.doc["nodes"][0]
        self.assertEqual(root.get("name"), "Sketchfab_model")
        self.assertIn("matrix", root)

        all_world = []
        by_mat = {}
        for ni, node in enumerate(self.doc["nodes"]):
            if "mesh" not in node:
                continue
            wm = mats[ni]
            for prim in self.doc["meshes"][node["mesh"]]["primitives"]:
                pts = [_mat4_mul_point(wm, p) for p in self._read_positions(prim["attributes"]["POSITION"])]
                all_world.extend(pts)
                mname = self.doc["materials"][prim["material"]]["name"]
                by_mat.setdefault(mname, []).extend(pts)

        lo = [min(p[c] for p in all_world) for c in range(3)]
        hi = [max(p[c] for p in all_world) for c in range(3)]
        span = [hi[c] - lo[c] for c in range(3)]
        cx, cz = (lo[0] + hi[0]) * 0.5, (lo[2] + hi[2]) * 0.5

        # Normalize to game vehicle length 4.50m, Y grounded, 180-deg Y rotation (+Z forward)
        scale = 4.5 / span[2]
        width = span[0] * scale
        height = span[1] * scale
        length = span[2] * scale

        # Real Xiaomi SU7: L=4.997m, W(with mirrors)~2.24m (W/L~0.448), H=1.440m (H/L~0.288)
        self.assertAlmostEqual(length, 4.50, places=4)
        self.assertTrue(1.95 < width < 2.10, f"Unexpected SU7 scaled width: {width:.3f}m")
        self.assertTrue(1.25 < height < 1.35, f"Unexpected SU7 scaled height: {height:.3f}m")
        self.assertTrue(0.43 < width / length < 0.47)
        self.assertTrue(0.27 < height / length < 0.31)

        def to_game(p):
            return (-(p[0] - cx) * scale, (p[1] - lo[1]) * scale, -(p[2] - cz) * scale)

        # Verify grounding and centering
        game_all = [to_game(p) for p in all_world]
        self.assertAlmostEqual(min(p[1] for p in game_all), 0.0, places=5)
        self.assertAlmostEqual(min(p[0] for p in game_all) + max(p[0] for p in game_all), 0.0, places=4)
        self.assertAlmostEqual(min(p[2] for p in game_all) + max(p[2] for p in game_all), 0.0, places=4)

        # Verify front/rear orientation after 180-deg Y rotation: headlights at +Z, rear taillights at -Z
        headlights = [to_game(p) for p in by_mat["Mesh62Mtl"]]
        taillight_lens = [to_game(p) for p in by_mat["Mesh71Mtl"]]
        self.assertGreater(min(p[2] for p in headlights), 1.5)
        self.assertLess(max(p[2] for p in taillight_lens), -1.8)

        # Verify wheelbase aligns with game WHEELBASE = 2.70m
        wheels = [to_game(p) for p in by_mat["Mesh1Mtl"]]
        front_w = [p[2] for p in wheels if p[2] > 0]
        rear_w = [p[2] for p in wheels if p[2] < 0]
        wheelbase = 0.5 * (min(front_w) + max(front_w)) - 0.5 * (min(rear_w) + max(rear_w))
        self.assertTrue(2.65 < wheelbase < 2.76, f"Unexpected SU7 wheelbase: {wheelbase:.3f}m")

    def test_paint_emissive_blend_and_textures(self):
        mats = {m["name"]: m for m in self.doc["materials"]}
        self.assertIn("Paint1Mtl", mats)
        paint = mats["Paint1Mtl"]
        self.assertNotIn("baseColorTexture", paint["pbrMetallicRoughness"])
        self.assertIn("baseColorFactor", paint["pbrMetallicRoughness"])

        # Emissive strength on red taillights and white headlights
        for name in ("Mesh19Mtl", "Mesh62Mtl"):
            ext = mats[name].get("extensions", {}).get("KHR_materials_emissive_strength", {})
            self.assertGreater(ext.get("emissiveStrength", 0.0), 1.0)

        blend_mats = [m for m in self.doc["materials"] if m.get("alphaMode") == "BLEND"]
        self.assertEqual(len(blend_mats), 7)

        for img in self.doc["images"]:
            bv = self.doc["bufferViews"][img["bufferView"]]
            start = bv.get("byteOffset", 0)
            png = self.binary[start:start + bv["byteLength"]]
            self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
            w, h = struct.unpack_from(">II", png, 16)
            self.assertTrue(0 < w <= 1024 and 0 < h <= 1024)

    def test_license_attribution_and_fallback_preserved(self):
        self.assertTrue(TOYCAR_MODEL.exists(), "ToyCar.glb fallback must be preserved")
        license_text = SU7_LICENSE.read_text(encoding="utf-8")
        notices_text = NOTICES.read_text(encoding="utf-8")
        credit = (
            'This work is based on "Xiaomi SU7" '
            "(https://sketchfab.com/3d-models/xiaomi-su7-ca2cda599f5341068c992c9f44551bf9) "
            "by GT Cars: Hyperspeed (https://sketchfab.com/Car2022) "
            "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)"
        )
        self.assertIn(credit, license_text)
        self.assertIn(credit, notices_text)


if __name__ == "__main__":
    unittest.main()
