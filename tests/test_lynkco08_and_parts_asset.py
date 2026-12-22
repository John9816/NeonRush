"""Offline regression checks for LynkCo08.glb, workshop part GLBs, and CC-BY-4.0 attributions.

Run: PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
"""
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "app/src/main/assets/models"
PARTS = MODELS / "parts"
LYNK_MODEL = MODELS / "LynkCo08.glb"
LYNK_RAW = MODELS / "LynkCo08-raw.glb"
NOTICES = ROOT / "app/src/main/assets/THIRD_PARTY_NOTICES.txt"
README = ROOT / "README.md"
GAMEPLAY = ROOT / "GAMEPLAY.md"

SPOILER_GLB = PARTS / "spoiler-pack.glb"
WHEEL_RIM_GLB = PARTS / "wheel-rim.glb"
WHEEL_WORK_GLB = PARTS / "wheel-work-emotion.glb"


def _load_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total_len = struct.unpack_from("<III", raw, 0)
    assert (magic, version, total_len) == (0x46546C67, 2, len(raw)), f"Bad GLB header: {path}"
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    assert jtype == 0x4E4F534A, f"Missing JSON chunk: {path}"
    doc = json.loads(raw[20 : 20 + jlen])
    bin_off = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, bin_off - 8)
    assert btype == 0x004E4942, f"Missing BIN chunk: {path}"
    return doc, raw[bin_off : bin_off + blen]


def _read_positions(doc, binary, acc_idx):
    acc = doc["accessors"][acc_idx]
    assert acc["componentType"] == 5126, f"Expected float32 POSITION, got {acc['componentType']}"
    bv = doc["bufferViews"][acc["bufferView"]]
    stride = bv.get("byteStride", 12)
    offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    return [struct.unpack_from("<fff", binary, offset + k * stride) for k in range(acc["count"])]


