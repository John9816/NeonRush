#!/usr/bin/env python3
"""Offline preprocessing & interactive part-splitting pipeline for Xiaomi SU7 GLB.

Reads ~/workspace/neonrush-assets/su7/scene.gltf (plus scene.bin and textures/),
embeds all 18 PNG textures, normalizes into NeonRush game space (length = 4.50m,
+Z forward via 180-deg Y rotation, grounded at Y=0, centered in X and Z), and
splits exact connected components / geometric regions into independent nodes:
  - wheel_fl, wheel_fr, wheel_rl, wheel_rr (Mesh1Mtl tires + Mesh3Mtl rims + Mesh4Mtl discs;
    brake calipers Mesh2Mtl stay stationary on body)
  - door_fl, door_fr, door_rl, door_rr (Paint1Mtl door skins + mirrors + Mesh26Mtl door windows
    + Mesh35Mtl mirror turn signals + Mesh32Mtl mirror glass)
  - hood (Paint1Mtl standalone front hood panel + Mesh65Mtl nose emblem; dark liner added to body)
  - trunk (Paint1Mtl rear decklid panels + Mesh23Mtl rear wordmark; dark liner added to body)
  - body (all remaining chassis, full interior cabin, lights, roof glass, bumpers)

Usage:
    python3 scripts/process_su7.py \
        --input ~/workspace/neonrush-assets/su7/scene.gltf \
        --output app/src/main/assets/models/XiaomiSU7.glb
"""
import argparse
from collections import defaultdict
import copy
import json
from pathlib import Path
import struct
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

WHEEL_MATS = {"Mesh1Mtl", "Mesh3Mtl", "Mesh4Mtl"}


def read_accessor(doc, binary: bytes, acc_idx: int) -> np.ndarray:
    acc = doc["accessors"][acc_idx]
    bv = doc["bufferViews"][acc["bufferView"]]
    dt = np.dtype(COMP_DTYPE[acc["componentType"]])
    nc = TYPE_CNT[acc["type"]]
    cnt = acc["count"]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    stride = bv.get("byteStride", dt.itemsize * nc)
    if stride == dt.itemsize * nc:
        arr = np.frombuffer(binary, dtype=dt, count=cnt * nc, offset=off).reshape(cnt, nc)
    else:
        raw = np.frombuffer(binary, dtype=np.uint8, count=cnt * stride, offset=off).reshape(cnt, stride)
        arr = np.frombuffer(raw[:, : dt.itemsize * nc].tobytes(), dtype=dt).reshape(cnt, nc)
    return arr.astype(np.float64)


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


def find_exact_components(tris: np.ndarray, n_verts: int):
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
    comp_tris = defaultdict(list)
    for ti, t in enumerate(tris):
        comp_tris[find(int(t[0]))].append(ti)
    return list(comp_tris.values())


