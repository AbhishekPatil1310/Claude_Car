"""Modelling kit for the original cars. Runs inside Blender (4.2):

    blender -b --python tools/models/baja.py -- out.glb [preview.png view ...]

Everything is authored in game space: +x left, +y up, +z forward, metres,
ground at y = 0. Each object belongs to a part (Body, Steering, WheelL, ...)
and a material whose name native/src/render/car_model.cpp understands.
"""
import json
import math
import struct
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

# name: (linear base colour, metallic, roughness, clearcoat)
MATERIALS = {
    'Paint 1': ((.50, .01, .01), .6, .3, 1),
    'Paint 2': ((.012, .012, .014), .2, .35, .6),
    'Glass': ((.02, .02, .02), 0, .02, 0),
    'Tire': ((.032, .031, .030), 0, .85, 0),
    'Rim Black': ((.045, .045, .048), .7, .38, 0),
    'Rim Silver': ((.55, .55, .56), 1, .28, 0),
    'Chrome': ((.80, .80, .80), 1, .06, 0),
    'Steel': ((.32, .32, .33), 1, .38, 0),
    'Trim': ((.020, .020, .021), 0, .55, 0),
    'Gap': ((.002, .002, .002), 0, .9, 0),
    'Mesh': ((.02, .02, .02), .4, .6, 0),
    'Interior': ((.012, .012, .013), 0, .65, 0),
    'Seat': ((.020, .020, .022), 0, .75, 0),
    'Red': ((.42, .008, .006), 0, .5, 0),
    'Disc': ((.45, .45, .46), 1, .35, 0),
    'Headlight': ((.8, .85, .9), 0, .2, 0),
    'Brakelight': ((.4, .01, .01), 0, .2, 0),
    'Signallight': ((.5, .2, .01), 0, .25, 0),
    'Dashboard': ((.9, .6, .3), 0, .5, 0),
    'Mirror': ((.9, .9, .9), 1, .03, 0),
}
objects = []  # (object, part)


def argv():
    return sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    objects.clear()
    for name, (c, m, r, _) in MATERIALS.items():
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        b = mat.node_tree.nodes['Principled BSDF']
        b.inputs['Base Color'].default_value = (*c, 1)
        b.inputs['Metallic'].default_value = m
        b.inputs['Roughness'].default_value = r


def add(name, verts, faces, mats, part='Body', face_mats=None, sharp=35):
    """New object from raw geometry. mats: one name or a list with face_mats."""
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    for m in [mats] if isinstance(mats, str) else mats:
        me.materials.append(bpy.data.materials[m])
    if face_mats is not None:
        me.polygons.foreach_set('material_index', face_mats)
    me.validate()
    ob = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(ob)
    ob['sharp'] = sharp
    objects.append((ob, part))
    return ob


def apply(ob, mod):
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.modifier_apply(modifier=mod.name)
    return ob


