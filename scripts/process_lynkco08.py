#!/usr/bin/env python3
"""Offline preprocessing pipeline for Lynk & Co 08 GLB asset.

Reads packed.glb (from raw Lynk & Co 08 glTF), drops interior (INT) node groups,
assigns PBR materials by node hierarchy + geometric rules (preserving Paint1Mtl for
runtime recoloring, separate RimMtl/TireMtl for wheel swapping, emissive headlights
and taillights, and dark semi-transparent GlassMtl), preserves interactive structural
nodes (door_fl, door_fr, door_rl, door_rr, hood, trunk) and splits the 4 rolling
wheels (wheel_fl, wheel_fr, wheel_rl, wheel_rr, keeping calipers on body), adds
dark interior/engine/trunk backing shells so opening panels never reveals holes,
normalizes to game space (length=4.50m, +Z forward, grounded at Y=0, centered in X/Z),
and runs gltfpack with -kn -km -noq into the 80k-120k triangle budget.

Usage:
    python3 scripts/process_lynkco08.py \
        --input ~/workspace/neonrush-assets/lynk08/packed.glb \
        --output app/src/main/assets/models/LynkCo08.glb \
        --gltfpack ~/workspace/tools/gltfpack \
        --simplify 0.50
"""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import numpy as np


TARGET_LENGTH = 4.50

MATERIALS = [
    (
        "Paint1Mtl",
        {
            "name": "Paint1Mtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.85, 0.88, 0.92, 1.0],
                "metallicFactor": 0.25,
                "roughnessFactor": 0.22,
            },
        },
    ),
    (
        "RoofGlossMtl",
        {
            "name": "RoofGlossMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.04, 0.045, 0.055, 1.0],
                "metallicFactor": 0.18,
                "roughnessFactor": 0.14,
            },
        },
    ),
    (
        "GlassMtl",
        {
            "name": "GlassMtl",
            "alphaMode": "BLEND",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.04, 0.06, 0.09, 0.72],
                "metallicFactor": 0.10,
                "roughnessFactor": 0.08,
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
                "roughnessFactor": 0.86,
            },
        },
    ),
    (
        "RimMtl",
        {
            "name": "RimMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.66, 0.69, 0.74, 1.0],
                "metallicFactor": 0.84,
                "roughnessFactor": 0.26,
            },
        },
    ),
    (
        "BrakeMtl",
        {
            "name": "BrakeMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.38, 0.40, 0.44, 1.0],
                "metallicFactor": 0.82,
                "roughnessFactor": 0.35,
            },
        },
    ),
    (
        "CaliperMtl",
        {
            "name": "CaliperMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.72, 0.08, 0.10, 1.0],
                "metallicFactor": 0.35,
                "roughnessFactor": 0.32,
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
                "roughnessFactor": 0.15,
            },
            "emissiveFactor": [0.92, 0.96, 1.0],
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
                "roughnessFactor": 0.18,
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
                "baseColorFactor": [0.06, 0.065, 0.075, 1.0],
                "metallicFactor": 0.08,
                "roughnessFactor": 0.70,
            },
        },
    ),
    (
        "ChromeMtl",
        {
            "name": "ChromeMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.84, 0.87, 0.92, 1.0],
                "metallicFactor": 0.92,
                "roughnessFactor": 0.16,
            },
        },
    ),
]


def load_glb(path: Path):
    raw = path.read_bytes()
    magic, ver, total_len = struct.unpack_from("<III", raw, 0)
    if magic != 0x46546C67 or ver != 2 or total_len != len(raw):
        raise ValueError(f"Invalid GLB header in {path}")
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    if jtype != 0x4E4F534A:
        raise ValueError("Missing JSON chunk")
    doc = json.loads(raw[20 : 20 + jlen])
    bin_off = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, bin_off - 8)
    if btype != 0x004E4942:
        raise ValueError("Missing BIN chunk")
    return doc, raw[bin_off : bin_off + blen]


def node_local_matrix(node):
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
            [2.0 * (xz - wy) * sx, 2.0 * (yz + wx) * sy, (1.0 - 2.0 * (xx + yy)) * sz, t[2]],
            [0.0, 0.0, 0.0, 1.0],
        ],
        dtype=np.float64,
    )