def make_box_geometry(x0, y0, z0, x1, y1, z1):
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
        np.array(idx, dtype=np.uint32).reshape(-1, 3),
    )


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--input", type=Path, default=Path.home() / "workspace/neonrush-assets/su7/scene.gltf")
    ap.add_argument("--output", type=Path, default=Path("app/src/main/assets/models/XiaomiSU7.glb"))
    args = ap.parse_args()

    src_dir = args.input.parent
    doc = json.loads(args.input.read_text(encoding="utf-8"))
    binary = (src_dir / doc["buffers"][0]["uri"]).read_bytes()
    wmats = build_world_matrices(doc)

    # 1. Decode all primitives into world space
    raw_prims = []
    all_pts = []
    for ni, node in enumerate(doc["nodes"]):
        if "mesh" not in node:
            continue
        m = wmats[ni]
        rot = m[:3, :3]
        nmat = np.linalg.inv(rot).T
        det_neg = np.linalg.det(rot) < 0.0
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            pos_raw = read_accessor(doc, binary, prim["attributes"]["POSITION"])
            nor_raw = read_accessor(doc, binary, prim["attributes"]["NORMAL"])
            uv_raw = read_accessor(doc, binary, prim["attributes"]["TEXCOORD_0"])
            tris = read_accessor(doc, binary, prim["indices"]).astype(np.int64).reshape(-1, 3)
            if det_neg:
                tris = tris[:, [0, 2, 1]]
            wp = pos_raw @ rot.T + m[:3, 3]
            wn = nor_raw @ nmat.T
            wn = wn / np.maximum(np.linalg.norm(wn, axis=1, keepdims=True), 1e-8)
            all_pts.append(wp)
            raw_prims.append(
                {
                    "node_idx": ni,
                    "mat_idx": prim["material"],
                    "mat_name": doc["materials"][prim["material"]].get("name", f"mat_{prim['material']}"),
                    "pos": wp,
                    "nor": wn,
                    "uv": uv_raw,
                    "tris": tris,
                }
            )

    ap_arr = np.vstack(all_pts)
    lo, hi = ap_arr.min(axis=0), ap_arr.max(axis=0)
    scale = TARGET_LENGTH / (hi[2] - lo[2])
    cx, cz = (lo[0] + hi[0]) * 0.5, (lo[2] + hi[2]) * 0.5

    # Normalize to game space (+Z forward via 180-deg Y rotation, Y grounded at 0)
    for rp in raw_prims:
        p, n = rp["pos"], rp["nor"]
        rp["pos"] = np.column_stack([-(p[:, 0] - cx) * scale, (p[:, 1] - lo[1]) * scale, -(p[:, 2] - cz) * scale])
        rp["nor"] = np.column_stack([-n[:, 0], n[:, 1], -n[:, 2]])

    # 2. Classify triangles into structural groups
    group_buckets = defaultdict(lambda: defaultdict(list))

    def push_subset(grp: str, mat_idx: int, rp, tri_indices):
        if len(tri_indices) == 0:
            return
        sub_tris = rp["tris"][tri_indices]
        uniq, inv = np.unique(sub_tris.ravel(), return_inverse=True)
        group_buckets[grp][mat_idx].append(
            (rp["pos"][uniq], rp["nor"][uniq], rp["uv"][uniq], inv.reshape(-1, 3).astype(np.uint32))
        )

    for rp in raw_prims:
        ni = rp["node_idx"]
        mn = rp["mat_name"]
        midx = rp["mat_idx"]
        pos = rp["pos"]
        tris = rp["tris"]
        centers = pos[tris].mean(axis=1)
        assigned = np.full(len(tris), "body", dtype=object)

        # (a) 4 rolling wheels (tires Mesh1Mtl + rims Mesh3Mtl + discs Mesh4Mtl)
        if mn in WHEEL_MATS:
            fl = (centers[:, 0] >= 0.0) & (centers[:, 2] >= 0.0)
            fr = (centers[:, 0] < 0.0) & (centers[:, 2] >= 0.0)
            rl = (centers[:, 0] >= 0.0) & (centers[:, 2] < 0.0)
            rr = (centers[:, 0] < 0.0) & (centers[:, 2] < 0.0)
            assigned[fl] = "wheel_fl"
            assigned[fr] = "wheel_fr"
            assigned[rl] = "wheel_rl"
            assigned[rr] = "wheel_rr"

        # (b) Doors (node 29 Paint1Mtl is strictly the 4 doors + mirrors + door handles)
        elif ni == 29 and mn == "Paint1Mtl":
            comps = find_exact_components(tris, len(pos))
            for tlist in comps:
                cpts = pos[tris[tlist].ravel()]
                clo, chi = cpts.min(axis=0), cpts.max(axis=0)
                mid_x = 0.5 * (clo[0] + chi[0])
                mid_z = 0.5 * (clo[2] + chi[2])
                if mid_z > -0.18:
                    assigned[tlist] = "door_fl" if mid_x > 0.0 else "door_fr"
                else:
                    assigned[tlist] = "door_rl" if mid_x > 0.0 else "door_rr"

        # (c) Door side glass (node 19 Mesh26Mtl has exact standalone components for all 4 door windows)
        elif ni == 19 and mn == "Mesh26Mtl":
            comps = find_exact_components(tris, len(pos))
            for tlist in comps:
                cpts = pos[tris[tlist].ravel()]
                clo, chi = cpts.min(axis=0), cpts.max(axis=0)
                # Front door windows: |x| in [0.58, 0.76], z in [-0.32, 0.65]
                if clo[0] > 0.55 and clo[2] > -0.35 and chi[2] < 0.68:
                    assigned[tlist] = "door_fl"
                elif chi[0] < -0.55 and clo[2] > -0.35 and chi[2] < 0.68:
                    assigned[tlist] = "door_fr"
                # Rear door windows: |x| in [0.55, 0.76], z in [-1.08, -0.28]
                elif clo[0] > 0.55 and clo[2] > -1.08 and chi[2] < -0.25:
                    assigned[tlist] = "door_rl"
                elif chi[0] < -0.55 and clo[2] > -1.08 and chi[2] < -0.25:
                    assigned[tlist] = "door_rr"

        # (d) Side-mirror turn signals (node 22 Mesh35Mtl) & mirror glass (node 25 Mesh32Mtl)
        elif ni == 22 and mn == "Mesh35Mtl":
            assigned[centers[:, 0] > 0.0] = "door_fl"
            assigned[centers[:, 0] < 0.0] = "door_fr"
        elif ni == 25 and mn == "Mesh32Mtl":
            in_mir_l = (centers[:, 0] > 0.78) & (centers[:, 1] > 0.80) & (centers[:, 2] > 0.40) & (centers[:, 2] < 0.66)
            in_mir_r = (centers[:, 0] < -0.78) & (centers[:, 1] > 0.80) & (centers[:, 2] > 0.40) & (centers[:, 2] < 0.66)
            assigned[in_mir_l] = "door_fl"
            assigned[in_mir_r] = "door_fr"

        # (e) Front hood (node 31 Paint1Mtl comp[0]: [-0.74,0.60,0.93]..[0.74,0.85,2.12]) + nose badge (node 5)
        elif ni == 31 and mn == "Paint1Mtl":
            comps = find_exact_components(tris, len(pos))
            for tlist in comps:
                cpts = pos[tris[tlist].ravel()]
                clo, chi = cpts.min(axis=0), cpts.max(axis=0)
                if clo[0] > -0.76 and chi[0] < 0.76 and clo[1] > 0.58 and chi[1] < 0.87 and clo[2] > 0.90 and chi[2] < 2.14:
                    assigned[tlist] = "hood"
        elif ni == 5 and mn == "Mesh65Mtl":
            assigned[:] = "hood"

        # (f) Rear trunk lid (node 30 Paint1Mtl rear decklid components + node 2 Mesh23Mtl rear wordmark)
        elif ni == 30 and mn == "Paint1Mtl":
            comps = find_exact_components(tris, len(pos))
            for tlist in comps:
                cpts = pos[tris[tlist].ravel()]
                clo, chi = cpts.min(axis=0), cpts.max(axis=0)
                if clo[0] > -0.60 and chi[0] < 0.60 and clo[1] > 0.72 and chi[1] < 0.99 and clo[2] > -2.21 and chi[2] < -1.70:
                    assigned[tlist] = "trunk"
        elif ni == 2 and mn == "Mesh23Mtl":
            assigned[:] = "trunk"

        for grp in np.unique(assigned):
            tidx = np.nonzero(assigned == grp)[0]
            push_subset(grp, midx, rp, tidx)

    # Add dark under-hood & under-trunk liner boxes on body using existing dark opaque Mesh72Mtl (idx 22)
    dark_mat_idx = next(i for i, m in enumerate(doc["materials"]) if m.get("name") == "Mesh72Mtl")
    for box_args in [
        (-0.56, 0.24, 0.96, 0.56, 0.59, 1.98),     # dark front frunk liner under hood
        (-0.52, 0.34, -2.08, 0.52, 0.72, -1.64),   # dark rear trunk cargo liner
    ]:
        bp, bn, bu, bi = make_box_geometry(*box_args)
        group_buckets["body"][dark_mat_idx].append((bp, bn, bu, bi))

    # 3. Embed all 18 PNG textures into binary buffer
    bin_chunks = bytearray()
    buffer_views = []
    accessors = []

    def append_bytes(data: bytes, target: int = 0) -> int:
        while len(bin_chunks) % 4 != 0:
            bin_chunks.append(0)
        off = len(bin_chunks)
        bin_chunks.extend(data)
        bv = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
        if target:
            bv["target"] = target
        bv_idx = len(buffer_views)
        buffer_views.append(bv)
        return bv_idx

    new_images = []
    for img in doc.get("images", []):
        img_bytes = (src_dir / img["uri"]).read_bytes()
        bv_idx = append_bytes(img_bytes, 0)
        entry = {"bufferView": bv_idx, "mimeType": img.get("mimeType", "image/png")}
        if "name" in img:
            entry["name"] = img["name"]
        new_images.append(entry)

    # 4. Serialize grouped nodes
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
    meshes = []
    nodes = []
    stats = {}

    for grp in group_order:
        mat_map = group_buckets.get(grp)
        if not mat_map:
            continue
        prims_json = []
        grp_tris = 0
        grp_lo = np.array([1e9, 1e9, 1e9])
        grp_hi = np.array([-1e9, -1e9, -1e9])
        for midx in sorted(mat_map.keys()):
            chunks = mat_map[midx]
            pos_l, nor_l, uv_l, idx_l = [], [], [], []
            v_off = 0
            for p, n, u, t in chunks:
                pos_l.append(p)
                nor_l.append(n)
                uv_l.append(u)
                idx_l.append(t.ravel() + v_off)
                v_off += len(p)
            pos = np.concatenate(pos_l, axis=0).astype(np.float32)
            nor = np.concatenate(nor_l, axis=0).astype(np.float32)
            uv = np.concatenate(uv_l, axis=0).astype(np.float32)
            idx_u32 = np.concatenate(idx_l, axis=0).astype(np.uint32)

            grp_lo = np.minimum(grp_lo, pos.min(axis=0))
            grp_hi = np.maximum(grp_hi, pos.max(axis=0))
            grp_tris += len(idx_u32) // 3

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
            accessors.append({"bufferView": bv_nor, "componentType": 5126, "count": int(len(nor)), "type": "VEC3"})
            bv_uv = append_bytes(uv.tobytes(), 34962)
            acc_uv = len(accessors)
            accessors.append({"bufferView": bv_uv, "componentType": 5126, "count": int(len(uv)), "type": "VEC2"})

            if len(pos) <= 65535:
                idx_arr = idx_u32.astype(np.uint16)
                idx_ct = 5123
            else:
                idx_arr = idx_u32
                idx_ct = 5125
            bv_idx = append_bytes(idx_arr.tobytes(), 34963)
            acc_idx = len(accessors)
            accessors.append({"bufferView": bv_idx, "componentType": idx_ct, "count": int(len(idx_arr)), "type": "SCALAR"})

            prims_json.append(
                {
                    "attributes": {"POSITION": acc_pos, "NORMAL": acc_nor, "TEXCOORD_0": acc_uv},
                    "indices": acc_idx,
                    "material": midx,
                    "mode": 4,
                }
            )
        mesh_idx = len(meshes)
        meshes.append({"name": grp, "primitives": prims_json})
        nodes.append({"name": grp, "mesh": mesh_idx})
        stats[grp] = (grp_tris, grp_lo.round(3).tolist(), grp_hi.round(3).tolist())

    while len(bin_chunks) % 4 != 0:
        bin_chunks.append(0)

    out_doc = {
        "asset": {"version": "2.0", "generator": "NeonRush process_su7.py"},
        "extensionsUsed": ["KHR_materials_emissive_strength"],
        "scene": 0,
        "scenes": [{"name": "XiaomiSU7", "nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": copy.deepcopy(doc["materials"]),
        "textures": doc.get("textures", []),
        "samplers": doc.get("samplers", []),
        "images": new_images,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_chunks)}],
    }

    json_bytes = json.dumps(out_doc, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "
    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_chunks)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
        f.write(json_bytes)
        f.write(struct.pack("<II", len(bin_chunks), 0x004E4942))
        f.write(bin_chunks)

    total_tris = sum(v[0] for v in stats.values())
    print(f"Wrote {args.output} ({args.output.stat().st_size / 1024 / 1024:.2f} MB, {total_tris} tris, {len(nodes)} nodes):")
    for grp, (nt, glo, ghi) in stats.items():
        print(f"  {grp:10s}: tris={nt:6d} lo={glo} hi={ghi}")


if __name__ == "__main__":
    main()
