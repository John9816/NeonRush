#!/usr/bin/env python3
"""Offline preprocessing pipeline for Tesla Model 3 & Model Y GLB assets.

Reads extracted glTF directories for:
  - Tesla Model 3 ("Tesla M3 model" by wintrez, CC-BY-4.0)
  - Tesla Model Y ("2021 Tesla Model Y" by tonielpro520, CC-BY-4.0)

For each vehicle:
  - Unifies body paint material to Paint1Mtl for runtime recoloring/wraps
  - Separates PBR materials cleanly: GlassMtl, GlassDarkMtl, TireMtl, RimMtl,
    BrakeMtl, CaliperMtl, HeadlightMtl, TaillightMtl, TrimBlackMtl, ChromeMtl,
    InteriorDarkMtl (plus InteriorWoodMtl on Model 3)
  - Drops embedded JPEG/PNG textures already replaced by high-res procedural maps
    (and baked US plates on Model 3 so custom 3D Chinese plates mount cleanly)
  - Splits 11 interactive/rolling nodes:
      body, wheel_fl/fr/rl/rr (calipers stay stationary on body),
      door_fl/fr/rl/rr, hood (frunk), trunk (Model 3 decklid / Model Y hatchback)
  - Adds dark opaque frunk/trunk/cabin inner liners so opening panels never exposes holes
  - Normalizes to game space (length = 4.50 m, +Z forward, grounded at Y = 0, X/Z centered)
  - Simplifies with gltfpack (-sa -km -kn -noq) to <= 100k tris (float32, no quantization)
    for compact APK footprint and crisp close-up silhouette.

Usage:
    python3 -I scripts/process_tesla.py \
        --model3-dir /tmp/tesla_extract_m3 \
        --modely-dir /tmp/tesla_extract_my \
        --gltfpack ~/workspace/tools/gltfpack \
        --out-dir app/src/main/assets/models
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import numpy as np


TARGET_LENGTH = 4.50

COMP_DTYPE = {
    5120: np.int8,
    5121: np.uint8,
    5122: np.int16,
    5123: np.uint16,
    5125: np.uint32,
    5126: np.float32,
}
TYPE_CNT = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}

NODE_ORDER = [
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

MATERIALS = [
    (
        "Paint1Mtl",
        {
            "name": "Paint1Mtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.88, 0.90, 0.93, 1.0],
                "metallicFactor": 0.28,
                "roughnessFactor": 0.18,
            },
            "extensions": {
                "KHR_materials_clearcoat": {
                    "clearcoatFactor": 0.95,
                    "clearcoatRoughnessFactor": 0.06,
                }
            },
        },
    ),
    (
        "GlassMtl",
        {
            "name": "GlassMtl",
            "alphaMode": "BLEND",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.05, 0.08, 0.12, 0.52],
                "metallicFactor": 0.08,
                "roughnessFactor": 0.05,
            },
        },
    ),
    (
        "GlassDarkMtl",
        {
            "name": "GlassDarkMtl",
            "alphaMode": "BLEND",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.025, 0.038, 0.058, 0.78],
                "metallicFactor": 0.10,
                "roughnessFactor": 0.05,
            },
        },
    ),
    (
        "TireMtl",
        {
            "name": "TireMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.055, 0.058, 0.062, 1.0],
                "metallicFactor": 0.0,
                "roughnessFactor": 0.84,
            },
        },
    ),
    (
        "RimMtl",
        {
            "name": "RimMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.72, 0.75, 0.80, 1.0],
                "metallicFactor": 0.88,
                "roughnessFactor": 0.20,
            },
        },
    ),
    (
        "BrakeMtl",
        {
            "name": "BrakeMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.42, 0.44, 0.48, 1.0],
                "metallicFactor": 0.84,
                "roughnessFactor": 0.30,
            },
        },
    ),
    (
        "CaliperMtl",
        {
            "name": "CaliperMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.78, 0.06, 0.08, 1.0],
                "metallicFactor": 0.30,
                "roughnessFactor": 0.24,
            },
        },
    ),
    (
        "HeadlightMtl",
        {
            "name": "HeadlightMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.95, 0.98, 1.0, 1.0],
                "metallicFactor": 0.05,
                "roughnessFactor": 0.12,
            },
            "emissiveFactor": [0.94, 0.97, 1.0],
            "extensions": {
                "KHR_materials_emissive_strength": {"emissiveStrength": 2.2}
            },
        },
    ),
    (
        "TaillightMtl",
        {
            "name": "TaillightMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.85, 0.06, 0.09, 1.0],
                "metallicFactor": 0.05,
                "roughnessFactor": 0.14,
            },
            "emissiveFactor": [1.0, 0.08, 0.10],
            "extensions": {
                "KHR_materials_emissive_strength": {"emissiveStrength": 2.2}
            },
        },
    ),
    (
        "TrimBlackMtl",
        {
            "name": "TrimBlackMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.045, 0.048, 0.056, 1.0],
                "metallicFactor": 0.10,
                "roughnessFactor": 0.62,
            },
        },
    ),
    (
        "ChromeMtl",
        {
            "name": "ChromeMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.86, 0.89, 0.94, 1.0],
                "metallicFactor": 0.94,
                "roughnessFactor": 0.12,
            },
        },
    ),
    (
        "InteriorDarkMtl",
        {
            "name": "InteriorDarkMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.032, 0.035, 0.042, 1.0],
                "metallicFactor": 0.04,
                "roughnessFactor": 0.78,
            },
        },
    ),
    (
        "InteriorWoodMtl",
        {
            "name": "InteriorWoodMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.14, 0.08, 0.04, 1.0],
                "metallicFactor": 0.02,
                "roughnessFactor": 0.56,
            },
        },
    ),
]


def load_gltf_dir(src_dir: Path):
    doc = json.loads((src_dir / "scene.gltf").read_text(encoding="utf-8"))
    bin_bytes = (src_dir / "scene.bin").read_bytes()
    return doc, bin_bytes


def read_accessor(doc, bin_bytes: bytes, acc_idx: int) -> np.ndarray:
    acc = doc["accessors"][acc_idx]
    bv = doc["bufferViews"][acc["bufferView"]]
    dt = np.dtype(COMP_DTYPE[acc["componentType"]])
    nc = TYPE_CNT[acc["type"]]
    cnt = acc["count"]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", dt.itemsize * nc)
    if stride == dt.itemsize * nc:
        arr = np.frombuffer(bin_bytes, dtype=dt, count=cnt * nc, offset=off).reshape(cnt, nc)
    else:
        raw = np.frombuffer(bin_bytes, dtype=np.uint8, count=cnt * stride, offset=off).reshape(cnt, stride)
        arr = np.frombuffer(raw[:, : dt.itemsize * nc].tobytes(), dtype=dt).reshape(cnt, nc)
    arr = arr.astype(np.float64)
    if acc.get("normalized"):
        ct = acc["componentType"]
        if ct == 5120:
            arr = np.maximum(arr / 127.0, -1.0)
        elif ct == 5121:
            arr = arr / 255.0
        elif ct == 5122:
            arr = np.maximum(arr / 32767.0, -1.0)
        elif ct == 5123:
            arr = arr / 65535.0
    return arr


def node_local_matrix(node) -> np.ndarray:
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    t = node.get("translation", [0.0, 0.0, 0.0])
    qx, qy, qz, qw = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    sx, sy, sz = node.get("scale", [1.0, 1.0, 1.0])
    xx, yy, zz = qx * qx, qy * qy, qz * qz
    xy, xz, yz = qx * qy, qx * qz, qy * qz
    wx, wy, wz = qw * qx, qw * qy, qw * qz
    return np.array(
        [
            [(1.0 - 2.0 * (yy + zz)) * sx, 2.0 * (xy - wz) * sy, 2.0 * (xz + wy) * sz, t[0]],
            [2.0 * (xy + wz) * sx, (1.0 - 2.0 * (xx + zz)) * sy, 2.0 * (yz - wx) * sz, t[1]],
            [2.0 * (xz - wy) * sx, 2.0 * (yz + wx) * sz, (1.0 - 2.0 * (xx + yy)) * sz, t[2]],
            [0.0, 0.0, 0.0, 1.0],
        ],
        dtype=np.float64,
    )


def build_world_matrices(doc):
    nodes = doc["nodes"]
    parents = {}
    for i, n in enumerate(nodes):
        for ch in n.get("children", []):
            parents[ch] = i
    mats = []
    for i in range(len(nodes)):
        m = node_local_matrix(nodes[i])
        cur = i
        while cur in parents:
            cur = parents[cur]
            m = node_local_matrix(nodes[cur]) @ m
        mats.append(m)
    return mats


def find_components(tris: np.ndarray, n_verts: int):
    parent = list(range(n_verts))

    def find(x):
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    for a, b, c in tris:
        ra, rb, rc = find(int(a)), find(int(b)), find(int(c))
        if ra != rb:
            parent[ra] = rb
            ra = rb
        if ra != rc:
            parent[ra] = rc
    comps = defaultdict(list)
    for ti, t in enumerate(tris):
        comps[find(int(t[0]))].append(ti)
    return list(comps.values())


def make_box(x0, y0, z0, x1, y1, z1):
    faces = [
        ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
        ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
        ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
        ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
    ]
    pos, nor, idx = [], [], []
    base = 0
    for quad, n in faces:
        for p in quad:
            pos.append(p)
            nor.append(n)
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
        base += 4
    return (
        np.array(pos, dtype=np.float32),
        np.array(nor, dtype=np.float32),
        np.array(idx, dtype=np.uint32),
    )


def compute_global_bounds(doc, bin_bytes, mats):
    gmin = np.array([1e18, 1e18, 1e18], dtype=np.float64)
    gmax = np.array([-1e18, -1e18, -1e18], dtype=np.float64)
    for ni, n in enumerate(doc["nodes"]):
        if "mesh" not in n:
            continue
        M = mats[ni]
        for prim in doc["meshes"][n["mesh"]]["primitives"]:
            pos = read_accessor(doc, bin_bytes, prim["attributes"]["POSITION"])
            wp = pos @ M[:3, :3].T + M[:3, 3]
            gmin = np.minimum(gmin, wp.min(axis=0))
            gmax = np.maximum(gmax, wp.max(axis=0))
    scale = TARGET_LENGTH / (gmax[2] - gmin[2])
    cx = 0.5 * (gmin[0] + gmax[0])
    cy = gmin[1]
    cz = 0.5 * (gmin[2] + gmax[2])
    return scale, cx, cy, cz


def extract_prim_normalized(doc, bin_bytes, prim, M, scale, cx, cy, cz):
    pos = read_accessor(doc, bin_bytes, prim["attributes"]["POSITION"])
    wp = pos @ M[:3, :3].T + M[:3, 3]
    npos = np.column_stack(
        [(wp[:, 0] - cx) * scale, (wp[:, 1] - cy) * scale, (wp[:, 2] - cz) * scale]
    ).astype(np.float32)

    if "NORMAL" in prim["attributes"]:
        nor = read_accessor(doc, bin_bytes, prim["attributes"]["NORMAL"])
        nmat = np.linalg.inv(M[:3, :3]).T
        wn = nor @ nmat.T
        nlen = np.linalg.norm(wn, axis=1, keepdims=True)
        nlen = np.where(nlen < 1e-8, 1.0, nlen)
        nnor = (wn / nlen).astype(np.float32)
    else:
        nnor = np.tile(np.array([0.0, 1.0, 0.0], dtype=np.float32), (len(npos), 1))

    if "indices" in prim:
        idx = read_accessor(doc, bin_bytes, prim["indices"]).astype(np.uint32).reshape(-1, 3)
    else:
        n = (len(npos) // 3) * 3
        idx = np.arange(n, dtype=np.uint32).reshape(-1, 3)

    # Fix inverted normals/winding if node matrix has negative determinant
    if np.linalg.det(M[:3, :3]) < 0.0:
        idx = idx[:, [0, 2, 1]]
        nnor = -nnor

    return npos, nnor, idx


class BucketCollector:
    def __init__(self):
        # buckets[(node_name, mat_name)] -> list of (pos_f32, nor_f32, idx_u32)
        self.buckets = defaultdict(list)

    def add(self, node_name: str, mat_name: str, pos: np.ndarray, nor: np.ndarray, idx: np.ndarray):
        if len(idx) == 0:
            return
        flat = idx.reshape(-1)
        uniq, inv = np.unique(flat, return_inverse=True)
        self.buckets[(node_name, mat_name)].append(
            (pos[uniq].astype(np.float32), nor[uniq].astype(np.float32), inv.astype(np.uint32))
        )

    def add_tris(self, node_name: str, mat_name: str, pos: np.ndarray, nor: np.ndarray, tris: np.ndarray):
        if len(tris) == 0:
            return
        self.add(node_name, mat_name, pos, nor, tris.reshape(-1))

    def total_tris(self) -> int:
        total = 0
        for chunks in self.buckets.values():
            for _, _, ix in chunks:
                total += len(ix) // 3
        return total


def write_glb(collector: BucketCollector, out_path: Path, generator: str):
    used_mats = []
    mat_to_idx = {}
    for mname, mdef in MATERIALS:
        if any(k[1] == mname for k in collector.buckets.keys()):
            mat_to_idx[mname] = len(used_mats)
            used_mats.append(mdef)

    bin_chunks = bytearray()
    buffer_views = []
    accessors = []

    def append_bytes(raw: bytes, target: int):
        while len(bin_chunks) % 4 != 0:
            bin_chunks.append(0)
        off = len(bin_chunks)
        bin_chunks.extend(raw)
        bv_idx = len(buffer_views)
        buffer_views.append(
            {"buffer": 0, "byteOffset": off, "byteLength": len(raw), "target": target}
        )
        return bv_idx

    nodes = []
    meshes = []
    scene_nodes = []

    for node_name in NODE_ORDER:
        prims = []
        for mname, _ in MATERIALS:
            chunks = collector.buckets.get((node_name, mname))
            if not chunks:
                continue
            pos_list, nor_list, idx_list = [], [], []
            v_off = 0
            for p, n, ix in chunks:
                pos_list.append(p)
                nor_list.append(n)
                idx_list.append(ix + v_off)
                v_off += len(p)
            pos_all = np.vstack(pos_list).astype(np.float32)
            nor_all = np.vstack(nor_list).astype(np.float32)
            idx_all = np.concatenate(idx_list).astype(np.uint32)

            p_bv = append_bytes(pos_all.tobytes(), 34962)
            p_acc = len(accessors)
            accessors.append(
                {
                    "bufferView": p_bv,
                    "componentType": 5126,
                    "count": int(len(pos_all)),
                    "type": "VEC3",
                    "min": [float(x) for x in pos_all.min(axis=0)],
                    "max": [float(x) for x in pos_all.max(axis=0)],
                }
            )

            n_bv = append_bytes(nor_all.tobytes(), 34962)
            n_acc = len(accessors)
            accessors.append(
                {
                    "bufferView": n_bv,
                    "componentType": 5126,
                    "count": int(len(nor_all)),
                    "type": "VEC3",
                }
            )

            use_u16 = len(pos_all) <= 65535
            idx_typed = idx_all.astype(np.uint16) if use_u16 else idx_all.astype(np.uint32)
            i_bv = append_bytes(idx_typed.tobytes(), 34963)
            i_acc = len(accessors)
            accessors.append(
                {
                    "bufferView": i_bv,
                    "componentType": 5123 if use_u16 else 5125,
                    "count": int(len(idx_typed)),
                    "type": "SCALAR",
                }
            )

            prims.append(
                {
                    "attributes": {"POSITION": p_acc, "NORMAL": n_acc},
                    "indices": i_acc,
                    "material": mat_to_idx[mname],
                }
            )

        if not prims:
            continue
        mesh_idx = len(meshes)
        meshes.append({"name": f"{node_name}_mesh", "primitives": prims})
        node_idx = len(nodes)
        nodes.append({"name": node_name, "mesh": mesh_idx})
        scene_nodes.append(node_idx)

    while len(bin_chunks) % 4 != 0:
        bin_chunks.append(0)

    ext_used = []
    if any("KHR_materials_clearcoat" in m.get("extensions", {}) for m in used_mats):
        ext_used.append("KHR_materials_clearcoat")
    if any("KHR_materials_emissive_strength" in m.get("extensions", {}) for m in used_mats):
        ext_used.append("KHR_materials_emissive_strength")

    doc = {
        "asset": {"version": "2.0", "generator": generator},
        "scene": 0,
        "scenes": [{"nodes": scene_nodes}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": used_mats,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_chunks)}],
    }
    if ext_used:
        doc["extensionsUsed"] = ext_used

    jbytes = json.dumps(doc, separators=(",", ":")).encode("utf-8")
    while len(jbytes) % 4 != 0:
        jbytes += b" "

    total_len = 12 + 8 + len(jbytes) + 8 + len(bin_chunks)
    header = struct.pack("<III", 0x46546C67, 2, total_len)
    jchunk = struct.pack("<II", len(jbytes), 0x4E4F534A) + jbytes
    bchunk = struct.pack("<II", len(bin_chunks), 0x004E4942) + bytes(bin_chunks)
    out_path.write_bytes(header + jchunk + bchunk)


def run_gltfpack(gltfpack_bin: Path, raw_glb: Path, out_glb: Path, simplify: float):
    cmd = [
        str(gltfpack_bin),
        "-i",
        str(raw_glb),
        "-o",
        str(out_glb),
        "-si",
        f"{simplify:.3f}",
        "-sa",
        "-km",
        "-kn",
        "-noq",
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        raise RuntimeError(f"gltfpack failed ({res.returncode}): {res.stderr}\n{res.stdout}")


def inspect_glb_stats(glb_path: Path):
    raw = glb_path.read_bytes()
    jlen, _ = struct.unpack_from("<II", raw, 12)
    doc = json.loads(raw[20 : 20 + jlen])
    total_tris = 0
    node_tris = {}
    for n in doc.get("nodes", []):
        if "mesh" not in n:
            continue
        t = 0
        for p in doc["meshes"][n["mesh"]]["primitives"]:
            cnt = doc["accessors"][p["indices"]]["count"] if "indices" in p else doc["accessors"][p["attributes"]["POSITION"]]["count"]
            t += cnt // 3
        node_tris[n.get("name", "?")] = t
        total_tris += t
    return total_tris, node_tris, [m.get("name") for m in doc.get("materials", [])], glb_path.stat().st_size


def nearest_wheel_node(cx: float, cz: float) -> str:
    if cx >= 0.0:
        return "wheel_fl" if cz >= 0.0 else "wheel_rl"
    return "wheel_fr" if cz >= 0.0 else "wheel_rr"


def process_model3(src_dir: Path, gltfpack_bin: Path, out_dir: Path):
    doc, bin_bytes = load_gltf_dir(src_dir)
    mats = build_world_matrices(doc)
    scale, cx, cy, cz = compute_global_bounds(doc, bin_bytes, mats)

    # Measured wheel centers in normalized 4.50m coordinates
    wheel_ctrs = [
        ("wheel_fl", np.array([+0.771, 0.352, +1.485])),
        ("wheel_fr", np.array([-0.771, 0.352, +1.485])),
        ("wheel_rl", np.array([+0.771, 0.352, -1.347])),
        ("wheel_rr", np.array([-0.771, 0.352, -1.347])),
    ]

    col = BucketCollector()
    drop_mats = {"White", "LicensePlateText", "LicensePlateRed", "LicensePlateYellow"}

    for ni, n in enumerate(doc["nodes"]):
        if "mesh" not in n:
            continue
        M = mats[ni]
        for prim in doc["meshes"][n["mesh"]]["primitives"]:
            mi = prim.get("material", -1)
            mname = doc["materials"][mi]["name"] if mi >= 0 else ""
            if mname in drop_mats:
                continue

            pos, nor, tris = extract_prim_normalized(doc, bin_bytes, prim, M, scale, cx, cy, cz)
            ctrs = pos[tris].mean(axis=1)

            if mname == "carpaint":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    c = 0.5 * (b0 + b1)
                    # Frunk / hood component
                    if b0[2] > 1.00 and b1[2] > 2.00 and abs(c[0]) < 0.25 and b0[1] > 0.55:
                        col.add_tris("hood", "Paint1Mtl", pos, nor, t_arr)
                    # Front doors + side mirror caps attached to front doors
                    elif b0[2] > -0.24 and b1[2] < 1.05 and b0[0] > 0.70:
                        col.add_tris("door_fl", "Paint1Mtl", pos, nor, t_arr)
                    elif b0[2] > -0.24 and b1[2] < 1.05 and b1[0] < -0.70:
                        col.add_tris("door_fr", "Paint1Mtl", pos, nor, t_arr)
                    # Rear doors
                    elif b0[2] > -1.35 and b1[2] < -0.10 and b0[0] > 0.68 and b1[1] < 1.08:
                        col.add_tris("door_rl", "Paint1Mtl", pos, nor, t_arr)
                    elif b0[2] > -1.35 and b1[2] < -0.10 and b1[0] < -0.68 and b1[1] < 1.08:
                        col.add_tris("door_rr", "Paint1Mtl", pos, nor, t_arr)
                    else:
                        # Main body shell: cleanly split Model 3 rear trunk decklid
                        tc = pos[t_arr].mean(axis=1)
                        # Trunk decklid sits between rear glass (-1.70) and rear bumper (-2.23),
                        # inside |x| < 0.61 and y > 0.76 (or top deck y > 0.96, |x| < 0.65)
                        is_trunk = (
                            (tc[:, 2] < -1.72)
                            & (tc[:, 2] > -2.23)
                            & (np.abs(tc[:, 0]) < 0.62)
                            & (
                                (tc[:, 1] > 0.95)
                                | ((tc[:, 1] > 0.74) & (tc[:, 2] < -2.02) & (np.abs(tc[:, 0]) < 0.50))
                            )
                        )
                        col.add_tris("trunk", "Paint1Mtl", pos, nor, t_arr[is_trunk])
                        col.add_tris("body", "Paint1Mtl", pos, nor, t_arr[~is_trunk])

            elif mname == "TireRubber":
                for wname, wc in wheel_ctrs:
                    mask = (np.sign(ctrs[:, 0]) == np.sign(wc[0])) & (
                        (ctrs[:, 2] >= 0.0) if wc[2] >= 0.0 else (ctrs[:, 2] < 0.0)
                    )
                    col.add_tris(wname, "TireMtl", pos, nor, tris[mask])

            elif mname == "Tire_Rims":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    c = 0.5 * (b0 + b1)
                    span_x = b1[0] - b0[0]
                    span_y = b1[1] - b0[1]
                    wname = nearest_wheel_node(c[0], c[2])
                    # Inner thin disc (span_x < 0.04 and diam ~0.33m) is the brake rotor!
                    if span_x < 0.045 and 0.25 < span_y < 0.40:
                        col.add_tris(wname, "BrakeMtl", pos, nor, t_arr)
                    else:
                        col.add_tris(wname, "RimMtl", pos, nor, t_arr)

            elif mname == "Breaks":
                # Calipers stay stationary on body!
                col.add_tris("body", "CaliperMtl", pos, nor, tris)

            elif mname == "glass":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    c = 0.5 * (b0 + b1)
                    # Front headlight & fog light lenses -> HeadlightMtl
                    if b0[2] > 1.50 and b1[1] < 0.85:
                        col.add_tris("body", "HeadlightMtl", pos, nor, t_arr)
                    # Rear bumper reflector lenses -> TaillightMtl
                    elif b1[2] < -1.95 and b1[1] < 0.50:
                        col.add_tris("body", "TaillightMtl", pos, nor, t_arr)
                    # Side door windows (split cleanly at B-pillar z = -0.175)
                    elif abs(c[0]) > 0.55 and b0[1] > 0.84 and b0[2] < 0.95 and b1[2] > -1.20:
                        tc = pos[t_arr].mean(axis=1)
                        is_front = tc[:, 2] >= -0.175
                        if c[0] > 0:
                            col.add_tris("door_fl", "GlassMtl", pos, nor, t_arr[is_front])
                            col.add_tris("door_rl", "GlassMtl", pos, nor, t_arr[~is_front])
                        else:
                            col.add_tris("door_fr", "GlassMtl", pos, nor, t_arr[is_front])
                            col.add_tris("door_rr", "GlassMtl", pos, nor, t_arr[~is_front])
                    else:
                        col.add_tris("body", "GlassMtl", pos, nor, t_arr)

            elif mname == "glassDark":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    # Rear taillight outer smoked lens -> TaillightMtl
                    if b1[2] < -1.75 and b1[1] < 1.00:
                        col.add_tris("body", "TaillightMtl", pos, nor, t_arr)
                    else:
                        col.add_tris("body", "GlassDarkMtl", pos, nor, t_arr)

            elif mname in ("innerLightMetals", "OrangeLights"):
                col.add_tris("body", "HeadlightMtl", pos, nor, tris)

            elif mname == "RedLight":
                col.add_tris("body", "TaillightMtl", pos, nor, tris)

            elif mname == "innerLights":
                is_front = ctrs[:, 2] > 0.0
                col.add_tris("body", "HeadlightMtl", pos, nor, tris[is_front])
                col.add_tris("body", "TaillightMtl", pos, nor, tris[~is_front])

            elif mname == "Mirror":
                # Side mirror glass attaches to front doors; interior rearview stays on body
                fl_m = (ctrs[:, 0] > 0.72) & (ctrs[:, 2] > 0.45) & (ctrs[:, 2] < 0.85)
                fr_m = (ctrs[:, 0] < -0.72) & (ctrs[:, 2] > 0.45) & (ctrs[:, 2] < 0.85)
                col.add_tris("door_fl", "ChromeMtl", pos, nor, tris[fl_m])
                col.add_tris("door_fr", "ChromeMtl", pos, nor, tris[fr_m])
                col.add_tris("body", "ChromeMtl", pos, nor, tris[~(fl_m | fr_m)])

            elif mname == "Silver":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    c = 0.5 * (b0 + b1)
                    # Side mirror lower chrome trim
                    if abs(c[0]) > 0.78 and 0.50 < c[2] < 0.85 and 0.84 < c[1] < 0.96:
                        col.add_tris("door_fl" if c[0] > 0 else "door_fr", "ChromeMtl", pos, nor, t_arr)
                    # Front door handles
                    elif abs(c[0]) > 0.80 and -0.15 < c[2] < 0.15 and 0.78 < c[1] < 0.90:
                        col.add_tris("door_fl" if c[0] > 0 else "door_fr", "ChromeMtl", pos, nor, t_arr)
                    # Rear door handles
                    elif abs(c[0]) > 0.76 and -1.20 < c[2] < -0.85 and 0.82 < c[1] < 0.94:
                        col.add_tris("door_rl" if c[0] > 0 else "door_rr", "ChromeMtl", pos, nor, t_arr)
                    else:
                        col.add_tris("body", "ChromeMtl", pos, nor, t_arr)

            elif mname == "carBrand":
                # Rear T badge moves with trunk; front T badge moves with hood
                is_front = (ctrs[:, 2] > 1.50) & (np.abs(ctrs[:, 0]) < 0.15)
                is_rear = (ctrs[:, 2] < -1.90) & (np.abs(ctrs[:, 0]) < 0.15)
                col.add_tris("hood", "ChromeMtl", pos, nor, tris[is_front])
                col.add_tris("trunk", "ChromeMtl", pos, nor, tris[is_rear])
                col.add_tris("body", "ChromeMtl", pos, nor, tris[~(is_front | is_rear)])

            elif mname == "BlackWash":
                comps = find_components(tris, len(pos))
                for ctris in comps:
                    t_arr = tris[ctris]
                    vs = pos[t_arr.ravel()]
                    b0, b1 = vs.min(axis=0), vs.max(axis=0)
                    c = 0.5 * (b0 + b1)
                    # Side mirror black housing attaches to front doors
                    if abs(c[0]) > 0.80 and 0.50 < c[2] < 0.82 and 0.85 < c[1] < 1.04:
                        col.add_tris("door_fl" if c[0] > 0 else "door_fr", "TrimBlackMtl", pos, nor, t_arr)
                    else:
                        col.add_tris("body", "TrimBlackMtl", pos, nor, t_arr)

            elif mname == "Wood":
                col.add_tris("body", "InteriorWoodMtl", pos, nor, tris)

            else:
                # Interior materials (GlossyInterior, LightGrayInterior, interiorGray, BlackSuade)
                col.add_tris("body", "InteriorDarkMtl", pos, nor, tris)

    # Add dark frunk & trunk recessed liner boxes on body so opening hood/trunk never reveals holes
    bp, bn, bi = make_box(-0.58, 0.36, 1.15, 0.58, 0.64, 2.02)
    col.add("body", "InteriorDarkMtl", bp, bn, bi)
    tp, tn, ti = make_box(-0.54, 0.48, -2.08, 0.54, 0.90, -1.65)
    col.add("body", "InteriorDarkMtl", tp, tn, ti)

    out_glb = out_dir / "TeslaModel3.glb"
    with tempfile.TemporaryDirectory() as td:
        raw_glb = Path(td) / "model3_raw.glb"
        write_glb(col, raw_glb, "NeonRush process_tesla.py (Model 3)")
        raw_tris = col.total_tris()
        # Target ~88k-94k tris (strictly <= 100k race budget & <= 300k preview budget)
        ratio = min(0.95, 92000.0 / max(1, raw_tris))
        run_gltfpack(gltfpack_bin, raw_glb, out_glb, ratio)
        tris_out, node_tris, mat_names, size_bytes = inspect_glb_stats(out_glb)
        if tris_out > 99500:
            ratio *= 90000.0 / tris_out
            run_gltfpack(gltfpack_bin, raw_glb, out_glb, ratio)
            tris_out, node_tris, mat_names, size_bytes = inspect_glb_stats(out_glb)

    shutil.copyfile(src_dir / "license.txt", out_dir / "TeslaModel3-LICENSE.txt")
    print(f"[Model 3] raw={raw_tris:,} -> out={tris_out:,} tris, size={size_bytes/1024/1024:.2f} MB")
    print(f"  nodes: {node_tris}")
    print(f"  materials: {mat_names}")


def process_modely(src_dir: Path, gltfpack_bin: Path, out_dir: Path):
    doc, bin_bytes = load_gltf_dir(src_dir)
    mats = build_world_matrices(doc)
    scale, cx, cy, cz = compute_global_bounds(doc, bin_bytes, mats)

    wheel_ctrs = [
        ("wheel_fl", np.array([+0.731, 0.377, +1.389])),
        ("wheel_fr", np.array([-0.731, 0.377, +1.389])),
        ("wheel_rl", np.array([+0.731, 0.377, -1.344])),
        ("wheel_rr", np.array([-0.731, 0.377, -1.344])),
    ]

    col = BucketCollector()

    # Exact node-index routing based on measured Model Y scene.gltf hierarchy
    fl_door_nodes = {42, 45, 71, 72, 77}
    fr_door_nodes = {35, 38, 63, 64, 69}
    rl_door_nodes = {46, 74}
    rr_door_nodes = {39, 66}
    hood_nodes = {49}
    trunk_nodes = {40, 48}

    for ni, n in enumerate(doc["nodes"]):
        if "mesh" not in n:
            continue
        M = mats[ni]
        for prim in doc["meshes"][n["mesh"]]["primitives"]:
            mi = prim.get("material", -1)
            mname = doc["materials"][mi]["name"] if mi >= 0 else ""
            pos, nor, tris = extract_prim_normalized(doc, bin_bytes, prim, M, scale, cx, cy, cz)
            ctrs = pos[tris].mean(axis=1)

            if mname == "Carro_Pintura":
                if ni in fl_door_nodes:
                    col.add_tris("door_fl", "Paint1Mtl", pos, nor, tris)
                elif ni in fr_door_nodes:
                    col.add_tris("door_fr", "Paint1Mtl", pos, nor, tris)
                elif ni in rl_door_nodes:
                    col.add_tris("door_rl", "Paint1Mtl", pos, nor, tris)
                elif ni in rr_door_nodes:
                    col.add_tris("door_rr", "Paint1Mtl", pos, nor, tris)
                elif ni in hood_nodes:
                    col.add_tris("hood", "Paint1Mtl", pos, nor, tris)
                elif ni in trunk_nodes:
                    col.add_tris("trunk", "Paint1Mtl", pos, nor, tris)
                else:
                    col.add_tris("body", "Paint1Mtl", pos, nor, tris)

            elif mname == "Carro_Pneu":
                for wname, wc in wheel_ctrs:
                    mask = (np.sign(ctrs[:, 0]) == np.sign(wc[0])) & (
                        (ctrs[:, 2] >= 0.0) if wc[2] >= 0.0 else (ctrs[:, 2] < 0.0)
                    )
                    col.add_tris(wname, "TireMtl", pos, nor, tris[mask])

            elif mname == "Carro_Freio_Disco":
                for wname, wc in wheel_ctrs:
                    mask = (np.sign(ctrs[:, 0]) == np.sign(wc[0])) & (
                        (ctrs[:, 2] >= 0.0) if wc[2] >= 0.0 else (ctrs[:, 2] < 0.0)
                    )
                    col.add_tris(wname, "BrakeMtl", pos, nor, tris[mask])

            elif mname == "Carro_Freio":
                # Calipers stay stationary on body
                col.add_tris("body", "CaliperMtl", pos, nor, tris)

            elif mname == "Carro_Metal_Preto":
                # Separate wheel rim / hub / spoke triangles from wipers & lower intake grille
                in_any = np.zeros(len(ctrs), dtype=bool)
                for wname, wc in wheel_ctrs:
                    dx = np.abs(ctrs[:, 0] - wc[0])
                    ryz = np.hypot(ctrs[:, 1] - wc[1], ctrs[:, 2] - wc[2])
                    m = (dx < 0.165) & (ryz < 0.305)
                    col.add_tris(wname, "RimMtl", pos, nor, tris[m])
                    in_any |= m
                col.add_tris("body", "TrimBlackMtl", pos, nor, tris[~in_any])

            elif mname in ("Carro_Metal_Farol", "Carro_Metal_Farol_1"):
                col.add_tris("body", "HeadlightMtl", pos, nor, tris)

            elif mname in (
                "Carro_Metal_Lanterna_Traseira",
                "Carro_Metal_Vermelho",
                "Carro_Metal_Vermelho_1",
                "Carro_Metal_Vermelho_2",
                "Carro_Metal_Vermelho_3",
                "Carro_Vidro_Vermelho2",
            ):
                # Keep inner tailgate lamp segments moving with hatchback? Keep outer on body,
                # inner trunk lamp (|x| < 0.56, y > 0.90) on trunk so hatchback opens cleanly!
                is_hatch_lamp = (np.abs(ctrs[:, 0]) < 0.54) & (ctrs[:, 1] > 0.90) & (ctrs[:, 2] < -2.02)
                col.add_tris("trunk", "TaillightMtl", pos, nor, tris[is_hatch_lamp])
                col.add_tris("body", "TaillightMtl", pos, nor, tris[~is_hatch_lamp])

            elif mname == "Carro_Vidros2":
                # Classify glass triangles cleanly:
                # 1) Front headlight/fog covers -> HeadlightMtl
                is_hl = (ctrs[:, 2] > 1.55) & (ctrs[:, 1] < 0.96)
                # 2) Rear taillight clear lenses -> TaillightMtl
                is_tl = (ctrs[:, 2] < -1.85) & (ctrs[:, 1] < 1.08) & (ctrs[:, 1] > 0.85)
                rem = ~(is_hl | is_tl)
                # 3) Hatchback rear window -> trunk (GlassDarkMtl)
                is_hatch_glass = rem & (ctrs[:, 2] < -1.28) & (ctrs[:, 1] > 1.05) & (np.abs(ctrs[:, 0]) < 0.61)
                rem &= ~is_hatch_glass
                # 4) Front door windows -> door_fl / door_fr (GlassMtl)
                is_dfl = rem & (ctrs[:, 0] > 0.54) & (ctrs[:, 2] > -0.25) & (ctrs[:, 2] < 0.86) & (ctrs[:, 1] > 1.04) & (ctrs[:, 1] < 1.48)
                is_dfr = rem & (ctrs[:, 0] < -0.54) & (ctrs[:, 2] > -0.25) & (ctrs[:, 2] < 0.86) & (ctrs[:, 1] > 1.04) & (ctrs[:, 1] < 1.48)
                rem &= ~(is_dfl | is_dfr)
                # 5) Rear door windows -> door_rl / door_rr (GlassDarkMtl privacy tint)
                is_drl = rem & (ctrs[:, 0] > 0.54) & (ctrs[:, 2] <= -0.25) & (ctrs[:, 2] > -1.24) & (ctrs[:, 1] > 1.08) & (ctrs[:, 1] < 1.48)
                is_drr = rem & (ctrs[:, 0] < -0.54) & (ctrs[:, 2] <= -0.25) & (ctrs[:, 2] > -1.24) & (ctrs[:, 1] > 1.08) & (ctrs[:, 1] < 1.48)
                rem &= ~(is_drl | is_drr)
                # 6) Panoramic glass roof & rear quarter glass -> GlassDarkMtl; front windshield -> GlassMtl
                is_roof_or_rear = rem & ((ctrs[:, 1] > 1.42) | (ctrs[:, 2] < -0.30))
                is_windshield = rem & ~is_roof_or_rear

                col.add_tris("body", "HeadlightMtl", pos, nor, tris[is_hl])
                col.add_tris("body", "TaillightMtl", pos, nor, tris[is_tl])
                col.add_tris("trunk", "GlassDarkMtl", pos, nor, tris[is_hatch_glass])
                col.add_tris("door_fl", "GlassMtl", pos, nor, tris[is_dfl])
                col.add_tris("door_fr", "GlassMtl", pos, nor, tris[is_dfr])
                col.add_tris("door_rl", "GlassDarkMtl", pos, nor, tris[is_drl])
                col.add_tris("door_rr", "GlassDarkMtl", pos, nor, tris[is_drr])
                col.add_tris("body", "GlassDarkMtl", pos, nor, tris[is_roof_or_rear])
                col.add_tris("body", "GlassMtl", pos, nor, tris[is_windshield])

            elif mname == "Carro_Cromado":
                # Front emblem on hood, rear emblem on hatchback trunk
                is_front = ctrs[:, 2] > 1.50
                is_rear = ctrs[:, 2] < -1.50
                col.add_tris("hood", "ChromeMtl", pos, nor, tris[is_front])
                col.add_tris("trunk", "ChromeMtl", pos, nor, tris[is_rear])
                col.add_tris("body", "ChromeMtl", pos, nor, tris[~(is_front | is_rear)])

            elif mname == "Carro_Espelhos":
                fl_m = ctrs[:, 0] > 0.55
                fr_m = ctrs[:, 0] < -0.55
                col.add_tris("door_fl", "ChromeMtl", pos, nor, tris[fl_m])
                col.add_tris("door_fr", "ChromeMtl", pos, nor, tris[fr_m])
                col.add_tris("body", "ChromeMtl", pos, nor, tris[~(fl_m | fr_m)])

            elif mname == "Carro_Plastico_Brilho_1":
                # Panoramic dark glass roof panel & rear black trim
                is_roof = ctrs[:, 1] > 1.38
                col.add_tris("body", "GlassDarkMtl", pos, nor, tris[is_roof])
                col.add_tris("body", "TrimBlackMtl", pos, nor, tris[~is_roof])

            elif mname in ("Carro_Plastico", "Carro_Plastico_Brilho"):
                if ni in fl_door_nodes:
                    col.add_tris("door_fl", "TrimBlackMtl", pos, nor, tris)
                elif ni in fr_door_nodes:
                    col.add_tris("door_fr", "TrimBlackMtl", pos, nor, tris)
                elif ni in rl_door_nodes:
                    col.add_tris("door_rl", "TrimBlackMtl", pos, nor, tris)
                elif ni in rr_door_nodes:
                    col.add_tris("door_rr", "TrimBlackMtl", pos, nor, tris)
                else:
                    col.add_tris("body", "TrimBlackMtl", pos, nor, tris)

            elif mname == "Carro_Interno":
                col.add_tris("body", "InteriorDarkMtl", pos, nor, tris)

            else:
                col.add_tris("body", "TrimBlackMtl", pos, nor, tris)

    # Add opaque dark cabin backing shell + frunk & hatchback cargo liners so opening doors/frunk/hatch never shows voids
    cp, cn, ci = make_box(-0.66, 0.42, -1.25, 0.66, 1.24, 0.92)
    col.add("body", "InteriorDarkMtl", cp, cn, ci)
    fp, fn, fi = make_box(-0.56, 0.44, 1.15, 0.56, 0.78, 2.02)
    col.add("body", "InteriorDarkMtl", fp, fn, fi)
    tp, tn, ti = make_box(-0.56, 0.52, -2.06, 0.56, 0.96, -1.24)
    col.add("body", "InteriorDarkMtl", tp, tn, ti)

    out_glb = out_dir / "TeslaModelY.glb"
    with tempfile.TemporaryDirectory() as td:
        raw_glb = Path(td) / "modely_raw.glb"
        write_glb(col, raw_glb, "NeonRush process_tesla.py (Model Y)")
        raw_tris = col.total_tris()
        # Target ~88k-95k tris (strictly <= 100k race budget & <= 300k preview budget)
        ratio = min(0.95, 91000.0 / max(1, raw_tris))
        run_gltfpack(gltfpack_bin, raw_glb, out_glb, ratio)
        tris_out, node_tris, mat_names, size_bytes = inspect_glb_stats(out_glb)
        if tris_out > 99500:
            ratio *= 89000.0 / tris_out
            run_gltfpack(gltfpack_bin, raw_glb, out_glb, ratio)
            tris_out, node_tris, mat_names, size_bytes = inspect_glb_stats(out_glb)

    shutil.copyfile(src_dir / "license.txt", out_dir / "TeslaModelY-LICENSE.txt")
    print(f"[Model Y] raw={raw_tris:,} -> out={tris_out:,} tris, size={size_bytes/1024/1024:.2f} MB")
    print(f"  nodes: {node_tris}")
    print(f"  materials: {mat_names}")


def main():
    ap = argparse.ArgumentParser(description="Process Tesla Model 3 & Model Y into NeonRush GLBs")
    ap.add_argument("--model3-dir", type=Path, required=True)
    ap.add_argument("--modely-dir", type=Path, required=True)
    ap.add_argument("--gltfpack", type=Path, required=True)
    ap.add_argument("--out-dir", type=Path, required=True)
    args = ap.parse_args()

    args.out_dir.mkdir(parents=True, exist_ok=True)
    process_model3(args.model3_dir, args.gltfpack, args.out_dir)
    process_modely(args.modely_dir, args.gltfpack, args.out_dir)


if __name__ == "__main__":
    main()