def build_world_matrices(doc):
    nodes = doc["nodes"]
    parents = {}
    for i, node in enumerate(nodes):
        for ch in node.get("children", []):
            parents[ch] = i
    mats, paths = [], []
    for i in range(len(nodes)):
        m = node_local_matrix(nodes[i])
        parts = [nodes[i].get("name", f"node_{i}")]
        cur = i
        while cur in parents:
            cur = parents[cur]
            m = node_local_matrix(nodes[cur]) @ m
            parts.append(nodes[cur].get("name", f"node_{cur}"))
        mats.append(m)
        paths.append("/".join(reversed(parts)))
    return mats, paths


def read_accessor(doc, binary, acc_idx):
    acc = doc["accessors"][acc_idx]
    bv = doc["bufferViews"][acc["bufferView"]]
    comp_map = {
        5120: np.int8,
        5121: np.uint8,
        5122: np.int16,
        5123: np.uint16,
        5125: np.uint32,
        5126: np.float32,
    }
    ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    dt = comp_map[acc["componentType"]]
    itemsize = np.dtype(dt).itemsize * ncomp
    stride = bv.get("byteStride", itemsize)
    offset = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    count = acc["count"]
    if stride == itemsize:
        return np.frombuffer(binary, dtype=dt, count=count * ncomp, offset=offset).reshape(count, ncomp)
    out = np.empty((count, ncomp), dtype=dt)
    for k in range(count):
        out[k] = np.frombuffer(binary, dtype=dt, count=ncomp, offset=offset + k * stride)
    return out


def classify_node(path: str, lo: np.ndarray, hi: np.ndarray):
    """Map each raw node path + world AABB to a PBR material, or None to drop."""
    if any(tok in path for tok in ("/INT_", "_INT_", "/INT/")):
        return None
    segs = path.split("/")
    short = segs[-2] if len(segs) >= 2 else segs[-1]

    # Sunroof group
    if "SR_1_" in path or "/SR_" in path:
        return "GlassMtl"

    # Front / Rear wheel & tire groups
    if "FTires_" in path or "BTires_" in path:
        if any(k in short for k in ("FTires_4_", "BTires_2_")):
            return "TireMtl"
        if any(k in short for k in ("FTires_5_", "BTires_5_")):
            return "BrakeMtl"
        if any(k in short for k in ("FTires_6_", "BTires_0_")):
            return "CaliperMtl"
        return "RimMtl"

    # Rear doors (left / right exterior)
    if "BLDoor_EXT" in path or "BRDoor_EXT" in path:
        if "_16_" in short:
            return "GlassMtl"
        if "_15_" in short or "_14_" in short:
            return "Paint1Mtl"
        return "TrimBlackMtl"

    # Front doors (left / right exterior)
    if "FLDoor_EXT" in path or "FRDoor_EXT" in path:
        if any(k in short for k in ("FLDoor_27_", "FRDoor_22_", "FLDoor_28_", "FRDoor_23_")):
            return "GlassMtl"
        if any(
            k in short
            for k in (
                "FLDoor_25_",
                "FRDoor_20_",
                "FLDoor_26_",
                "FRDoor_21_",
                "FLDoor_20_",
                "FRDoor_15_",
            )
        ):
            return "Paint1Mtl"
        return "TrimBlackMtl"

    # Rear trunk / liftgate exterior
    if "Trunk_EXT" in path:
        if any(k in short for k in ("Trunk_EXT_0_", "Trunk_EXT_1_")):
            return "GlassMtl"
        if any(
            k in short
            for k in (
                "Trunk_EXT_7_",
                "Trunk_EXT_9_",
                "Trunk_EXT_12_",
                "Trunk_EXT_14_",
                "Trunk_EXT_15_",
                "Trunk_EXT_19_",
            )
        ):
            return "TaillightMtl"
        if any(k in short for k in ("Trunk_EXT_13_", "Trunk_EXT_4_")):
            return "Paint1Mtl"
        if any(k in short for k in ("Trunk_EXT_21_", "Trunk_EXT_22_", "Trunk_EXT_10_")):
            return "ChromeMtl"
        return "TrimBlackMtl"

    # Main exterior body group (EXT_127)
    if "EXT_127" in path:
        if any(k in short for k in ("EXT_11_", "EXT_48_", "EXT_6_")):
            return "GlassMtl"
        if any(k in short for k in ("EXT_14_", "EXT_59_", "EXT_53_", "EXT_54_", "EXT_57_")):
            return "Paint1Mtl"
        if any(k in short for k in ("EXT_50_", "EXT_16_", "EXT_31_", "EXT_78_")):
            return "RoofGlossMtl"
        if any(
            k in short
            for k in (
                "EXT_3_",
                "EXT_4_",
                "EXT_12_",
                "EXT_17_",
                "EXT_30_",
                "EXT_32_",
                "EXT_33_",
                "EXT_36_",
                "EXT_37_",
                "EXT_38_",
                "EXT_40_",
                "EXT_41_",
                "EXT_46_",
                "EXT_55_",
                "EXT_56_",
                "EXT_77_",
            )
        ):
            return "HeadlightMtl"
        if any(
            k in short
            for k in (
                "EXT_15_",
                "EXT_42_",
                "EXT_43_",
                "EXT_44_",
                "EXT_45_",
                "EXT_47_",
                "EXT_27_",
                "EXT_28_",
            )
        ):
            return "TaillightMtl"
        if any(k in short for k in ("EXT_9_", "EXT_51_")):
            return "ChromeMtl"
        if lo[1] > 0.93 and hi[1] > 1.25 and -1.25 <= lo[2] and hi[2] <= 1.15 and abs(lo[0]) < 0.72 and abs(hi[0]) < 0.72:
            return "RoofGlossMtl"
        return "TrimBlackMtl"

    return "TrimBlackMtl"


