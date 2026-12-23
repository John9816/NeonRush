"""Offline regression tests for Tesla Model 3 & Model Y GLBs, interactive nodes, materials, and CC-BY attribution.

Run: PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s tests -v
"""
import json
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "app/src/main/assets/models"
MODEL3_GLB = MODELS / "TeslaModel3.glb"
MODELY_GLB = MODELS / "TeslaModelY.glb"
MODEL3_LICENSE = MODELS / "TeslaModel3-LICENSE.txt"
MODELY_LICENSE = MODELS / "TeslaModelY-LICENSE.txt"
NOTICES = ROOT / "app/src/main/assets/THIRD_PARTY_NOTICES.txt"
README = ROOT / "README.md"
GAMEPLAY = ROOT / "GAMEPLAY.md"

EXPECTED_NODES = [
    "body",
    "wheel_fl",
    "wheel_fr",
    "wheel_rl",
    "wheel_rr",
    "door_fl",
    "door_fr",
    "door_rl",
    "door_rr",
    "hood",
    "trunk",
]

REQUIRED_MATERIALS = (
    "Paint1Mtl",
    "GlassMtl",
    "GlassDarkMtl",
    "TireMtl",
    "RimMtl",
    "BrakeMtl",
    "CaliperMtl",
    "HeadlightMtl",
    "TaillightMtl",
    "TrimBlackMtl",
    "ChromeMtl",
    "InteriorDarkMtl",
)


def _load_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total_len = struct.unpack_from("<III", raw, 0)
    assert (magic, version, total_len) == (0x46546C67, 2, len(raw)), f"Bad GLB header: {path}"
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    assert jtype == 0x4E4F534A, f"Missing JSON chunk: {path}"
    doc = json.loads(raw[20 : 20 + jlen])
    boff = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, boff - 8)
    assert btype == 0x004E4942, f"Missing BIN chunk: {path}"
    return doc, raw[boff : boff + blen]


def _inspect_vehicle(doc, binary):
    lo = [1e9, 1e9, 1e9]
    hi = [-1e9, -1e9, -1e9]
    total_tris = 0
    node_tris = {}
    by_mat = {}
    mat_nodes = {}

    for node in doc["nodes"]:
        if "mesh" not in node:
            continue
        nname = node.get("name", "")
        nt = 0
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            pos_acc = doc["accessors"][prim["attributes"]["POSITION"]]
            idx_acc = doc["accessors"][prim["indices"]] if "indices" in prim else pos_acc
            tris = idx_acc["count"] // 3
            nt += tris
            for c in range(3):
                lo[c] = min(lo[c], pos_acc["min"][c])
                hi[c] = max(hi[c], pos_acc["max"][c])
            mname = doc["materials"][prim["material"]]["name"]
            mat_nodes.setdefault(mname, set()).add(nname)
            if mname not in by_mat:
                by_mat[mname] = [list(pos_acc["min"]), list(pos_acc["max"]), 0]
            else:
                for c in range(3):
                    by_mat[mname][0][c] = min(by_mat[mname][0][c], pos_acc["min"][c])
                    by_mat[mname][1][c] = max(by_mat[mname][1][c], pos_acc["max"][c])
            by_mat[mname][2] += tris
        node_tris[nname] = nt
        total_tris += nt

    return lo, hi, total_tris, node_tris, by_mat, mat_nodes


