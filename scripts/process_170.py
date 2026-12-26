"""Convert the three 1.7 Sketchfab glTF directories, in SU7/458/Model 3 order.
Usage: python3 scripts/process_170.py path/to/gltfpack ultra italia model3
"""

import json, struct, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image
from process_tesla import (
    find_components,
    MATERIALS,
    load_gltf_dir,
    read_accessor,
    build_world_matrices,
)

OUT = Path("app/src/main/assets/models")
CARS = ["XiaomiSU7", "Ferrari458", "TeslaModel3"]


def classify(car, k, m):
    # Node IDs in the credited exports. Never split a connected surface at a bounding plane.
    group = "body"
    if car == 0:
        if 76 <= k <= 92 or k in (262, 264):
            group = "door_f"
        if 218 <= k <= 259:
            group = "wheel"
        role = {
            17: "Paint",
            21: "Headlight",
            24: "Taillight",
            39: "Glass",
            22: "Caliper",
            23: "Caliper",
            33: "Rim",
            34: "Rim",
            35: "Brake",
            36: "Tire",
            37: "Rim",
            3: "TrimBlack",
        }.get(m)
    elif car == 1:
        if k in (24, 26) or 40 <= k <= 54 or 130 <= k <= 154 or 410 <= k <= 432:
            group = "door_f"
        if 28 <= k <= 38:
            group = "hood"
        if k == 172 or 238 <= k <= 256:
            group = "trunk"
        if 56 <= k <= 70 or k >= 434:
            group = "wheel"
        role = {2: "Glass", 3: "Paint", 6: "TrimBlack", 11: "Chrome", 32: "Tire"}.get(m)
        if k < 20:
            role = "Caliper"
        if 56 <= k <= 70:
            role = "Brake"
        if k >= 434 and k != 444:
            role = "Rim"
        if k in (162, 174):
            role = "Headlight"
        if k in (170, 182):
            role = "Taillight"
    else:
        if 160 <= k <= 183:
            group = "trunk"
        if 186 <= k <= 249:
            group = "door_f" if k <= 201 or 220 <= k <= 234 else "door_r"
        if k in (281, 283):
            group = "hood"
        if k >= 286:
            group = "wheel"
        role = {
            8: "Paint",
            9: "Paint",
            48: "Paint",
            49: "Paint",
            38: "Glass",
            39: "GlassDark",
            7: "TrimBlack",
            4: "Chrome",
            17: "Headlight",
            18: "Headlight",
            13: "Taillight",
            44: "Taillight",
        }.get(m)
        if k == 267:
            role = "Headlight"
        if k in (183, 278):
            role = "Taillight"
        if k <= 13:
            role = "Caliper"
        if k >= 286:
            role = {55: "Tire", 56: "Brake"}.get(m, "Rim")
    return group, ("Paint1" if role == "Paint" else role) + "Mtl" if role else None