def classify_structural_group(path: str, mat_name: str):
    """Map raw node path to structural interactive group (or 'wheel_split' for FTires/BTires)."""
    segs = path.split("/")
    short = segs[-2] if len(segs) >= 2 else segs[-1]

    if "FLDoor_EXT" in path:
        return "door_fl"
    if "FRDoor_EXT" in path:
        return "door_fr"
    if "BLDoor_EXT" in path:
        return "door_rl"
    if "BRDoor_EXT" in path:
        return "door_rr"
    if "Trunk_EXT" in path:
        return "trunk"
    if "EXT_127" in path and "EXT_59_" in short:
        return "hood"
    if ("FTires_" in path or "BTires_" in path) and mat_name != "CaliperMtl":
        return "wheel_front" if "FTires_" in path else "wheel_rear"
    return "body"


def make_box_geometry(x0, y0, z0, x1, y1, z1):
    """Closed box (12 tris, outward normals) for interior/engine-bay/trunk liner backing."""
    faces = [
        ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
        ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
        ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
        ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
    ]
    pos, nor, uv, idx = [], [], [], []
    base = 0
    for quad, n in faces:
        for v in quad:
            pos.append(v)
            nor.append(n)
            uv.append((0.0, 0.0))
        idx.extend([base, base + 1, base + 2, base, base + 2, base + 3])
        base += 4
    return (
        np.array(pos, dtype=np.float64),
        np.array(nor, dtype=np.float64),
        np.array(uv, dtype=np.float64),
        np.array(idx, dtype=np.uint32),
    )


