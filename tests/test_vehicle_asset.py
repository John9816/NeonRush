"""Offline resource regression checks. Run: python3 -m unittest discover -s tests -v."""
import hashlib
import json
from pathlib import Path
import struct
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
MODEL = ROOT / "app/src/main/assets/models/ToyCar.glb"
SHA256 = "01a60862de55cd4b9f3acfab0b0def86451800f9c42467fcd61052c16cb9838c"


class VehicleAssetTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.raw = MODEL.read_bytes()
        length, kind = struct.unpack_from("<II", cls.raw, 12)
        assert kind == 0x4E4F534A
        cls.model = json.loads(cls.raw[20:20 + length])
        cls.bin_offset = 28 + length
        cls.binary = cls.raw[cls.bin_offset:]

    def test_pinned_source_and_license(self):
        self.assertEqual(hashlib.sha256(self.raw).hexdigest(), SHA256)
        license_text = MODEL.with_name("ToyCar-LICENSE.md").read_text()
        for text in ("Creative Commons Zero", "Guido Odendahl", "Eric Chadwick"):
            self.assertIn(text, license_text)

    def test_glb_structure_and_embedded_resources(self):
        magic, version, length = struct.unpack_from("<III", self.raw)
        self.assertEqual((magic, version, length), (0x46546C67, 2, len(self.raw)))
        bin_length, bin_type = struct.unpack_from("<II", self.raw, self.bin_offset - 8)
        self.assertEqual((bin_length, bin_type), (len(self.binary), 0x004E4942))
        for buffer in self.model["buffers"]:
            self.assertNotIn("uri", buffer)
        for view in self.model["bufferViews"]:
            self.assertLessEqual(view.get("byteOffset", 0) + view["byteLength"], len(self.binary))

    def test_vehicle_only_geometry_and_proportions(self):
        nodes = [n for n in self.model["nodes"] if n.get("name") in ("ToyCar", "Glass")]
        self.assertEqual(len(nodes), 2)
        triangles = 0
        for node in nodes:
            # Source is Z-down; its supplied +90-degree X rotation gives Y-up.
            self.assertAlmostEqual(node["rotation"][0], 2 ** -0.5, places=5)
            self.assertEqual(node["scale"], [0.0001] * 3)
            for primitive in self.model["meshes"][node["mesh"]]["primitives"]:
                self.assertEqual(primitive.get("mode", 4), 4)
                for name in ("POSITION", "NORMAL", "TEXCOORD_0"):
                    self.assertIn(name, primitive["attributes"])
                index = self.model["accessors"][primitive["indices"]]
                self.assertEqual(index["count"] % 3, 0)
                triangles += index["count"] // 3
        self.assertEqual(triangles, 91331)
        body = self.model["meshes"][nodes[0]["mesh"]]["primitives"][0]
        pos = self.model["accessors"][body["attributes"]["POSITION"]]
        span = [b - a for a, b in zip(pos["min"], pos["max"])]
        self.assertTrue(2.1 < span[0] / span[1] * 4.5 < 2.3)
        self.assertTrue(1.3 < span[2] / span[1] * 4.5 < 1.4)
        # The presentation cloth is deliberately excluded from both bounds and drawing.
        self.assertIn("Fabric", [n.get("name") for n in self.model["nodes"]])

    def test_materials_and_png_textures(self):
        car = next(m for m in self.model["materials"] if m["name"] == "ToyCar")
        pbr = car["pbrMetallicRoughness"]
        self.assertIn("baseColorTexture", pbr)
        self.assertIn("metallicRoughnessTexture", pbr)
        self.assertIn("normalTexture", car)
        self.assertIn("emissiveTexture", car)
        self.assertEqual(car["occlusionTexture"]["index"], pbr["metallicRoughnessTexture"]["index"])
        for image in self.model["images"]:
            view = self.model["bufferViews"][image["bufferView"]]
            start = view.get("byteOffset", 0)
            png = self.binary[start:start + view["byteLength"]]
            self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")
            w, h = struct.unpack_from(">II", png, 16)
            self.assertTrue(0 < w <= 1024 and 0 < h <= 1024)

    def test_debug_apk_contains_identical_model_and_license(self):
        apk = ROOT / "app/build/outputs/apk/debug/app-debug.apk"
        if not apk.exists():
            self.skipTest("Build :app:assembleDebug to check APK contents")
        with zipfile.ZipFile(apk) as archive:
            packed = archive.read("assets/models/ToyCar.glb")
            self.assertEqual(hashlib.sha256(packed).hexdigest(), SHA256)
            self.assertIn("assets/models/ToyCar-LICENSE.md", archive.namelist())
            self.assertIn("assets/THIRD_PARTY_NOTICES.txt", archive.namelist())
            notices = archive.read("assets/THIRD_PARTY_NOTICES.txt").decode()
            for author in ("Johannes Kuhlmann", "Serge A. Zaitsev"):
                self.assertIn(author, notices)


if __name__ == "__main__":
    unittest.main()