def fix_normals(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def subdivide(ob, levels=2, creases=()):
    """Catmull-Clark. creases: (vertex index a, b, weight)."""
    if creases:
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        lay = bm.edges.layers.float.get('crease_edge') or bm.edges.layers.float.new('crease_edge')
        bm.verts.ensure_lookup_table()
        for a, b, w in creases:
            e = bm.edges.get((bm.verts[a], bm.verts[b]))
            if e:
                e[lay] = w
        bm.to_mesh(ob.data)
        bm.free()
    m = ob.modifiers.new('s', 'SUBSURF')
    m.levels = m.render_levels = levels
    return apply(ob, m)


def bevel(ob, width, segments=3, angle=30):
    m = ob.modifiers.new('b', 'BEVEL')
    m.width, m.segments, m.limit_method = width, segments, 'ANGLE'
    m.angle_limit = math.radians(angle)
    return apply(ob, m)


def cut(ob, tool, keep=False, op='DIFFERENCE'):
    """Boolean. The cutter is consumed unless keep is set."""
    fix_normals(tool)
    m = ob.modifiers.new('c', 'BOOLEAN')
    m.object, m.operation, m.solver, m.material_mode = tool, op, 'EXACT', 'TRANSFER'
    before = len(ob.data.polygons)
    apply(ob, m)
    if len(ob.data.polygons) < before * .3:
        print('WARNING: boolean emptied', ob.name, before, '->', len(ob.data.polygons), tool.name)
    if not keep:
        drop(tool)
    return ob


def drop(ob):
    objects[:] = [(o, p) for o, p in objects if o != ob]
    bpy.data.objects.remove(ob)


def loft(name, rings, mats, face_mat=None, levels=2, crease_ring={}, crease_line={}, cap=True, part='Body', sharp=35):
    """Mirrored body surface. rings[i][j] = (x, y, z): station i from front to
    back, point j from the centre line over the top round to the underside
    centre. face_mat(i, j) picks a material index per control face."""
    n, m = len(rings), len(rings[0])
    v, idx = [], {}
    for i in range(n):
        for j in range(m):
            for s in (1, -1):
                x, y, z = rings[i][j]
                if x == 0 and s < 0:
                    idx[i, j, s] = idx[i, j, 1]
                    continue
                idx[i, j, s] = len(v)
                v.append((x * s, y, z))
    f, fm = [], []
    for i in range(n - 1):
        for j in range(m - 1):
            for s in (1, -1):
                q = [idx[i, j, s], idx[i + 1, j, s], idx[i + 1, j + 1, s], idx[i, j + 1, s]]
                q = list(dict.fromkeys(q))
                if len(q) < 3:
                    continue
                f.append(q if s < 0 else q[::-1])
                fm.append(face_mat(i, j) if face_mat else 0)
    if cap:
        for i in (0, n - 1):  # quads across the car keep the subdivision tidy
            for j in range(m // 2):
                k = m - 1 - j
                if k - 1 < j + 1:
                    break
                for s in (1, -1):
                    q = list(dict.fromkeys([idx[i, j, s], idx[i, j + 1, s], idx[i, k - 1, s], idx[i, k, s]]))
                    if len(q) >= 3:
                        f.append(q if (s > 0) == (i == 0) else q[::-1])
                        fm.append(face_mat(min(i, n - 2), j) if face_mat else 0)
    ob = add(name, v, f, mats, part, fm, sharp)
    cr = []
    for i, w in crease_ring.items():
        for j in range(m - 1):
            for s in (1, -1):
                cr.append((idx[i, j, s], idx[i, j + 1, s], w))
    for j, w in crease_line.items():
        for i in range(n - 1):
            for s in (1, -1):
                cr.append((idx[i, j, s], idx[i + 1, j, s], w))
    fix_normals(ob)
    return subdivide(ob, levels, cr)


def box(c, s, mat, part='Body', r=.01, rot=None, seg=2, name='box'):
    x, y, z = (k / 2 for k in s)
    v = [Vector((a * x, b * y, d * z)) for a in (-1, 1) for b in (-1, 1) for d in (-1, 1)]
    if rot:
        v = [rot @ q for q in v]
    v = [q + Vector(c) for q in v]
    f = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    ob = fix_normals(add(name, v, f, mat, part))
    return bevel(ob, r, seg) if r else ob


def rx(deg):
    return Matrix.Rotation(math.radians(deg), 3, 'X')


def ry(deg):
    return Matrix.Rotation(math.radians(deg), 3, 'Y')


def rz(deg):
    return Matrix.Rotation(math.radians(deg), 3, 'Z')


def frame(d):
    d = Vector(d).normalized()
    u = Vector((0, 1, 0)) if abs(d.y) < .9 else Vector((1, 0, 0))
    a = d.cross(u).normalized()
    return a, d.cross(a).normalized(), d


def lathe(c, axis, profile, mat, part='Body', n=40, name='lathe', closed=False, arc=None, sharp=35):
    """Revolve (along, radius) pairs round an axis through c."""
    a, b, d = frame(axis)
    c = Vector(c)
    m, v, f = len(profile), [], []
    lo, hi = arc or (0, 2 * math.pi)
    steps = n if arc is None else n + 1
    for i in range(steps):
        t = lo + (hi - lo) * i / n
        for h, r in profile:
            v.append(c + d * h + (a * math.cos(t) + b * math.sin(t)) * r)
    for i in range(n):
        k = (i + 1) % steps
        for j in range(m if closed else m - 1):
            l = (j + 1) % m
            f.append((i * m + j, k * m + j, k * m + l, i * m + l))
    ob = add(name, v, f, mat, part, sharp=sharp)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def disc(c, axis, r, depth, mat, part='Body', n=32, bev=.004, name='disc'):
    b = min(bev, depth * .45, r * .45)
    p = [(-depth / 2, 0), (-depth / 2, r - b), (-depth / 2 + b, r), (depth / 2 - b, r), (depth / 2, r - b), (depth / 2, 0)]
    return lathe(c, axis, p, mat, part, n, name)


def smooth_path(pts, n):
    """Catmull-Rom through pts, resampled to n points."""
    p = [Vector(q) for q in pts]
    p = [2 * p[0] - p[1]] + p + [2 * p[-1] - p[-2]]
    out = []
    for i in range(n):
        t = i / (n - 1) * (len(pts) - 1)
        k = min(int(t), len(pts) - 2)
        t -= k
        a, b, c, d = p[k:k + 4]
        out.append(.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out


def sweep(pts, section, mat, part='Body', up=(0, 1, 0), closed=False, cap=True, name='sweep', sharp=35):
    """Extrude a closed 2D section [(side, up), ...] along points."""
    p = [Vector(q) for q in pts]
    n, m, v, f = len(p), len(section), [], []
    for i in range(n):
        a = p[i - 1] if closed or i else p[i]
        b = p[(i + 1) % n] if closed or i < n - 1 else p[i]
        d = (b - a).normalized()
        s = d.cross(Vector(up)).normalized()
        u = s.cross(d)
        for x, y in section:
            v.append(p[i] + s * x + u * y)
    for i in range(n if closed else n - 1):
        k = (i + 1) % n
        for j in range(m):
            l = (j + 1) % m
            f.append((i * m + j, k * m + j, k * m + l, i * m + l))
    if cap and not closed:
        f += [tuple(range(m)), tuple(range((n - 1) * m, n * m))[::-1]]
    return fix_normals(add(name, v, f, mat, part, sharp=sharp))


def circle(r, n=12, sx=1, sy=1):
    return [(r * sx * math.cos(2 * math.pi * i / n), r * sy * math.sin(2 * math.pi * i / n)) for i in range(n)]


def arc(c, r, lo, hi, n=40):
    """Points on a circle in the y-z plane; 0 deg is forward, 90 deg up."""
    return [(c[0], c[1] + r * math.sin(math.radians(lo + (hi - lo) * i / (n - 1))),
             c[2] + r * math.cos(math.radians(lo + (hi - lo) * i / (n - 1)))) for i in range(n)]


def move(ob, m):
    ob.data.transform(m if len(m) == 4 else m.to_4x4())
    return ob


def tube(pts, r, mat, part='Body', n=40, seg=12, name='tube'):
    d = Vector(pts[-1]) - Vector(pts[0])
    up = (1, 0, 0) if abs(d.normalized().x) < .8 else (0, 1, 0)
    return sweep(smooth_path(pts, n) if len(pts) > 2 else pts, circle(r, seg), mat, part, up, name=name)


def mirror(ob):
    """Adds the x-mirrored twin."""
    me = ob.data.copy()
    me.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
    me.flip_normals()
    o = bpy.data.objects.new(ob.name + '_r', me)
    bpy.context.collection.objects.link(o)
    o['sharp'] = ob['sharp']
    objects.append((o, dict((a.name, b) for a, b in objects)[ob.name]))
    return o


def tree_of(*obs):
    v, f = [], []
    for o in obs:
        k = len(v)
        v += [q.co.copy() for q in o.data.vertices]
        f += [[k + i for i in p.vertices] for p in o.data.polygons]
    return BVHTree.FromPolygons(v, f)


def stripe(tree, pts, direction, width, mat, lift=.0012, n=60, name='line', closed=False, smooth=True):
    """Thin ribbon draped on a surface: shut lines, trim, seals. pts are
    projected along direction."""
    d = Vector(direction).normalized()
    path = smooth_path(pts, n) if smooth else [
        Vector(pts[int(t)]).lerp(Vector(pts[min(int(t) + 1, len(pts) - 1)]), t - int(t))
        for t in (i / (n - 1) * (len(pts) - 1) for i in range(n))]
    hit = []
    for p in path:
        h, nrm, _, _ = tree.ray_cast(p - d * 2, d)
        if h is not None:
            hit.append((h, nrm if nrm.dot(d) < 0 else -nrm))
    if len(hit) < 2:
        return None
    v, f = [], []
    for i, (p, nrm) in enumerate(hit):
        a = hit[max(i - 1, 0)][0]
        b = hit[min(i + 1, len(hit) - 1)][0]
        s = (b - a).cross(nrm).normalized() * width / 2
        v += [p + s + nrm * lift, p - s + nrm * lift]
    for i in range(len(hit) - 1):
        f.append((2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2))
    ob = add(name, v, f, mat, sharp=60)
    nv = ob.data.polygons[0].normal
    if nv.dot(hit[0][1]) < 0:
        ob.data.flip_normals()
    return ob


def drape(tree, a, b, direction, mat, lift=.002, n=24, m=8, name='patch'):
    """Surface patch between two curves, projected along direction: lamp
    covers, vents, badges. a and b run the same way."""
    d = Vector(direction).normalized()
    A, B = smooth_path(a, n), smooth_path(b, n)
    v, f = [], []
    for i in range(n):
        for j in range(m):
            p = A[i].lerp(B[i], j / (m - 1))
            h, nrm, _, _ = tree.ray_cast(p - d * 2, d)
            v.append(p if h is None else h + (nrm if nrm.dot(d) < 0 else -nrm) * lift)
    for i in range(n - 1):
        for j in range(m - 1):
            f.append((i * m + j, (i + 1) * m + j, (i + 1) * m + j + 1, i * m + j + 1))
    ob = add(name, v, f, mat, sharp=60)
    if sum((q.normal.dot(d) for q in ob.data.polygons)) > 0:
        ob.data.flip_normals()
    return ob


# --- export -------------------------------------------------------------------
def finish(ob):
    me = ob.data
    me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
    me.set_sharp_from_angle(angle=math.radians(ob['sharp']))
    me.calc_loop_triangles()


def occlusion(points, normals, tree, rays=40, reach=1.1):
    """Ambient occlusion per point: cosine-weighted rays that fade with
    distance, plus the ground plane."""
    out = np.ones(len(points))
    for i, (p, n) in enumerate(zip(points, normals)):
        n = Vector(n)
        a, b, _ = frame(n)
        o = Vector(p) + n * .004
        s = 0
        for k in range(rays):
            u = (k + .5) / rays
            r, t = math.sqrt(u), k * 2.39996323
            d = a * (r * math.cos(t)) + b * (r * math.sin(t)) + n * math.sqrt(1 - u)
            h = tree.ray_cast(o, d, reach)
            if h[0] is not None:
                s += 1 - .75 * h[3] / reach
        out[i] = 1 - s / rays
    return out


def export(path, steering):
    """steering: (position, tilt in degrees) of the wheel; its axis is +y."""
    for o, _ in objects:
        finish(o)
    static = [o for o, p in objects if p == 'Body']
    trees = {p: tree_of(*[o for o, q in objects if q == p]) for p in {q for _, q in objects}}
    if static:
        trees['Steering'] = trees['Body']
    groups = {}
    for ob, part in objects:
        me = ob.data
        L = len(me.loops)
        if not L:
            continue
        co = np.empty(len(me.vertices) * 3)
        me.vertices.foreach_get('co', co)
        vi = np.empty(L, int)
        me.loops.foreach_get('vertex_index', vi)
        nr = np.empty(L * 3)
        me.corner_normals.foreach_get('vector', nr)
        co, nr = co.reshape(-1, 3)[vi], nr.reshape(-1, 3)
        T = len(me.loop_triangles)
        tl, tm = np.empty(T * 3, int), np.empty(T, int)
        me.loop_triangles.foreach_get('loops', tl)
        me.loop_triangles.foreach_get('material_index', tm)
        tl = tl.reshape(-1, 3)
        for k, slot in enumerate(me.materials):
            t = tl[tm == k].ravel()
            if len(t):
                groups.setdefault((part, slot.name), []).append((co[t], nr[t]))
    blob, views, acc, prims = b'', [], [], {}
    mats = sorted({m for _, m in groups})

    def put(a, target, kind):
        nonlocal blob
        blob += b'\0' * (-len(blob) % 4)
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': a.nbytes, 'target': target})
        blob += a.tobytes()
        e = {'bufferView': len(views) - 1, 'componentType': 5125 if kind == 'SCALAR' else 5126, 'count': len(a), 'type': kind}
        if kind == 'VEC3':
            e['min'], e['max'] = a.min(0).tolist(), a.max(0).tolist()
        acc.append(e)
        return len(acc) - 1

    tris = 0
    for (part, mat), chunks in sorted(groups.items()):
        p = np.concatenate([c[0] for c in chunks])
        n = np.concatenate([c[1] for c in chunks])
        key = np.round(np.hstack([p * 20000, n * 400])).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        p, n = p[first], n[first]
        tris += len(inv) // 3
        w = p
        if part == 'Steering':
            m = Matrix.Translation(steering[0]) @ Matrix.Rotation(math.radians(steering[1]), 4, 'X')
            w = np.array([m @ Vector(q) for q in p])
        ao = occlusion(w, n, trees[part])
        uv = np.stack([ao, np.full(len(ao), .5)], 1)
        prims.setdefault(part, []).append({
            'attributes': {'POSITION': put(p.astype('f4'), 34962, 'VEC3'), 'NORMAL': put(n.astype('f4'), 34962, 'VEC3'),
                           'TEXCOORD_0': put(p[:, [2, 1]].astype('f4'), 34962, 'VEC2'),
                           'TEXCOORD_1': put(uv.astype('f4'), 34962, 'VEC2')},
            'indices': put(inv.ravel().astype('u4'), 34963, 'SCALAR'), 'material': mats.index(mat)})
    nodes, meshes = [], []
    for part, pr in prims.items():
        meshes.append({'primitives': pr})
        nd = {'name': 'Part:' + part, 'mesh': len(meshes) - 1}
        if part == 'Steering':
            a = math.radians(steering[1]) / 2
            nd['translation'], nd['rotation'] = list(steering[0]), [math.sin(a), 0, 0, math.cos(a)]
        nodes.append(nd)
    js = {'asset': {'version': '2.0', 'generator': 'carrace tools/models'}, 'scene': 0,
          'scenes': [{'nodes': list(range(len(nodes)))}], 'nodes': nodes, 'meshes': meshes, 'accessors': acc,
          'bufferViews': views, 'buffers': [{'byteLength': len(blob)}],
          'materials': [{'name': m, 'pbrMetallicRoughness': {'baseColorFactor': [*MATERIALS[m][0], 1],
                         'metallicFactor': MATERIALS[m][1], 'roughnessFactor': MATERIALS[m][2]},
                         **({'extensions': {'KHR_materials_clearcoat': {'clearcoatFactor': MATERIALS[m][3]}}} if MATERIALS[m][3] else {})}
                        for m in mats], 'extensionsUsed': ['KHR_materials_clearcoat']}
    j = json.dumps(js).encode()
    j += b' ' * (-len(j) % 4)
    blob += b'\0' * (-len(blob) % 4)
    with open(path, 'wb') as f:
        f.write(struct.pack('<III', 0x46546C67, 2, 28 + len(j) + len(blob)))
        f.write(struct.pack('<II', len(j), 0x4E4F534A) + j + struct.pack('<II', len(blob), 0x004E4942) + blob)
    print(f'{path}: {tris} triangles, {len(blob) / 1e6:.1f} MB')


def preview(path, spec, wheels, eye=(3.6, 1.7, 5.2), target=(0, .75, 0), lens=48, size=(900, 560)):
    """Quick Cycles render, for judging shape only."""
    sc = bpy.context.scene
    for o, _ in objects:
        finish(o)
    for ob, part in list(objects):
        if part.startswith('Wheel') or part.startswith('Brake'):
            for z in wheels['z']:
                c = bpy.data.objects.new('p', ob.data)
                c.location = (wheels['x'] * (1 if part.endswith('L') else -1), wheels['y'], z)
                sc.collection.objects.link(c)
            ob.hide_render = True
        elif part == 'Steering':
            ob.location, ob.rotation_euler = spec[0], (math.radians(spec[1]), 0, 0)
    fl = bpy.data.meshes.new('floor')
    fl.from_pydata([(-30, 0, -30), (-30, 0, 30), (30, 0, 30), (30, 0, -30)], [], [(0, 1, 2, 3)])
    g = bpy.data.materials.new('floor')
    g.use_nodes = True
    g.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.18, .18, .18, 1)
    fl.materials.append(g)
    sc.collection.objects.link(bpy.data.objects.new('floor', fl))
    w = bpy.data.worlds.new('w')
    w.use_nodes = True
    w.node_tree.nodes['Background'].inputs[0].default_value = (.55, .65, .8, 1)
    w.node_tree.nodes['Background'].inputs[1].default_value = .9
    sc.world = w
    s = bpy.data.lights.new('sun', 'SUN')
    s.energy, s.angle = 3.5, .05
    so = bpy.data.objects.new('sun', s)
    so.rotation_mode = 'QUATERNION'
    so.rotation_quaternion = Vector((-.6, -1, -.5)).to_track_quat('-Z', 'Y')
    sc.collection.objects.link(so)
    cd = bpy.data.cameras.new('c')
    cd.lens = lens
    cam = bpy.data.objects.new('c', cd)
    d = (Vector(target) - Vector(eye)).normalized()
    r = d.cross(Vector((0, 1, 0))).normalized()
    u = r.cross(d)
    cam.matrix_world = Matrix(((r.x, u.x, -d.x, eye[0]), (r.y, u.y, -d.y, eye[1]), (r.z, u.z, -d.z, eye[2]), (0, 0, 0, 1)))
    sc.collection.objects.link(cam)
    sc.camera = cam
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = 24
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


VIEWS = {'front': dict(eye=(3.4, 1.75, 5.0)), 'side': dict(eye=(7.5, 1.1, 0), lens=52), 'rear': dict(eye=(3.6, 2.0, -5.0)),
         'top': dict(eye=(.01, 9, .5), lens=55), 'face': dict(eye=(0, 1.0, 7.2), lens=60)}


def main(build, steering, wheels):
    """Command line entry shared by the car scripts."""
    a = argv()
    reset()
    build()
    if len(a) >= 3:
        preview(a[1], steering, wheels, **VIEWS[a[2]])
    else:
        export(a[0], steering)
