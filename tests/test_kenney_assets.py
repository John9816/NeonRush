"""Offline regression tests for Kenney Racing Kit CC0 track props and Track 3 preview card.

Run: PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
"""
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
KENNEY_DIR = ROOT / "app/src/main/assets/models/kenney"
KENNEY_LICENSE = KENNEY_DIR / "LICENSE.txt"
TRACK3_CARD = ROOT / "app/src/main/assets/images/track-circuit.jpg"
NOTICES = ROOT / "app/src/main/assets/THIRD_PARTY_NOTICES.txt"

EXPECTED_PROPS = [
    "grandStandCovered.glb",
    "overheadLights.glb",
    "pitsOffice.glb",
    "bannerTowerRed.glb",
    "bannerTowerGreen.glb",
    "barrierRed.glb",
    "barrierWhite.glb",
    "lightPostModern.glb",
    "tentClosed.glb",
    "treeLarge.glb",
]


class KenneyAssetsTest(unittest.TestCase):
    def test_all_kenney_glbs_valid_and_self_contained(self):
        total_tris = 0
        for name in EXPECTED_PROPS:
            path = KENNEY_DIR / name
            self.assertTrue(path.is_file(), f"Missing Kenney prop: {path}")
            raw = path.read_bytes()
            magic, ver, total_len = struct.unpack_from("<III", raw, 0)
            self.assertEqual((magic, ver, total_len), (0x46546C67, 2, len(raw)))
            jlen, jtype = struct.unpack_from("<II", raw, 12)
            self.assertEqual(jtype, 0x4E4F534A)
            doc = json.loads(raw[20 : 20 + jlen])
            boff = 28 + jlen
            blen, btype = struct.unpack_from("<II", raw, boff - 8)
            self.assertEqual(btype, 0x004E4942)
            for buf in doc.get("buffers", []):
                self.assertNotIn("uri", buf)
            for img in doc.get("images", []):
                self.assertNotIn("uri", img)
            for bv in doc.get("bufferViews", []):
                self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], blen)
            prop_tris = 0
            for mesh in doc.get("meshes", []):
                for prim in mesh.get("primitives", []):
                    self.assertIn("POSITION", prim["attributes"])
                    acc = doc["accessors"][prim["indices"]] if "indices" in prim else doc["accessors"][prim["attributes"]["POSITION"]]
                    self.assertEqual(acc["count"] % 3, 0)
                    prop_tris += acc["count"] // 3
            self.assertGreater(prop_tris, 0, f"Empty Kenney prop: {name}")
            total_tris += prop_tris
        self.assertTrue(500 <= total_tris <= 10000, f"Unexpected Kenney kit total tris: {total_tris}")

    def test_kenney_cc0_license_and_notices(self):
        self.assertTrue(KENNEY_LICENSE.is_file())
        lic = KENNEY_LICENSE.read_text(encoding="utf-8")
        notices = NOTICES.read_text(encoding="utf-8")
        self.assertIn("CC0 1.0 Universal", lic)
        self.assertIn("kenney.nl/assets/racing-kit", lic)
        self.assertIn("Kenney Racing Kit", notices)
        self.assertIn("CC0 1.0 Universal", notices)

    def test_track3_card_image_valid_jpeg(self):
        self.assertTrue(TRACK3_CARD.is_file(), "track-circuit.jpg missing")
        raw = TRACK3_CARD.read_bytes()
        self.assertGreater(len(raw), 10_000)
        self.assertEqual(raw[:2], b"\xff\xd8", "track-circuit.jpg must be JPEG")
        self.assertEqual(raw[-2:], b"\xff\xd9", "track-circuit.jpg truncated")


if __name__ == "__main__":
    unittest.main()
