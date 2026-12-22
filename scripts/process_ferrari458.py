#!/usr/bin/env python3
"""Offline preprocessing pipeline for Ferrari 458 Italia GLB assets.

Produces two normalized, float32 GLBs ready for NeonRush's GLES 2.0 renderer:
  1. Ferrari458-preview.glb — high-detail workshop showcase model with:
       - 4 independent rolling wheel nodes (wheel_fl/fr/rl/rr, calipers stay on body)
       - Interactive workshop nodes with calibrated hinge pivots:
           * door_fl / door_fr (outer door skin, mirror, side door glass, inner door card)
           * hood (front luggage lid + nose badge; dark frunk liner added to body)
           * trunk (rear glass engine-bay cover; exposes V8 engine underneath)
  2. Ferrari458-race.glb — de-interiorized race LOD (~94k tris) with:
       - 4 independent rolling wheel nodes (wheel_fl/fr/rl/rr)
       - Darkened cabin glass (alpha >= 0.78) + lightweight opaque dark cockpit shell
         (CabinShellMtl) so looking through glass never exposes an empty cabin.

Both models are normalized to:
  - Length = 4.50 m along Z, nose pointing +Z (180-deg Y rotation from raw -Z source)
  - Grounded at Y = 0.0, centered in X and Z
  - Standard float32 POSITION/NORMAL/TEXCOORD_0 (no KHR_mesh_quantization required)

Usage:
    python3 scripts/process_ferrari458.py \
        --preview-in ~/workspace/neonrush-assets/ferrari458/ferrari458-preview.glb \
        --race-in ~/workspace/neonrush-assets/ferrari458/ferrari458-race.glb \
        --license-in ~/workspace/neonrush-assets/ferrari458/license.txt \
        --out-dir app/src/main/assets/models
"""
import argparse
from collections import defaultdict
import copy
import json
from pathlib import Path
import shutil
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

# Materials that belong to the rotating wheel assembly (tires + rims + discs + wheel caps).
# Note: "Tires" in this model is the stationary wheel-well liner (rad > 0.44m) so it stays on body.
# Brake calipers (Paris__red_calipers, Screen_print__caliper) also stay stationary on body.
WHEEL_ROTATING_MATS = {
    "P_Zero__vulcanised_rubber",
    "Rubber__P_Zero",
    "Tyres__lettering",
    "Paris__anthracite",
    "Paris__diamond_cut",
    "Giallo__wheel_enamel",
    "Decal__rim_black",
    "CCM__disc",
}

# Materials that partially overlap wheel bolts/lug nuts (only split inside tight wheel cylinders).
WHEEL_BOLT_MATS = {"metal_chrome", "Decal__polished_nickel", "Interior_dark"}

# Glass materials darkened in race LOD to prevent empty-cabin see-through.
GLASS_MATS = {
    "Automotive__laminated",
    "Safety_glass__4.8_mm",
    "Optical__side_L",
    "Rear_screen__heat_resistant",
}

# Exact material names for headlights and taillights (ensure crisp emissive night presence).
HEADLIGHT_MATS = {"LED_bianco", "Bi-Xenon__glass", "Projector_Glass"}
TAILLIGHT_MATS = {"Rosso_LED", "LED_core"}