def convert(car, src, tmp, packer):
    d, b = load_gltf_dir(src)
    name = CARS[car]
    matrices = build_world_matrices(d)
    assert len(matrices) == [299, 475, 301][car]
    for j, image in enumerate(d["images"]):
        im = Image.open(src / image["uri"])
        im.thumbnail((512, 512), Image.Resampling.LANCZOS)
        alpha = "A" in im.getbands() and im.getchannel("A").getextrema()[0] < 255
        image["uri"] = str(j) + (".png" if alpha else ".jpg")
        if alpha:
            im.save(tmp / image["uri"], optimize=True)
        else:
            im.convert("RGB").save(tmp / image["uri"], quality=87, optimize=True)
    roles = {}
    for key, mat in MATERIALS:
        roles[key] = len(d["materials"])
        d["materials"].append(mat)
    groups = {}
    data = bytearray()

    def accessor(a, kind):
        data.extend(bytes(-len(data) % 4))
        raw = a.astype("<u4" if kind == "SCALAR" else "<f4").tobytes()
        views.append(dict(buffer=0, byteOffset=len(data), byteLength=len(raw)))
        data.extend(raw)
        acc.append(
            dict(
                bufferView=len(views) - 1,
                componentType=5125 if kind == "SCALAR" else 5126,
                count=len(a),
                type=kind,
                min=a.min(0).reshape(-1).tolist(),
                max=a.max(0).reshape(-1).tolist(),
            )
        )
        return len(acc) - 1

    views = []
    acc = []
    pieces = []
    for k, node in enumerate(d["nodes"]):
        if "mesh" not in node:
            continue
        if car == 0 and k in (57, 88, 165, 159):
            continue  # blank race number patches and overlapping body variants
        if car == 2 and 164 <= k <= 167:
            continue  # baked plate
        for p in d["meshes"][node["mesh"]]["primitives"]:
            attrs = p["attributes"]
            M = matrices[k][:3].copy()
            if car != 1:
                M[[0, 2]] *= -1
            v = read_accessor(d, b, attrs["POSITION"]) @ M[:, :3].T + M[:, 3]
            n = read_accessor(d, b, attrs["NORMAL"]) @ np.linalg.inv(M[:, :3])
            n /= np.maximum(1e-10, np.linalg.norm(n, axis=1, keepdims=True))
            t = read_accessor(d, b, p["indices"]).astype(int).reshape(-1, 3)
            if np.linalg.det(M[:, :3]) < 0:
                t = t[:, ::-1]
            group, role = classify(car, k, p["material"])
            uv = (
                read_accessor(d, b, attrs["TEXCOORD_0"])
                if "TEXCOORD_0" in attrs and not role
                else None
            )
            material = roles[role] if role else p["material"]
            if car == 0 and k in (162, 177, 181, 183):
                # Isolate the factory wing so aftermarket wings can replace it.
                _, ids = np.unique(v.round(5), axis=0, return_inverse=True)
                wing = np.zeros(len(t), dtype=bool)
                for comp in find_components(ids.flatten()[t], len(v)):
                    if v[t[comp], 1].max() > 0.94 and v[t[comp], 2].max() < -1.85:
                        wing[comp] = True
                if wing.any():
                    pieces.append((v, n, t[wing], uv, "factory_wing", material))
                t = t[~wing]
            if len(t):
                pieces.append((v, n, t, uv, group, material))
    allv = np.vstack([p[0] for p in pieces])
    lo = allv.min(0)
    hi = allv.max(0)
    center = (lo + hi) / 2
    center[1] = lo[1]
    for v, n, t, uv, group, mat in pieces:
        v = (v - center) * 4.5 / (hi[2] - lo[2])
        parts = {group: t}
        if group == "wheel":
            c = v[t].mean(1)
            parts = {
                "wheel_" + axle + side: t[(c[:, 0] * x > 0) & (c[:, 2] * z > 0)]
                for axle, z in [("f", 1), ("r", -1)]
                for side, x in [("l", 1), ("r", -1)]
            }
        elif group.startswith("door"):
            parts = {group + ("l" if v[:, 0].mean() > 0 else "r"): t}
        for g, tris in parts.items():
            if not len(tris):
                continue
            ids, idx = np.unique(tris.flatten(), return_inverse=True)
            a = dict(POSITION=accessor(v[ids], "VEC3"), NORMAL=accessor(n[ids], "VEC3"))
            if uv is not None:
                a["TEXCOORD_0"] = accessor(uv[ids], "VEC2")
            groups.setdefault(g, []).append(
                dict(
                    attributes=a,
                    indices=accessor(idx.flatten(), "SCALAR"),
                    material=mat,
                )
            )
    used = sorted({p["material"] for prims in groups.values() for p in prims})
    d["materials"] = [d["materials"][i] for i in used]
    for prims in groups.values():
        for p in prims:
            p["material"] = used.index(p["material"])

    # Remove texture references superseded by the procedural role materials.
    def textures(obj):
        for key, value in obj.items():
            if isinstance(value, dict):
                if key.endswith("Texture") and "index" in value:
                    yield value
                else:
                    yield from textures(value)

    refs = [ref for mat in d["materials"] for ref in textures(mat)]
    indices = sorted({ref["index"] for ref in refs})
    for ref in refs:
        ref["index"] = indices.index(ref["index"])
    d["textures"] = [d["textures"][i] for i in indices]
    images = sorted({tex["source"] for tex in d["textures"]})
    for tex in d["textures"]:
        tex["source"] = images.index(tex["source"])
    d["images"] = [d["images"][i] for i in images]
    nodes = [dict(name=g, mesh=i) for i, g in enumerate(groups)]
    doc = {
        k: d[k]
        for k in ("asset", "materials", "images", "textures", "samplers")
        if k in d
    }
    doc.update(
        extensionsUsed=sorted(
            set(
                d.get("extensionsUsed", [])
                + ["KHR_materials_clearcoat", "KHR_materials_emissive_strength"]
            )
        ),
        nodes=nodes,
        scene=0,
        scenes=[dict(nodes=list(range(len(nodes))))],
        meshes=[dict(name=g, primitives=p) for g, p in groups.items()],
        accessors=acc,
        bufferViews=views,
        buffers=[dict(uri="data.bin", byteLength=len(data))],
    )
    (tmp / "data.bin").write_bytes(data)
    (tmp / "in.gltf").write_text(json.dumps(doc))
    total = sum(len(p[2]) for p in pieces)
    for lod, target in [("preview", 202000), ("race", 91000)]:
        out = OUT / (name + ("" if lod == "race" and car != 1 else "-" + lod) + ".glb")
        subprocess.run(
            [
                packer,
                "-i",
                tmp / "in.gltf",
                "-o",
                out,
                "-kn",
                "-km",
                "-vp",
                "16",
                "-vtf",
                "-si",
                str(target / total),
                "-sa",
                "-sv",
            ],
            check=True,
        )
        raw = out.read_bytes()
        size = struct.unpack_from("<I", raw, 12)[0]
        j = json.loads(raw[20 : 20 + size])
        print(
            out,
            len(raw),
            sum(
                j["accessors"][p["indices"]]["count"]
                for mesh in j["meshes"]
                for p in mesh["primitives"]
            )
            // 3,
            len(j.get("images", [])),
            flush=True,
        )


if __name__ == "__main__":
    for i, s in enumerate(sys.argv[2:]):
        with tempfile.TemporaryDirectory() as tmp:
            convert(i, Path(s), Path(tmp), sys.argv[1])
