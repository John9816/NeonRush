import json
import struct
from pathlib import Path


def load_glb(path: Path):
    raw = path.read_bytes()
    magic, version, total_len = struct.unpack_from("<III", raw, 0)
    assert (magic, version, total_len) == (0x46546C67, 2, len(raw)), f"Bad GLB header: {path}"
    jlen, jtype = struct.unpack_from("<II", raw, 12)
    assert jtype == 0x4E4F534A, f"Missing JSON chunk: {path}"
    doc = json.loads(raw[20 : 20 + jlen])
    boff = 28 + jlen
    blen, btype = struct.unpack_from("<II", raw, boff - 8)
    assert btype == 0x004E4942, f"Missing BIN chunk: {path}"
    assert boff + blen == len(raw), f"Bad binary chunk size: {path}"
    return doc, raw[boff : boff + blen]


def verify_lod(test, path, parts, images, dimensions):
    """Check both gltfpack's named roots and the quantized mesh children used by cgltf."""
    doc, binary = load_glb(path)
    preview = path.stem.endswith('-preview')
    test.assertLess(path.stat().st_size, (5 if preview else 3) * 1024**2)
    test.assertIn('KHR_mesh_quantization', doc['extensionsRequired'])
    for buf in doc['buffers']:
        test.assertNotIn('uri', buf)
    for view in doc['bufferViews']:
        test.assertLessEqual(view.get('byteOffset', 0) + view['byteLength'], len(binary))
    test.assertEqual(len(doc['images']), images)
    test.assertEqual({t['source'] for t in doc['textures']}, set(range(images)))
    for image in doc['images']:
        test.assertEqual(image['mimeType'], 'image/jpeg')
        view = doc['bufferViews'][image['bufferView']]
        start = view.get('byteOffset', 0)
        data = binary[start:start + view['byteLength']]
        test.assertTrue(data.startswith(b'\xff\xd8') and data.endswith(b'\xff\xd9'))

    roots = [doc['nodes'][i] for i in doc['scenes'][0]['nodes']]
    test.assertCountEqual([r['name'] for r in roots], parts)
    total = 0
    owners = {}
    bounds = {}
    for root in roots:
        name = root['name']
        triangles = 0
        for child in root['children']:
            node = doc['nodes'][child]
            for prim in doc['meshes'][node['mesh']]['primitives']:
                test.assertEqual(prim.get('mode', 4), 4)
                count = doc['accessors'][prim['indices']]['count']
                test.assertEqual(count % 3, 0)
                triangles += count // 3
                pos = doc['accessors'][prim['attributes']['POSITION']]
                normal = doc['accessors'][prim['attributes']['NORMAL']]
                test.assertEqual(pos['componentType'], 5123)
                test.assertEqual(normal['componentType'], 5120)
                test.assertTrue(normal['normalized'])
                test.assertEqual(pos['count'], normal['count'])
                mat = doc['materials'][prim['material']]['name']
                owners.setdefault(mat, set()).add(name)
                for key in ('min', 'max'):
                    point = [x*s+t for x, s, t in zip(pos[key], node['scale'], node['translation'])]
                    for group in ('all', name, mat):
                        bounds.setdefault(group, []).append(point)
        test.assertGreater(triangles, 0, name)
        total += triangles
    low, high = (150000, 250000) if preview else (80000, 100000)
    test.assertTrue(low <= total <= high, total)
    lo = list(map(min, zip(*bounds['all'])))
    hi = list(map(max, zip(*bounds['all'])))
    span = [h-l for h, l in zip(hi, lo)]
    for actual, expected in zip(span, (*dimensions, 4.5)):
        test.assertAlmostEqual(actual, expected, delta=.01)
    for offset in (lo[1], lo[0]+hi[0], lo[2]+hi[2]):
        test.assertAlmostEqual(offset, 0, delta=.01)
    wheels = {p for p in parts if p.startswith('wheel_')}
    for wheel in wheels:
        for x, y, z in bounds[wheel]:
            test.assertGreater(x if wheel.endswith('l') else -x, .5)
            test.assertGreater(z if wheel[-2] == 'f' else -z, .7)
    for mat in ('RimMtl', 'TireMtl', 'BrakeMtl'):
        test.assertEqual(owners[mat], wheels)
    tire_y = [p[1] for p in bounds['TireMtl']]
    rim_y = [p[1] for p in bounds['RimMtl']]
    test.assertGreater(min(rim_y), min(tire_y) + .02)
    test.assertLess(max(rim_y), max(tire_y) - .02)
    test.assertEqual(owners['CaliperMtl'], {'body'})
    test.assertGreater(min(p[2] for p in bounds['HeadlightMtl']), 1.35)
    test.assertLess(max(p[2] for p in bounds['TaillightMtl']), -1.6)
    mats = {m['name']: m for m in doc['materials']}
    test.assertIn('body', owners['Paint1Mtl'])
    test.assertIn('KHR_materials_clearcoat', mats['Paint1Mtl']['extensions'])
    test.assertNotIn('baseColorTexture', mats['Paint1Mtl']['pbrMetallicRoughness'])
    test.assertEqual(mats['GlassMtl']['alphaMode'], 'BLEND')
    if path.stem.startswith('TeslaModel3'):
        test.assertEqual(mats['GlassDarkMtl']['alphaMode'], 'BLEND')
    for light in ('HeadlightMtl', 'TaillightMtl'):
        test.assertGreater(mats[light]['extensions']['KHR_materials_emissive_strength']['emissiveStrength'], 1)
    return span
