"""Offline regression tests for Ferrari 458 Italia preview/race GLBs, materials, and CC-BY attribution.

Run: PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
"""
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
PREVIEW_MODEL = ROOT / "app/src/main/assets/models/Ferrari458-preview.glb"
RACE_MODEL = ROOT / "app/src/main/assets/models/Ferrari458-race.glb"
LICENSE_FILE = ROOT / "app/src/main/assets/models/Ferrari458-LICENSE.txt"
NOTICES_FILE = ROOT / "app/src/main/assets/THIRD_PARTY_NOTICES.txt"


def _load_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total_len = struct.unpack_from("<III", raw, 0)
    assert (magic, version, total_len) == (0x46546C67, 2, len(raw)), f"Bad GLB header: {path}"
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    assert jtype == 0x4E4F534A
    doc = json.loads(raw[20 : 20 + jlen])
    boff = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, boff - 8)
    assert btype == 0x004E4942
    return doc, raw[boff : boff + blen]


def _world_bounds_and_tris(doc):
    lo = [1e9, 1e9, 1e9]
    hi = [-1e9, -1e9, -1e9]
    total_tris = 0
    for node in doc["nodes"]:
        if "mesh" not in node:
            continue
        t = node.get("translation", [0.0, 0.0, 0.0])
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            pos_acc = doc["accessors"][prim["attributes"]["POSITION"]]
            for c in range(3):
                lo[c] = min(lo[c], pos_acc["min"][c] + t[c])
                hi[c] = max(hi[c], pos_acc["max"][c] + t[c])
            idx_acc = doc["accessors"][prim["indices"]] if "indices" in prim else pos_acc
            total_tris += idx_acc["count"] // 3
    return lo, hi, total_tris


class Ferrari458AssetTest(unittest.TestCase):
    def test_preview_glb_structure_nodes_and_bounds(self):
        self.assertTrue(PREVIEW_MODEL.is_file(), "Ferrari458-preview.glb missing")
        doc, binary = _load_glb(PREVIEW_MODEL)

        node_names = [n.get("name") for n in doc["nodes"]]
        expected_nodes = [
            "body",
            "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr",
            "door_fl", "door_fr",
            "hood", "trunk",
        ]
        self.assertEqual(node_names, expected_nodes)
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsUsed", []))
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsRequired", []))

        for buf in doc["buffers"]:
            self.assertNotIn("uri", buf)
        for bv in doc["bufferViews"]:
            self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], len(binary))

        for node in doc["nodes"]:
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                self.assertEqual(prim.get("mode", 4), 4)
                for attr in ("POSITION", "NORMAL", "TEXCOORD_0"):
                    self.assertIn(attr, prim["attributes"])
                    self.assertEqual(doc["accessors"][prim["attributes"][attr]]["componentType"], 5126)

        lo, hi, tris = _world_bounds_and_tris(doc)
        self.assertGreater(tris, 200000)
        self.assertLess(tris, 400000)
        self.assertAlmostEqual(hi[2] - lo[2], 4.50, places=2)
        self.assertAlmostEqual(lo[1], 0.0, places=2)
        self.assertTrue(2.10 < (hi[0] - lo[0]) < 2.35)
        self.assertTrue(1.10 < (hi[1] - lo[1]) < 1.30)

        mat_names = {m.get("name", "") for m in doc["materials"]}
        for required_mat in (
            "Rosso__natural_clearcoat",
            "P_Zero__vulcanised_rubber",
            "Paris__anthracite",
            "LED_bianco",
            "Rosso_LED",
            "Rear_screen__heat_resistant",
            "CabinShellMtl",
        ):
            self.assertIn(required_mat, mat_names)

    def test_race_lod_glb_budget_and_opaque_cabin_shell(self):
        self.assertTrue(RACE_MODEL.is_file(), "Ferrari458-race.glb missing")
        doc, binary = _load_glb(RACE_MODEL)

        node_names = [n.get("name") for n in doc["nodes"]]
        self.assertEqual(node_names, ["body", "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"])
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsUsed", []))
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsRequired", []))

        for bv in doc["bufferViews"]:
            self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], len(binary))

        lo, hi, tris = _world_bounds_and_tris(doc)
        self.assertTrue(80000 <= tris <= 110000, f"Ferrari race LOD tris out of budget: {tris}")
        self.assertAlmostEqual(hi[2] - lo[2], 4.50, places=2)
        self.assertAlmostEqual(lo[1], 0.0, places=2)

        mats = {m.get("name", ""): m for m in doc["materials"]}
        self.assertIn("CabinShellMtl", mats)
        self.assertIn("Rosso__natural_clearcoat", mats)
        # Verify cabin glass is darkened (alpha >= 0.78) so race LOD never shows an empty interior
        for glass_name in ("Automotive__laminated", "Safety_glass__4.8_mm", "Optical__side_L", "Rear_screen__heat_resistant"):
            if glass_name in mats:
                bf = mats[glass_name]["pbrMetallicRoughness"]["baseColorFactor"]
                self.assertGreaterEqual(bf[3], 0.78, f"{glass_name} alpha too transparent in race LOD: {bf[3]}")

    def test_cc_by_attribution_and_shader_notice(self):
        self.assertTrue(LICENSE_FILE.is_file(), "Ferrari458-LICENSE.txt missing")
        lic = LICENSE_FILE.read_text(encoding="utf-8")
        notices = NOTICES_FILE.read_text(encoding="utf-8")
        credit = (
            'This work is based on "Ferrari 458 Italia | Detailed PBR Car Model" '
            "(https://sketchfab.com/3d-models/ferrari-458-italia-detailed-pbr-car-model-635c66af95794db0bf956e15f2eba29e) "
            "by uliana (https://sketchfab.com/uliana-) licensed under CC-BY-4.0 "
            "(http://creativecommons.org/licenses/by/4.0/)"
        )
        self.assertIn(credit, lic)
        self.assertIn(credit, notices)
        self.assertIn("kart-royale", notices)
        self.assertIn("Ryan Campbell", notices)


if __name__ == "__main__":
    unittest.main()
