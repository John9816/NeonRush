from pathlib import Path
import unittest

from vehicle_glb import verify_lod

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "app/src/main/assets"
MODELS = ASSETS / "models"
PARTS = ["body", "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr", 'door_fl', 'door_fr', 'hood', 'trunk']


class Ferrari458AssetTest(unittest.TestCase):
    def test_preview(self):
        verify_lod(self, MODELS / "Ferrari458-preview.glb", PARTS, 19, (2.251, 1.211))

    def test_race(self):
        verify_lod(self, MODELS / "Ferrari458-race.glb", PARTS, 19, (2.251, 1.211))

    def test_credit(self):
        credit = 'This work is based on "2011 Ferrari 458 Italia" (https://sketchfab.com/3d-models/2011-ferrari-458-italia-bb6c7fa565c04ec59cd9d0e0a4d0098c) by Ddiaz Design (https://sketchfab.com/ddiaz-design) licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)'
        for path in (MODELS / "Ferrari458-LICENSE.txt", ASSETS / "THIRD_PARTY_NOTICES.txt",
                     ROOT / "README.md", ROOT / "GAMEPLAY.md", ROOT / "VEHICLE_ASSETS.md"):
            self.assertIn(credit, path.read_text(encoding="utf-8"))
        notices = (ASSETS / "THIRD_PARTY_NOTICES.txt").read_text(encoding="utf-8")
        self.assertIn("kart-royale", notices)
        self.assertIn("Ryan Campbell", notices)