def write_glb(path: Path, group_buckets: dict):
    """Serialize structural-group -> material buckets into a standard float32 GLB."""
    mat_index = {name: i for i, (name, _) in enumerate(MATERIALS)}
    materials_json = [spec for _, spec in MATERIALS]

    bin_chunks = bytearray()
    buffer_views = []
    accessors = []
    meshes = []
    nodes = []

    def append_bytes(data: bytes, target: int):
        while len(bin_chunks) % 4 != 0:
            bin_chunks.append(0)
        off = len(bin_chunks)
        bin_chunks.extend(data)
        bv_idx = len(buffer_views)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target:
            bv["target"] = target
        buffer_views.append(bv)
        return bv_idx

    group_order = [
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
    for grp in group_order:
        mat_map = group_buckets.get(grp)
        if not mat_map:
            continue
        prims_json = []
        for mat_name, _ in MATERIALS:
            b = mat_map.get(mat_name)
            if not b or len(b["pos"]) == 0:
                continue
            pos = np.concatenate(b["pos"], axis=0).astype(np.float32)
            nor = np.concatenate(b["nor"], axis=0).astype(np.float32)
            uv = np.concatenate(b["uv"], axis=0).astype(np.float32)
            idx = np.concatenate(b["idx"], axis=0).astype(np.uint32)

            bv_pos = append_bytes(pos.tobytes(), 34962)
            acc_pos = len(accessors)
            accessors.append(
                {
                    "bufferView": bv_pos,
                    "componentType": 5126,
                    "count": int(len(pos)),
                    "type": "VEC3",
                    "min": [float(x) for x in pos.min(axis=0)],
                    "max": [float(x) for x in pos.max(axis=0)],
                }
            )

            bv_nor = append_bytes(nor.tobytes(), 34962)
            acc_nor = len(accessors)
            accessors.append(
                {
                    "bufferView": bv_nor,
                    "componentType": 5126,
                    "count": int(len(nor)),
                    "type": "VEC3",
                }
            )

            bv_uv = append_bytes(uv.tobytes(), 34962)
            acc_uv = len(accessors)
            accessors.append(
                {
                    "bufferView": bv_uv,
                    "componentType": 5126,
                    "count": int(len(uv)),
                    "type": "VEC2",
                }
            )

            bv_idx = append_bytes(idx.tobytes(), 34963)
            acc_idx = len(accessors)
            accessors.append(
                {
                    "bufferView": bv_idx,
                    "componentType": 5125,
                    "count": int(len(idx)),
                    "type": "SCALAR",
                }
            )

            prims_json.append(
                {
                    "attributes": {
                        "POSITION": acc_pos,
                        "NORMAL": acc_nor,
                        "TEXCOORD_0": acc_uv,
                    },
                    "indices": acc_idx,
                    "material": mat_index[mat_name],
                    "mode": 4,
                }
            )

        if not prims_json:
            continue
        mesh_idx = len(meshes)
        meshes.append({"name": grp, "primitives": prims_json})
        nodes.append({"name": grp, "mesh": mesh_idx})

    while len(bin_chunks) % 4 != 0:
        bin_chunks.append(0)

    gltf = {
        "asset": {"version": "2.0", "generator": "NeonRush process_lynkco08.py"},
        "extensionsUsed": ["KHR_materials_emissive_strength"],
        "scene": 0,
        "scenes": [{"name": "LynkCo08", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials_json,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_chunks)}],
    }
    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_chunks)
    out = bytearray()
    out.extend(struct.pack("<III", 0x46546C67, 2, total_len))
    out.extend(struct.pack("<II", len(json_bytes), 0x4E4F534A))
    out.extend(json_bytes)
    out.extend(struct.pack("<II", len(bin_chunks), 0x004E4942))
    out.extend(bin_chunks)
    path.write_bytes(bytes(out))


def inspect_glb_summary(path: Path):
    doc, binary = load_glb(path)
    mats, _ = build_world_matrices(doc)
    total_tris = 0
    by_mat = {}
    by_node = {}
    all_pts = []
    for ni, node in enumerate(doc["nodes"]):
        if "mesh" not in node:
            continue
        wm = mats[ni]
        npts = []
        ntris = 0
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            pos = read_accessor(doc, binary, prim["attributes"]["POSITION"]).astype(np.float64)
            wp = (wm @ np.hstack([pos, np.ones((len(pos), 1))]).T).T[:, :3]
            all_pts.append(wp)
            npts.append(wp)
            cnt = doc["accessors"][prim["indices"]]["count"] if "indices" in prim else len(pos)
            tris = cnt // 3
            total_tris += tris
            ntris += tris
            mname = doc["materials"][prim["material"]]["name"]
            by_mat[mname] = by_mat.get(mname, 0) + tris
        if npts:
            arr = np.vstack(npts)
            by_node[node.get("name", f"node_{ni}")] = (ntris, arr.min(axis=0), arr.max(axis=0))
    pts = np.vstack(all_pts)
    lo, hi = pts.min(axis=0), pts.max(axis=0)
    return {
        "size_bytes": path.stat().st_size,
        "total_tris": total_tris,
        "by_mat": by_mat,
        "by_node": by_node,
        "lo": lo,
        "hi": hi,
        "span": hi - lo,
        "extensions_used": doc.get("extensionsUsed", []),
        "extensions_required": doc.get("extensionsRequired", []),
    }