class LynkCo08AndPartsAssetTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.lynk_doc, cls.lynk_bin = _load_glb(LYNK_MODEL)

    def test_raw_file_removed_and_processed_exists(self):
        self.assertTrue(LYNK_MODEL.is_file(), "LynkCo08.glb must exist")
        self.assertFalse(LYNK_RAW.exists(), "LynkCo08-raw.glb must be deleted so it is not packaged in APK")
        self.assertLess(LYNK_MODEL.stat().st_size, 5 * 1024 * 1024)

    def test_lynkco08_structure_budget_and_float_attributes(self):
        doc = self.lynk_doc
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsRequired", []))
        self.assertEqual(doc.get("extensionsUsed"), ["KHR_materials_emissive_strength"])
        for buf in doc["buffers"]:
            self.assertNotIn("uri", buf)
        for bv in doc["bufferViews"]:
            self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], len(self.lynk_bin))

        triangles = 0
        for node in doc["nodes"]:
            if "mesh" not in node:
                continue
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                self.assertEqual(prim.get("mode", 4), 4)
                for attr in ("POSITION", "NORMAL"):
                    self.assertIn(attr, prim["attributes"])
                    acc = doc["accessors"][prim["attributes"][attr]]
                    self.assertEqual(acc["componentType"], 5126)
                idx_acc = doc["accessors"][prim["indices"]]
                self.assertEqual(idx_acc["count"] % 3, 0)
                triangles += idx_acc["count"] // 3

        self.assertGreaterEqual(triangles, 80000, f"Too few triangles: {triangles}")
        self.assertLessEqual(triangles, 120000, f"Exceeded 120k triangle budget: {triangles}")

    def test_lynkco08_materials_and_bounds(self):
        doc = self.lynk_doc
        mats = {m["name"]: m for m in doc["materials"]}
        for required in (
            "Paint1Mtl",
            "GlassMtl",
            "TireMtl",
            "RimMtl",
            "HeadlightMtl",
            "TaillightMtl",
            "TrimBlackMtl",
        ):
            self.assertIn(required, mats, f"Missing material {required}")

        self.assertEqual(mats["GlassMtl"].get("alphaMode"), "BLEND")
        for light in ("HeadlightMtl", "TaillightMtl"):
            ext = mats[light].get("extensions", {}).get("KHR_materials_emissive_strength", {})
            self.assertGreater(ext.get("emissiveStrength", 0.0), 1.0)

        all_pts = []
        by_mat = {}
        for node in doc["nodes"]:
            if "mesh" not in node:
                continue
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                pts = _read_positions(doc, self.lynk_bin, prim["attributes"]["POSITION"])
                all_pts.extend(pts)
                mname = doc["materials"][prim["material"]]["name"]
                by_mat.setdefault(mname, []).extend(pts)

        lo = [min(p[c] for p in all_pts) for c in range(3)]
        hi = [max(p[c] for p in all_pts) for c in range(3)]
        span = [hi[c] - lo[c] for c in range(3)]

        # Normalized to 4.50m length, grounded Y=0, centered X/Z, +Z forward
        self.assertAlmostEqual(span[2], 4.50, delta=0.02)
        self.assertAlmostEqual(lo[1], 0.0, delta=0.01)
        self.assertAlmostEqual(lo[0] + hi[0], 0.0, delta=0.02)
        self.assertAlmostEqual(lo[2] + hi[2], 0.0, delta=0.02)
        self.assertTrue(1.90 < span[0] < 2.15, f"Unexpected width: {span[0]:.3f}m")
        self.assertTrue(1.45 < span[1] < 1.65, f"Unexpected SUV height: {span[1]:.3f}m")

        # Orientation: headlights at +Z, taillights at -Z
        self.assertGreater(min(p[2] for p in by_mat["HeadlightMtl"]), 1.0)
        self.assertLess(max(p[2] for p in by_mat["TaillightMtl"]), -1.2)

        # Tire & rim separation sanity: RimMtl fits inside TireMtl vertical span
        tire_y = [p[1] for p in by_mat["TireMtl"]]
        rim_y = [p[1] for p in by_mat["RimMtl"]]
        self.assertAlmostEqual(min(tire_y), 0.0, delta=0.01)
        self.assertGreater(min(rim_y), min(tire_y) + 0.03)
        self.assertLess(max(rim_y), max(tire_y) - 0.03)

    def test_parts_glbs_parseable_and_expected_nodes(self):
        # 1. Spoiler pack: verify curated 4 spoiler node pairs exist with float32 positions
        s_doc, s_bin = _load_glb(SPOILER_GLB)
        s_names = {n.get("name") for n in s_doc["nodes"] if "mesh" in n}
        for req in (
            "Cube.001_Material1_0",
            "Cube.002_Material1_0",
            "Cube.011_Material2_0",
            "Cube.007_Material1_0",
            "Cube.016_Material2_0",
            "Cube.009_Material1_0",
            "Cube.018_Material2_0",
        ):
            self.assertIn(req, s_names, f"Missing curated spoiler node {req}")
        for mesh in s_doc["meshes"]:
            for prim in mesh["primitives"]:
                pts = _read_positions(s_doc, s_bin, prim["attributes"]["POSITION"])
                self.assertGreater(len(pts), 0)

        # 2. Wheel rim: 3 meshes, non-zero float32 geometry
        wr_doc, wr_bin = _load_glb(WHEEL_RIM_GLB)
        self.assertEqual(len(wr_doc["meshes"]), 3)
        wr_tris = 0
        for mesh in wr_doc["meshes"]:
            for prim in mesh["primitives"]:
                pts = _read_positions(wr_doc, wr_bin, prim["attributes"]["POSITION"])
                self.assertGreater(len(pts), 0)
                wr_tris += wr_doc["accessors"][prim["indices"]]["count"] // 3
        self.assertGreater(wr_tris, 1000)

        # 3. Work Emotion wheel: rim nodes + skippable Tire_Tire.002_0 node
        we_doc, we_bin = _load_glb(WHEEL_WORK_GLB)
        we_names = {n.get("name") for n in we_doc["nodes"] if "mesh" in n}
        self.assertIn("Work_Cr_Kai_Main_color_0", we_names)
        self.assertIn("Tire_Tire.002_0", we_names)
        for mesh in we_doc["meshes"]:
            for prim in mesh["primitives"]:
                pts = _read_positions(we_doc, we_bin, prim["attributes"]["POSITION"])
                self.assertGreater(len(pts), 0)

    def test_cc_by_attributions_complete(self):
        notices = NOTICES.read_text(encoding="utf-8")
        readme = README.read_text(encoding="utf-8")
        gameplay = GAMEPLAY.read_text(encoding="utf-8")

        expected_credits = [
            (
                MODELS / "LynkCo08-LICENSE.txt",
                'This work is based on "lynk and co 08" '
                "(https://sketchfab.com/3d-models/lynk-and-co-08-9a2877b50c004e66a6650ebbf1fc1afa) "
                "by MattDoesBlender (https://sketchfab.com/MattDoesBlender) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
            (
                PARTS / "spoiler-pack-LICENSE.txt",
                'This work is based on "Ultimate Car Spoiler Pack | Game-Ready" '
                "(https://sketchfab.com/3d-models/ultimate-car-spoiler-pack-game-ready-61834dfc0ef444e8a41e10477dd5318c) "
                "by DevPoly3D (https://sketchfab.com/DevPoly3D) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
            (
                PARTS / "wheel-rim-LICENSE.txt",
                'This work is based on "Car Wheel / rim" '
                "(https://sketchfab.com/3d-models/car-wheel-rim-232904121fff4e558b55ce724df7e47f) "
                "by ✮𝖀𝖓𝖋𝖔𝖗𝖌𝖊𝖙𝖙𝖆𝖇𝖑𝖊 𝕹𝖆𝖒𝖊✮ (https://sketchfab.com/austinchasejez23) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
            (
                PARTS / "wheel-work-emotion-LICENSE.txt",
                'This work is based on "Racing Wheel - Work Emotion CR-KAI" '
                "(https://sketchfab.com/3d-models/racing-wheel-work-emotion-cr-kai-3025fa1677784df99abcf1cd2a30c5fa) "
                "by NERO (https://sketchfab.com/gordeykomark) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
        ]

        for license_path, credit in expected_credits:
            self.assertTrue(license_path.is_file(), f"Missing license file {license_path}")
            self.assertIn(credit, license_path.read_text(encoding="utf-8"))
            self.assertIn(credit, notices)
            self.assertIn(credit, readme)
            self.assertIn(credit, gameplay)


if __name__ == "__main__":
    unittest.main()
