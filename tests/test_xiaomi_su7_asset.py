from pathlib import Path
import unittest

from vehicle_glb import verify_lod

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "app/src/main/assets"
MODELS = ASSETS / "models"
PARTS = ["body", "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr", 'door_fl', 'factory_wing']


class XiaomiSU7AssetTest(unittest.TestCase):
    def test_preview(self):
        verify_lod(self, MODELS / "XiaomiSU7-preview.glb", PARTS, 37, (1.824, 1.177))

    def test_race(self):
        verify_lod(self, MODELS / "XiaomiSU7.glb", PARTS, 37, (1.824, 1.177))

    def test_credit(self):
        credit = 'This work is based on "2025 Xiaomi SU7 Ultra" (https://sketchfab.com/3d-models/2025-xiaomi-su7-ultra-7b5feac3e32940b1a66b9a46fbb7122e) by Dave Love SketchFab (https://sketchfab.com/Tyler_Dave) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)'
        for path in (MODELS / "XiaomiSU7-LICENSE.txt", ASSETS / "THIRD_PARTY_NOTICES.txt",
                     ROOT / "README.md", ROOT / "GAMEPLAY.md", ROOT / "VEHICLE_ASSETS.md"):
            self.assertIn(credit, path.read_text(encoding="utf-8"))
        self.assertTrue((MODELS / "ToyCar.glb").is_file())