class TeslaAssetsTest(unittest.TestCase):
    def _verify_tesla_glb(self, path: Path, width_range, height_range):
        self.assertTrue(path.is_file(), f"Missing {path}")
        self.assertLess(path.stat().st_size, 4 * 1024 * 1024, f"{path.name} exceeds 4MB budget")
        doc, binary = _load_glb(path)

        # No mesh quantization; self-contained embedded binary buffer
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsUsed", []))
        self.assertNotIn("KHR_mesh_quantization", doc.get("extensionsRequired", []))
        for buf in doc["buffers"]:
            self.assertNotIn("uri", buf)
        for bv in doc["bufferViews"]:
            self.assertLessEqual(bv.get("byteOffset", 0) + bv["byteLength"], len(binary))

        # Exact 11 interactive + rolling wheel nodes
        node_names = [n.get("name") for n in doc["nodes"]]
        self.assertEqual(node_names, EXPECTED_NODES)

        # Float32 POSITION & NORMAL attributes on every primitive
        for node in doc["nodes"]:
            for prim in doc["meshes"][node["mesh"]]["primitives"]:
                self.assertEqual(prim.get("mode", 4), 4)
                for attr in ("POSITION", "NORMAL"):
                    self.assertIn(attr, prim["attributes"])
                    self.assertEqual(doc["accessors"][prim["attributes"][attr]]["componentType"], 5126)

        lo, hi, total_tris, node_tris, by_mat, mat_nodes = _inspect_vehicle(doc, binary)

        # Triangle budget <= 100k and every cut panel/wheel node has real geometry
        self.assertGreaterEqual(total_tris, 60000, f"{path.name} too low poly: {total_tris}")
        self.assertLessEqual(total_tris, 100000, f"{path.name} exceeds 100k tri budget: {total_tris}")
        for nname in EXPECTED_NODES:
            self.assertGreater(node_tris.get(nname, 0), 100, f"{path.name} node {nname} missing geometry")

        # Normalized 4.50m length, grounded Y=0, centered X/Z, +Z forward
        span = [hi[c] - lo[c] for c in range(3)]
        self.assertAlmostEqual(span[2], 4.50, delta=0.02)
        self.assertAlmostEqual(lo[1], 0.0, delta=0.01)
        self.assertAlmostEqual(lo[0] + hi[0], 0.0, delta=0.02)
        self.assertAlmostEqual(lo[2] + hi[2], 0.0, delta=0.02)
        self.assertTrue(width_range[0] < span[0] < width_range[1], f"{path.name} width={span[0]:.3f}m")
        self.assertTrue(height_range[0] < span[1] < height_range[1], f"{path.name} height={span[1]:.3f}m")

        # Required PBR materials, clearcoat on Paint1Mtl, BLEND on glass, emissiveStrength on lamps
        mats = {m["name"]: m for m in doc["materials"]}
        for req in REQUIRED_MATERIALS:
            self.assertIn(req, mats, f"{path.name} missing material {req}")
        self.assertIn("KHR_materials_clearcoat", mats["Paint1Mtl"].get("extensions", {}))
        self.assertEqual(mats["GlassMtl"].get("alphaMode"), "BLEND")
        self.assertEqual(mats["GlassDarkMtl"].get("alphaMode"), "BLEND")
        for light in ("HeadlightMtl", "TaillightMtl"):
            ext = mats[light].get("extensions", {}).get("KHR_materials_emissive_strength", {})
            self.assertGreater(ext.get("emissiveStrength", 0.0), 1.0)

        # Orientation & component separation: headlights +Z, taillights -Z, calipers stay on body
        self.assertGreater(by_mat["HeadlightMtl"][0][2], 1.40)
        self.assertLess(by_mat["TaillightMtl"][1][2], -1.70)
        self.assertEqual(mat_nodes["CaliperMtl"], {"body"})
        self.assertEqual(mat_nodes["TireMtl"], {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"})
        self.assertEqual(mat_nodes["RimMtl"], {"wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"})
        self.assertGreater(by_mat["RimMtl"][0][1], by_mat["TireMtl"][0][1] + 0.03)
        self.assertLess(by_mat["RimMtl"][1][1], by_mat["TireMtl"][1][1] - 0.03)
        return span

    def test_model3_and_modely_glbs(self):
        m3_span = self._verify_tesla_glb(MODEL3_GLB, (1.92, 2.10), (1.32, 1.46))
        my_span = self._verify_tesla_glb(MODELY_GLB, (1.85, 2.05), (1.48, 1.65))
        # Model Y SUV is distinctly taller than Model 3 sedan
        self.assertGreater(my_span[1], m3_span[1] + 0.10)

    def test_cc_by_attributions_complete(self):
        notices = NOTICES.read_text(encoding="utf-8")
        readme = README.read_text(encoding="utf-8")
        gameplay = GAMEPLAY.read_text(encoding="utf-8")

        expected = [
            (
                MODEL3_LICENSE,
                'This work is based on "Tesla M3 model" '
                "(https://sketchfab.com/3d-models/tesla-m3-model-3a602469d7874d1397efa67182198705) "
                "by wintrez (https://sketchfab.com/wintrez) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
            (
                MODELY_LICENSE,
                'This work is based on "2021 Tesla Model Y" '
                "(https://sketchfab.com/3d-models/2021-tesla-model-y-59e2ead369984b1a85c800ff6cf6789d) "
                "by tonielpro520 (https://sketchfab.com/tonielpro520) "
                "licensed under CC-BY-4.0 (http://creativecommons.org/licenses/by/4.0/)",
            ),
        ]

        for lic_path, credit in expected:
            self.assertTrue(lic_path.is_file(), f"Missing {lic_path}")
            self.assertIn(credit, lic_path.read_text(encoding="utf-8"))
            self.assertIn(credit, notices)
            self.assertIn(credit, readme)
            self.assertIn(credit, gameplay)


if __name__ == "__main__":
    unittest.main()