def main():
    parser = argparse.ArgumentParser(description="Process LynkCo08 packed.glb into game-ready LynkCo08.glb")
    parser.add_argument("--input", type=Path, default=Path.home() / "workspace/neonrush-assets/lynk08/packed.glb")
    parser.add_argument("--output", type=Path, default=Path("app/src/main/assets/models/LynkCo08.glb"))
    parser.add_argument("--gltfpack", type=Path, default=Path.home() / "workspace/tools/gltfpack")
    parser.add_argument("--simplify", type=float, default=0.50)
    args = parser.parse_args()

    doc, binary = load_glb(args.input)
    mats, paths = build_world_matrices(doc)

    # Pass 1: collect exterior geometry & compute exact exterior bounds for normalization
    kept_prims = []
    dropped_tris = 0
    all_pts = []

    for ni, node in enumerate(doc["nodes"]):
        if "mesh" not in node:
            continue
        path = paths[ni]
        wm = mats[ni]
        nmat = np.linalg.inv(wm[:3, :3]).T
        det_neg = np.linalg.det(wm[:3, :3]) < 0.0
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            if prim.get("mode", 4) != 4:
                continue
            pos = read_accessor(doc, binary, prim["attributes"]["POSITION"]).astype(np.float64)
            if "indices" in prim:
                idx = read_accessor(doc, binary, prim["indices"]).ravel().astype(np.uint32)
            else:
                idx = np.arange(len(pos), dtype=np.uint32)
            wp = (wm @ np.hstack([pos, np.ones((len(pos), 1))]).T).T[:, :3]
            lo, hi = wp.min(axis=0), wp.max(axis=0)
            mat_name = classify_node(path, lo, hi)
            if mat_name is None:
                dropped_tris += len(idx) // 3
                continue
            grp = classify_structural_group(path, mat_name)

            if "NORMAL" in prim["attributes"]:
                nor = read_accessor(doc, binary, prim["attributes"]["NORMAL"]).astype(np.float64)
                wn = (nmat @ nor.T).T
                nlen = np.linalg.norm(wn, axis=1, keepdims=True)
                wn = np.where(nlen > 1e-12, wn / np.maximum(nlen, 1e-12), np.array([0.0, 1.0, 0.0]))
            else:
                wn = np.zeros_like(wp)
                wn[:, 1] = 1.0

            if "TEXCOORD_0" in prim["attributes"]:
                uv = read_accessor(doc, binary, prim["attributes"]["TEXCOORD_0"]).astype(np.float64)
            else:
                uv = wp[:, [0, 2]] * 0.25 + 0.5

            if det_neg:
                idx = idx.reshape(-1, 3)[:, [0, 2, 1]].ravel()

            all_pts.append(wp)
            kept_prims.append((grp, mat_name, wp, wn, uv, idx))

    all_pts_arr = np.vstack(all_pts)
    lo = all_pts_arr.min(axis=0)
    hi = all_pts_arr.max(axis=0)
    span = hi - lo
    scale = TARGET_LENGTH / span[2]
    cx = 0.5 * (lo[0] + hi[0])
    cz = 0.5 * (lo[2] + hi[2])
    min_y = lo[1]

    def make_mat_bucket():
        return {"pos": [], "nor": [], "uv": [], "idx": [], "vcount": 0}

    group_buckets = defaultdict(lambda: defaultdict(make_mat_bucket))

    def append_to(grp, mat_name, gp, wn, uv, idx):
        b = group_buckets[grp][mat_name]
        b["pos"].append(gp)
        b["nor"].append(wn)
        b["uv"].append(uv)
        b["idx"].append(idx + b["vcount"])
        b["vcount"] += len(gp)

    pre_tris = 0
    for grp, mat_name, wp, wn, uv, idx in kept_prims:
        gp = np.empty_like(wp)
        gp[:, 0] = (wp[:, 0] - cx) * scale
        gp[:, 1] = (wp[:, 1] - min_y) * scale
        gp[:, 2] = (wp[:, 2] - cz) * scale

        if grp in ("wheel_front", "wheel_rear"):
            tris = idx.reshape(-1, 3)
            tri_cx = gp[tris][:, :, 0].mean(axis=1)
            for side_mask, suffix in [(tri_cx >= 0.0, "l"), (tri_cx < 0.0, "r")]:
                t_sub = tris[side_mask]
                if len(t_sub) == 0:
                    continue
                uniq, inv = np.unique(t_sub.ravel(), return_inverse=True)
                wgrp = f"wheel_{'f' if grp == 'wheel_front' else 'r'}{suffix}"
                append_to(wgrp, mat_name, gp[uniq], wn[uniq], uv[uniq], inv.astype(np.uint32))
        else:
            append_to(grp, mat_name, gp, wn, uv, idx)
        pre_tris += len(idx) // 3

    # Add clean dark backing shells on body so opening doors/hood/trunk never shows transparent holes
    for box_args in [
        (-0.68, 0.34, -1.12, 0.68, 1.32, 0.85),   # dark interior cabin bulkhead
        (-0.62, 0.36, 1.02, 0.62, 0.84, 1.96),    # dark under-hood engine bay cover
        (-0.64, 0.42, -1.96, 0.64, 1.18, -1.16),  # dark rear trunk cargo liner
    ]:
        bp, bn, bu, bi = make_box_geometry(*box_args)
        append_to("body", "TrimBlackMtl", bp, bn, bu, bi)

    print(f"Dropped INT triangles : {dropped_tris}")
    print(f"Kept EXT triangles    : {pre_tris}")
    print(f"Normalization scale   : {scale:.6f} (raw span {span.round(4)})")

    with tempfile.TemporaryDirectory() as tmpdir:
        pre_glb = Path(tmpdir) / "LynkCo08-prepack.glb"
        write_glb(pre_glb, group_buckets)

        cmd = [
            str(args.gltfpack),
            "-i",
            str(pre_glb),
            "-o",
            str(args.output),
            "-si",
            f"{args.simplify:.3f}",
            "-sa",
            "-km",
            "-kn",
            "-noq",
        ]
        print("Running:", " ".join(cmd))
        res = subprocess.run(cmd, capture_output=True, text=True, check=True)
        if res.stdout.strip():
            print(res.stdout.strip())
        if res.stderr.strip():
            print(res.stderr.strip())

    summary = inspect_glb_summary(args.output)
    print("\n=== OUTPUT LynkCo08.glb SUMMARY ===")
    print(f"File size     : {summary['size_bytes']:,} bytes ({summary['size_bytes']/1024/1024:.2f} MB)")
    print(f"Total tris    : {summary['total_tris']:,}")
    print(f"Bounds lo     : {summary['lo'].round(4)}")
    print(f"Bounds hi     : {summary['hi'].round(4)}")
    print(f"Bounds span   : {summary['span'].round(4)} m (W x H x L)")
    print(f"Ext used      : {summary['extensions_used']}")
    print(f"Ext required  : {summary['extensions_required']}")
    print("Nodes:")
    for nname, (nt, nlo, nhi) in sorted(summary["by_node"].items()):
        print(f"  {nname:12s}: {nt:6d} tris lo={nlo.round(3)} hi={nhi.round(3)}")
    print("Materials:")
    for mname, count in sorted(summary["by_mat"].items(), key=lambda kv: -kv[1]):
        print(f"  {mname:15s}: {count:6d} tris")


if __name__ == "__main__":
    main()