def load_glb(path: Path):
    raw = path.read_bytes()
    magic, ver, total_len = struct.unpack_from("<III", raw, 0)
    if magic != 0x46546C67 or ver != 2 or total_len != len(raw):
        raise ValueError(f"Invalid GLB header: {path}")
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    if jtype != 0x4E4F534A:
        raise ValueError(f"Missing JSON chunk: {path}")
    doc = json.loads(raw[20 : 20 + jlen])
    bin_off = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, bin_off - 8)
    if btype != 0x004E4942:
        raise ValueError(f"Missing BIN chunk: {path}")
    return doc, raw[bin_off : bin_off + blen]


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
    """Create a closed axis-aligned box (12 triangles, outward normals)."""
    faces = [
        # +Z
        ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        # -Z
        ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
        # +X
        ([(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], (1, 0, 0)),
        # -X
        ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        # +Y
        ([(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)], (0, 1, 0)),
        # -Y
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
        np.array(pos, dtype=np.float32),
        np.array(nor, dtype=np.float32),
        np.array(uv, dtype=np.float32),
        np.array(idx, dtype=np.uint32),
    )


def make_frustum_cockpit_shell():
    """Opaque dark interior cabin shell sized snugly inside the Ferrari 458 glasshouse.

    Keeps clear of exterior body panels while blocking all see-through angles across
    the windshield, side windows, and rear bulkhead in the de-interiorized race LOD.
    """
    # Lower cabin tub + angled greenhouse dark backing (in normalized 4.50m car-local coords)
    parts = [
        make_box_geometry(-0.62, 0.24, -0.58, 0.62, 0.78, 0.66),
        make_box_geometry(-0.52, 0.72, -0.46, 0.52, 1.02, 0.34),
    ]
    pos = np.concatenate([p[0] for p in parts], axis=0)
    nor = np.concatenate([p[1] for p in parts], axis=0)
    uv = np.concatenate([p[2] for p in parts], axis=0)
    idx_list = []
    off = 0
    for p in parts:
        idx_list.append(p[3] + off)
        off += len(p[0])
    return pos, nor, uv, np.concatenate(idx_list, axis=0)


def process_ferrari(src_path: Path, dst_path: Path, is_race: bool):
    doc, binary = load_glb(src_path)
    wmats = build_world_matrices(doc)

    # 1. Decode all primitives into world space first
    raw_prims = []
    all_pts = []
    for ni, node in enumerate(doc["nodes"]):
        if "mesh" not in node:
            continue
        m = wmats[ni]
        rot = m[:3, :3]
        # Inverse transpose for normals (handles uniform/non-uniform scale)
        nmat = np.linalg.inv(rot).T
        for prim in doc["meshes"][node["mesh"]]["primitives"]:
            pos_raw = read_accessor(doc, binary, prim["attributes"]["POSITION"])
            nor_raw = (
                read_accessor(doc, binary, prim["attributes"]["NORMAL"])
                if "NORMAL" in prim["attributes"]
                else np.tile(np.array([0.0, 1.0, 0.0]), (len(pos_raw), 1))
            )
            uv_raw = (
                read_accessor(doc, binary, prim["attributes"]["TEXCOORD_0"])
                if "TEXCOORD_0" in prim["attributes"]
                else np.zeros((len(pos_raw), 2), dtype=np.float64)
            )
            if "indices" in prim:
                tris = read_accessor(doc, binary, prim["indices"]).astype(np.int64).reshape(-1, 3)
            else:
                tris = np.arange(len(pos_raw), dtype=np.int64).reshape(-1, 3)

            wp = pos_raw @ rot.T + m[:3, 3]
            wn = nor_raw @ nmat.T
            nlen = np.linalg.norm(wn, axis=1, keepdims=True)
            wn = np.divide(wn, np.maximum(nlen, 1e-8))
            all_pts.append(wp)
            raw_prims.append(
                {
                    "mat_idx": prim["material"],
                    "mat_name": doc["materials"][prim["material"]].get("name", f"mat_{prim['material']}"),
                    "pos": wp,
                    "nor": wn,
                    "uv": uv_raw,
                    "tris": tris,
                }
            )

    ap = np.vstack(all_pts)
    lo, hi = ap.min(axis=0), ap.max(axis=0)
    span = hi - lo
    scale = TARGET_LENGTH / span[2]
    cx = (lo[0] + hi[0]) * 0.5
    cz = (lo[2] + hi[2]) * 0.5

    # Normalize to game space: 180-deg Y rotation (raw -Z front -> game +Z front), Y grounded at 0
    for rp in raw_prims:
        p = rp["pos"]
        n = rp["nor"]
        rp["pos"] = np.column_stack([-(p[:, 0] - cx) * scale, (p[:, 1] - lo[1]) * scale, -(p[:, 2] - cz) * scale])
        rp["nor"] = np.column_stack([-n[:, 0], n[:, 1], -n[:, 2]])

    # 2. Measure exact wheel centers from P_Zero__vulcanised_rubber across the 4 quadrants
    tire_pts = np.vstack([rp["pos"] for rp in raw_prims if rp["mat_name"] == "P_Zero__vulcanised_rubber"])
    wheel_pivots = {}
    for wname, xsgn, zsgn in [
        ("wheel_fl", 1.0, 1.0),
        ("wheel_fr", -1.0, 1.0),
        ("wheel_rl", 1.0, -1.0),
        ("wheel_rr", -1.0, -1.0),
    ]:
        mask = (tire_pts[:, 0] * xsgn > 0.35) & (tire_pts[:, 2] * zsgn > 0.35)
        sub = tire_pts[mask]
        center = 0.5 * (sub.min(axis=0) + sub.max(axis=0))
        wheel_pivots[wname] = center

    # 3. Assign each triangle to a structural group:
    #    body | wheel_fl | wheel_fr | wheel_rl | wheel_rr | (preview only: door_fl, door_fr, hood, trunk)
    # group_buckets[group_name][mat_idx] -> list of (pos, nor, uv, tris)
    group_buckets = defaultdict(lambda: defaultdict(list))

    def push_subset(group_name: str, mat_idx: int, rp, tri_indices):
        if len(tri_indices) == 0:
            return
        sub_tris = rp["tris"][tri_indices]
        uniq, inv = np.unique(sub_tris.ravel(), return_inverse=True)
        group_buckets[group_name][mat_idx].append(
            (
                rp["pos"][uniq],
                rp["nor"][uniq],
                rp["uv"][uniq],
                inv.reshape(-1, 3).astype(np.uint32),
            )
        )

    def classify_wheel_quadrant(tri_centers: np.ndarray, tight_cylinder: bool):
        """Return array of group names ('' if not a wheel) for each triangle center."""
        labels = np.full(len(tri_centers), "", dtype=object)
        for wname, wctr in wheel_pivots.items():
            dx = np.abs(tri_centers[:, 0] - wctr[0])
            dy = tri_centers[:, 1] - wctr[1]
            dz = tri_centers[:, 2] - wctr[2]
            rad = np.sqrt(dy * dy + dz * dz)
            if tight_cylinder:
                hit = (dx < 0.16) & (rad < 0.24)
            else:
                hit = (dx < 0.24) & (rad < 0.42)
            labels[hit] = wname
        return labels

    # Door/hood/trunk hinge pivots in normalized car-local space (for preview model)
    interactive_pivots = {
        "door_fl": np.array([0.845, 0.540, 0.705]),
        "door_fr": np.array([-0.845, 0.540, 0.705]),
        "hood": np.array([0.0, 0.805, 0.885]),
        "trunk": np.array([0.0, 1.165, -0.515]),
    }

    for rp in raw_prims:
        mname = rp["mat_name"]
        midx = rp["mat_idx"]
        pos = rp["pos"]
        tris = rp["tris"]
        centers = pos[tris].mean(axis=1)
        ntris = len(tris)
        assigned = np.full(ntris, "body", dtype=object)

        # (a) Wheel splitting (both preview and race)
        if mname in WHEEL_ROTATING_MATS:
            wlab = classify_wheel_quadrant(centers, tight_cylinder=False)
            hit = wlab != ""
            assigned[hit] = wlab[hit]
        elif mname in WHEEL_BOLT_MATS:
            wlab = classify_wheel_quadrant(centers, tight_cylinder=True)
            hit = wlab != ""
            assigned[hit] = wlab[hit]

        # (b) Interactive workshop parts (preview model only)
        if not is_race:
            if mname == "Rosso__natural_clearcoat":
                # Use exact-index connected components to isolate doors, mirrors, and front hood cleanly!
                comps = find_exact_components(tris, len(pos))
                for tlist in comps:
                    cpts = pos[tris[tlist].ravel()]
                    clo, chi = cpts.min(axis=0), cpts.max(axis=0)
                    # Left door (+X) + left mirror housing
                    if clo[0] > 0.73 and clo[1] > 0.20 and chi[1] < 0.92 and clo[2] > -0.58 and chi[2] < 0.75:
                        assigned[tlist] = "door_fl"
                    # Right door (-X) + right mirror housing
                    elif chi[0] < -0.73 and clo[1] > 0.20 and chi[1] < 0.92 and clo[2] > -0.58 and chi[2] < 0.75:
                        assigned[tlist] = "door_fr"
                    # Front hood / frunk lid (exact standalone component: [-0.80,0.54,0.87]..[0.80,0.81,2.14])
                    elif clo[0] > -0.82 and chi[0] < 0.82 and clo[1] > 0.52 and chi[1] < 0.84 and clo[2] > 0.84 and chi[2] < 2.16:
                        assigned[tlist] = "hood"
            elif mname == "Optical__side_L":
                # Side door window glass splits cleanly along X=0
                assigned[(assigned == "body") & (centers[:, 0] > 0.3)] = "door_fl"
                assigned[(assigned == "body") & (centers[:, 0] < -0.3)] = "door_fr"
            elif mname == "02__Ferrari_enamel":
                # Nose Ferrari badge sits on the front hood (Z > 1.7)
                assigned[(assigned == "body") & (centers[:, 2] > 1.70)] = "hood"
            elif mname == "Rear_screen__heat_resistant":
                # Transparent rear engine glass cover
                assigned[assigned == "body"] = "trunk"
            elif mname in {"Lens_surround", "metal_chrome", "Carbon_Fiber", "metal_gray"}:
                # Door handles, mirror stalks, side trim strictly within door envelope (excluding sill/fender)
                in_l = (
                    (assigned == "body")
                    & (centers[:, 0] > 0.76)
                    & (centers[:, 1] > 0.28)
                    & (centers[:, 1] < 0.94)
                    & (centers[:, 2] > -0.52)
                    & (centers[:, 2] < 0.68)
                )
                in_r = (
                    (assigned == "body")
                    & (centers[:, 0] < -0.76)
                    & (centers[:, 1] > 0.28)
                    & (centers[:, 1] < 0.94)
                    & (centers[:, 2] > -0.52)
                    & (centers[:, 2] < 0.68)
                )
                assigned[in_l] = "door_fl"
                assigned[in_r] = "door_fr"
                # Rear glass engine lid surround frame (Lens_surround around Rear_screen__heat_resistant)
                if mname == "Lens_surround":
                    in_hatch_frame = (
                        (assigned == "body")
                        & (np.abs(centers[:, 0]) < 0.53)
                        & (centers[:, 1] > 0.95)
                        & (centers[:, 2] > -1.59)
                        & (centers[:, 2] < -0.50)
                    )
                    assigned[in_hatch_frame] = "trunk"

        for grp in np.unique(assigned):
            tidx = np.nonzero(assigned == grp)[0]
            push_subset(grp, midx, rp, tidx)

    # 4. Prepare materials list (deep copy, tweak emissive lights + race glass + optional CabinShellMtl)
    materials = copy.deepcopy(doc["materials"])
    used_ext = set(doc.get("extensionsUsed", []))
    used_ext.discard("KHR_mesh_quantization")

    for mat in materials:
        mn = mat.get("name", "")
        pbr = mat.setdefault("pbrMetallicRoughness", {})
        if mn in HEADLIGHT_MATS:
            mat["emissiveFactor"] = [0.95, 0.97, 1.0]
            mat.setdefault("extensions", {})["KHR_materials_emissive_strength"] = {"emissiveStrength": 2.4}
            used_ext.add("KHR_materials_emissive_strength")
        elif mn in TAILLIGHT_MATS:
            mat["emissiveFactor"] = [1.0, 0.06, 0.05]
            mat.setdefault("extensions", {})["KHR_materials_emissive_strength"] = {"emissiveStrength": 2.6}
            used_ext.add("KHR_materials_emissive_strength")
        elif is_race and mn in GLASS_MATS:
            # Darken cabin glass in race LOD so no hollow interior is visible
            bf = list(pbr.get("baseColorFactor", [0.03, 0.05, 0.08, 0.30]))
            bf[0] = min(bf[0], 0.025)
            bf[1] = min(bf[1], 0.042)
            bf[2] = min(bf[2], 0.062)
            bf[3] = max(bf[3], 0.78)
            pbr["baseColorFactor"] = bf
            mat["alphaMode"] = "BLEND"

    # Add lightweight dark liner / cabin shell material
    cabin_shell_mat_idx = len(materials)
    materials.append(
        {
            "name": "CabinShellMtl",
            "pbrMetallicRoughness": {
                "baseColorFactor": [0.018, 0.020, 0.026, 1.0],
                "metallicFactor": 0.05,
                "roughnessFactor": 0.85,
            },
        }
    )

    if is_race:
        # Insert opaque dark cockpit shell inside race cabin so glass never reveals an empty void
        sp, sn, su, si = make_frustum_cockpit_shell()
        group_buckets["body"][cabin_shell_mat_idx].append((sp, sn, su, si.reshape(-1, 3)))
    else:
        # Insert dark frunk luggage tub liner beneath the openable front hood on preview model
        fp, fn, fu, fi = make_box_geometry(-0.56, 0.24, 0.94, 0.56, 0.55, 1.94)
        group_buckets["body"][cabin_shell_mat_idx].append((fp, fn, fu, fi.reshape(-1, 3)))

    # 5. Re-pack embedded images cleanly into the new binary buffer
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
        old_bv = doc["bufferViews"][img["bufferView"]]
        start = old_bv.get("byteOffset", 0)
        img_bytes = binary[start : start + old_bv["byteLength"]]
        new_bv = append_bytes(img_bytes, 0)
        entry = {"bufferView": new_bv}
        if "mimeType" in img:
            entry["mimeType"] = img["mimeType"]
        if "name" in img:
            entry["name"] = img["name"]
        new_images.append(entry)

    # 6. Serialize each group into its own node with pivot translation
    all_pivots = {"body": np.zeros(3)}
    all_pivots.update(wheel_pivots)
    if not is_race:
        all_pivots.update(interactive_pivots)

    group_order = ["body", "wheel_fl", "wheel_fr", "wheel_rl", "wheel_rr"]
    if not is_race:
        group_order.extend(["door_fl", "door_fr", "hood", "trunk"])

    meshes = []
    nodes = []
    stats = {}

    for grp in group_order:
        mat_map = group_buckets.get(grp)
        if not mat_map:
            continue
        pivot = all_pivots[grp]
        prims_json = []
        grp_tris = 0
        grp_lo = np.array([1e9, 1e9, 1e9])
        grp_hi = np.array([-1e9, -1e9, -1e9])

        for midx in sorted(mat_map.keys()):
            chunks = mat_map[midx]
            pos_list, nor_list, uv_list, idx_list = [], [], [], []
            v_off = 0
            for p, n, u, t in chunks:
                pos_list.append(p - pivot)
                nor_list.append(n)
                uv_list.append(u)
                idx_list.append(t.ravel() + v_off)
                v_off += len(p)

            pos = np.concatenate(pos_list, axis=0).astype(np.float32)
            nor = np.concatenate(nor_list, axis=0).astype(np.float32)
            uv = np.concatenate(uv_list, axis=0).astype(np.float32)
            idx_u32 = np.concatenate(idx_list, axis=0).astype(np.uint32)

            world_pos = pos + pivot.astype(np.float32)
            grp_lo = np.minimum(grp_lo, world_pos.min(axis=0))
            grp_hi = np.maximum(grp_hi, world_pos.max(axis=0))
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

            if len(pos) <= 65535:
                idx_arr = idx_u32.astype(np.uint16)
                idx_ctype = 5123
            else:
                idx_arr = idx_u32
                idx_ctype = 5125
            bv_idx = append_bytes(idx_arr.tobytes(), 34963)
            acc_idx = len(accessors)
            accessors.append(
                {
                    "bufferView": bv_idx,
                    "componentType": idx_ctype,
                    "count": int(len(idx_arr)),
                    "type": "SCALAR",
                }
            )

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
        node_entry = {"name": grp, "mesh": mesh_idx}
        if np.linalg.norm(pivot) > 1e-6:
            node_entry["translation"] = [float(x) for x in pivot]
        nodes.append(node_entry)
        stats[grp] = (grp_tris, pivot.round(3).tolist(), grp_lo.round(3).tolist(), grp_hi.round(3).tolist())

    while len(bin_chunks) % 4 != 0:
        bin_chunks.append(0)

    out_doc = {
        "asset": {"version": "2.0", "generator": "NeonRush process_ferrari458.py"},
        "scene": 0,
        "scenes": [{"nodes": list(range(len(nodes)))}],
        "nodes": nodes,
        "meshes": meshes,
        "materials": materials,
        "accessors": accessors,
        "bufferViews": buffer_views,
        "buffers": [{"byteLength": len(bin_chunks)}],
    }
    if new_images:
        out_doc["images"] = new_images
    if doc.get("textures"):
        out_doc["textures"] = doc["textures"]
    if doc.get("samplers"):
        out_doc["samplers"] = doc["samplers"]
    if used_ext:
        out_doc["extensionsUsed"] = sorted(used_ext)

    json_bytes = json.dumps(out_doc, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4 != 0:
        json_bytes += b" "

    total_len = 12 + 8 + len(json_bytes) + 8 + len(bin_chunks)
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    with dst_path.open("wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, total_len))
        f.write(struct.pack("<II", len(json_bytes), 0x4E4F534A))
        f.write(json_bytes)
        f.write(struct.pack("<II", len(bin_chunks), 0x004E4942))
        f.write(bin_chunks)

    total_tris = sum(v[0] for v in stats.values())
    print(f"Wrote {dst_path} ({dst_path.stat().st_size / 1024 / 1024:.2f} MB, {total_tris} tris, {len(nodes)} nodes):")
    for grp, (nt, piv, glo, ghi) in stats.items():
        print(f"  {grp:10s}: tris={nt:6d} pivot={piv} lo={glo} hi={ghi}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview-in", required=True, type=Path)
    ap.add_argument("--race-in", required=True, type=Path)
    ap.add_argument("--license-in", required=True, type=Path)
    ap.add_argument("--out-dir", required=True, type=Path)
    args = ap.parse_args()

    process_ferrari(args.preview_in, args.out_dir / "Ferrari458-preview.glb", is_race=False)
    process_ferrari(args.race_in, args.out_dir / "Ferrari458-race.glb", is_race=True)
    shutil.copyfile(args.license_in, args.out_dir / "Ferrari458-LICENSE.txt")
    print(f"Copied license to {args.out_dir / 'Ferrari458-LICENSE.txt'}")


if __name__ == "__main__":
    main()
