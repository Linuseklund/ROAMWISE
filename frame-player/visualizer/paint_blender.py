#!/usr/bin/env python3
"""
Tjock färg som rinner ner över en vägg, renderad fotorealistiskt i Blender (Cycles), i takt till musiken.

  python3 paint_blender.py låt.m4a film.mp4
  python3 paint_blender.py låt.m4a prov.mp4 --start 60 --seconds 10
  python3 paint_blender.py låt.m4a film.mp4 --upscale 3840x2160 --maxrate 8M

Flödet simuleras som i paint.py: en tunn film av seg färg som tyngdkraften drar ner,
med hällningar som utlöses av musikens anslag och en kulör per frekvensband. Varje bildruta
förs sedan in i Blender. Väggen blir ett tätt nät som buktar ut där färgen är tjock, och
färg, tjocklek och fina flytränder ligger i bildtexturer. Ljuset kommer från en studiomiljö
(HDRI) och ljuslådor. Cycles ger då riktiga reflexer, skuggor och djup, med lätt skärpedjup
från en kamera som står något snett mot väggen.

Kräver: Python 3 med bpy (pip install bpy), numpy, scipy, opencv-python-headless, ffmpeg.
"""
import argparse
import os
import pickle
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

import cv2
import numpy as np
from scipy.ndimage import gaussian_filter

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from balls import SR, analyze, load_audio  # noqa: E402
from particles import envelopes  # noqa: E402
from paint import Sim, make_pours, make_wet, K_FLOW  # noqa: E402

WALL_W, WALL_H = 3.9, 2.2       # väggens storlek i meter (lite större än bilden)
MX, MY = 640, 362               # nätets upplösning (hörn)
THICK = 0.07                    # meter per tjockleksenhet i simuleringen
IW, IH = 1920, 1082             # texturernas upplösning


def build_scene(W, H, samples, threads):
    import bpy
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    cy = sc.cycles
    cy.device = 'CPU'
    cy.samples = samples
    cy.use_adaptive_sampling = True
    cy.adaptive_threshold = 0.02
    cy.use_denoising = True
    try:
        cy.denoiser = 'OPENIMAGEDENOISE'
    except Exception:
        pass
    cy.max_bounces = 4
    cy.diffuse_bounces = 2
    cy.glossy_bounces = 3
    cy.transmission_bounces = 0
    cy.transparent_max_bounces = 0
    cy.caustics_reflective = False
    cy.caustics_refractive = False
    cy.blur_glossy = 0.5
    sc.render.threads_mode = 'FIXED'
    sc.render.threads = threads
    sc.render.resolution_x, sc.render.resolution_y = W, H
    sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_depth = '8'
    sc.render.image_settings.color_mode = 'RGB'
    sc.render.use_persistent_data = True
    sc.view_settings.view_transform = 'AgX'
    sc.view_settings.look = 'AgX - Medium High Contrast'
    sc.view_settings.exposure = 0.0

    # --- Vägg/färg-nätet ---
    xs = np.linspace(-WALL_W / 2, WALL_W / 2, MX, dtype=np.float32)
    zs = np.linspace(WALL_H / 2, -WALL_H / 2, MY, dtype=np.float32)
    gx, gz = np.meshgrid(xs, zs)
    co = np.stack([gx, np.zeros_like(gx), gz], -1).reshape(-1)
    ii = np.arange(MX * MY).reshape(MY, MX)
    quads = np.stack([ii[:-1, :-1], ii[1:, :-1], ii[1:, 1:], ii[:-1, 1:]], -1).reshape(-1)
    me = bpy.data.meshes.new('vagg')
    me.vertices.add(MX * MY)
    me.vertices.foreach_set('co', co)
    nq = (MX - 1) * (MY - 1)
    me.loops.add(nq * 4)
    me.loops.foreach_set('vertex_index', quads.astype(np.int32))
    me.polygons.add(nq)
    me.polygons.foreach_set('loop_start', np.arange(0, nq * 4, 4, dtype=np.int32))
    me.update()
    me.validate()
    uv = me.uv_layers.new(name='UV')
    u = (gx - xs[0]) / (xs[-1] - xs[0])
    v = (gz - zs[-1]) / (zs[0] - zs[-1])
    uvv = np.stack([u, v], -1).reshape(-1, 2)[quads]
    uv.data.foreach_set('uv', uvv.reshape(-1).astype(np.float32))
    me.polygons.foreach_set('use_smooth', np.ones(nq, bool))
    ob = bpy.data.objects.new('vagg', me)
    sc.collection.objects.link(ob)

    # --- Texturer som fylls varje bildruta ---
    img_c = bpy.data.images.new('farg', IW, IH, alpha=True, float_buffer=True)
    img_h = bpy.data.images.new('hojd', IW, IH, alpha=False, float_buffer=True)
    try:
        img_h.colorspace_settings.is_data = True
        img_c.colorspace_settings.is_data = True       # vi skriver redan linjära värden
    except Exception:
        pass

    # --- Material ---
    mat = bpy.data.materials.new('farg_och_vagg')
    mat.use_nodes = True
    nt = mat.node_tree
    N, L = nt.nodes, nt.links
    for n in list(N):
        N.remove(n)
    out = N.new('ShaderNodeOutputMaterial')
    bsdf = N.new('ShaderNodeBsdfPrincipled')
    L.new(bsdf.outputs[0], out.inputs['Surface'])
    tc = N.new('ShaderNodeTexImage')
    tc.image = img_c
    tc.interpolation = 'Cubic'
    th = N.new('ShaderNodeTexImage')
    th.image = img_h
    th.interpolation = 'Cubic'
    # Väggen: varmgrå puts med struktur.
    noise = N.new('ShaderNodeTexNoise')
    noise.inputs['Scale'].default_value = 90.0
    noise.inputs['Detail'].default_value = 12.0
    noise.inputs['Roughness'].default_value = 0.6
    ramp = N.new('ShaderNodeValToRGB')
    ramp.color_ramp.elements[0].position = 0.35
    ramp.color_ramp.elements[0].color = (0.055, 0.052, 0.048, 1)
    ramp.color_ramp.elements[1].position = 0.7
    ramp.color_ramp.elements[1].color = (0.10, 0.095, 0.088, 1)
    L.new(noise.outputs['Fac'], ramp.inputs['Fac'])
    # Täckning (alfa) styr blandningen vägg/färg.
    mixc = N.new('ShaderNodeMix')
    mixc.data_type = 'RGBA'
    L.new(tc.outputs['Alpha'], mixc.inputs['Factor'])
    L.new(ramp.outputs['Color'], mixc.inputs[6])
    L.new(tc.outputs['Color'], mixc.inputs[7])
    L.new(mixc.outputs[2], bsdf.inputs['Base Color'])
    # Råhet: puts matt, färgen blank med små variationer.
    nr = N.new('ShaderNodeTexNoise')
    nr.inputs['Scale'].default_value = 25.0
    nr.inputs['Detail'].default_value = 4.0
    rmap = N.new('ShaderNodeMapRange')
    rmap.inputs['To Min'].default_value = 0.10
    rmap.inputs['To Max'].default_value = 0.24
    L.new(nr.outputs['Fac'], rmap.inputs['Value'])
    mixr = N.new('ShaderNodeMix')
    mixr.data_type = 'FLOAT'
    mixr.inputs[2].default_value = 0.85
    L.new(tc.outputs['Alpha'], mixr.inputs['Factor'])
    L.new(rmap.outputs['Result'], mixr.inputs[3])
    L.new(mixr.outputs[0], bsdf.inputs['Roughness'])
    # Ett tunt, blankare lackskikt på färgen (våt yta).
    L.new(tc.outputs['Alpha'], bsdf.inputs['Coat Weight'])
    bsdf.inputs['Coat Roughness'].default_value = 0.06
    bsdf.inputs['Coat IOR'].default_value = 1.45
    bsdf.inputs['IOR'].default_value = 1.5
    # Lite ljus som tränger in i tunn färg (mjukare, mindre plast).
    bsdf.inputs['Subsurface Weight'].default_value = 0.0
    # Normaler: fin höjdkarta (flytränder) + putsens struktur.
    bump_p = N.new('ShaderNodeBump')
    bump_p.inputs['Strength'].default_value = 1.0
    bump_p.inputs['Distance'].default_value = 1.0
    L.new(th.outputs['Color'], bump_p.inputs['Height'])
    bump_w = N.new('ShaderNodeBump')
    inv = N.new('ShaderNodeMath')
    inv.operation = 'MULTIPLY_ADD'
    inv.inputs[1].default_value = -0.35
    inv.inputs[2].default_value = 0.35
    L.new(tc.outputs['Alpha'], inv.inputs[0])
    L.new(inv.outputs[0], bump_w.inputs['Strength'])      # putsens struktur bara där färgen saknas
    bump_w.inputs['Distance'].default_value = 0.002
    L.new(noise.outputs['Fac'], bump_w.inputs['Height'])
    L.new(bump_w.outputs['Normal'], bump_p.inputs['Normal'])
    L.new(bump_p.outputs['Normal'], bsdf.inputs['Normal'])
    L.new(bump_p.outputs['Normal'], bsdf.inputs['Coat Normal'])
    ob.data.materials.append(mat)

    # --- Ljus: studio-HDRI för reflexer + ljuslådor ---
    world = bpy.data.worlds.new('studio')
    sc.world = world
    world.use_nodes = True
    wn = world.node_tree.nodes
    wl = world.node_tree.links
    for n in list(wn):
        wn.remove(n)
    env = wn.new('ShaderNodeTexEnvironment')
    cand = [os.path.join(p, 'datafiles', 'studiolights', 'world', 'interior.exr')
            for p in (bpy.utils.resource_path('LOCAL'), bpy.utils.resource_path('SYSTEM'))]
    for c in cand:
        if os.path.exists(c):
            env.image = bpy.data.images.load(c)
            break
    mapn = wn.new('ShaderNodeMapping')
    mapn.inputs['Rotation'].default_value = (0, 0, np.radians(200))
    tco = wn.new('ShaderNodeTexCoord')
    wl.new(tco.outputs['Generated'], mapn.inputs['Vector'])
    wl.new(mapn.outputs['Vector'], env.inputs['Vector'])
    bg = wn.new('ShaderNodeBackground')
    bg.inputs['Strength'].default_value = 0.12
    wl.new(env.outputs['Color'], bg.inputs['Color'])
    wo = wn.new('ShaderNodeOutputWorld')
    wl.new(bg.outputs[0], wo.inputs['Surface'])

    def area(name, loc, size, energy, color=(1, 1, 1), sx=None):
        ld = bpy.data.lights.new(name, 'AREA')
        ld.shape = 'RECTANGLE'
        ld.size = size
        ld.size_y = sx or size
        ld.energy = energy
        ld.color = color
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        sc.collection.objects.link(lo)
        d = -np.array(loc, float)
        # Rikta ljuset mot väggens mitt.
        import mathutils
        lo.rotation_euler = mathutils.Vector(d).to_track_quat('-Z', 'Y').to_euler()
        return lo

    area('nyckel', (-2.4, -1.3, 2.6), 1.6, 170, (1.0, 0.96, 0.9), 1.0)
    area('list', (2.9, -1.4, 0.4), 0.3, 70, (0.9, 0.95, 1.0), 2.6)
    area('spegel', (-1.5, -2.8, 1.8), 1.3, 45, (1.0, 0.98, 0.95), 0.8)   # syns som blank reflex
    area('fyll', (0.5, -4.5, -1.2), 3.0, 18, (1.0, 1.0, 1.0), 2.0)

    # --- Kamera: något snett, lätt skärpedjup ---
    import mathutils
    cd = bpy.data.cameras.new('kamera')
    cd.lens = 50
    cd.sensor_width = 36
    cd.dof.use_dof = True
    cd.dof.aperture_fstop = 11.0
    cam = bpy.data.objects.new('kamera', cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    target = mathutils.Vector((0.0, 0.0, 0.02))
    dist = 3.55
    yaw = np.radians(-7)
    pitch = np.radians(4)
    cam.location = target + mathutils.Vector((dist * np.sin(yaw) * -1, -dist * np.cos(yaw) * np.cos(pitch),
                                              -dist * np.sin(pitch)))
    cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()
    cd.dof.focus_distance = (target - cam.location).length
    return dict(ob=ob, me=me, img_c=img_c, img_h=img_h, base=co.reshape(MY, MX, 3).copy())


def stripes(seed):
    rng = np.random.default_rng(seed)
    st = rng.normal(0, 1, (IH // 4, IW // 4)).astype(np.float32)
    st = gaussian_filter(st, (12, 2.5), mode='wrap')
    return cv2.resize(st / (st.std() + 1e-6), (IW, IH), interpolation=cv2.INTER_LINEAR)


def update(S, sim, stria):
    import bpy  # noqa: F401
    h = np.maximum(sim.h, 0)
    # Nätets höjd (utbuktning mot kameran).
    hm = cv2.GaussianBlur(cv2.resize(h, (MX, MY), interpolation=cv2.INTER_CUBIC), (0, 0), 0.8)
    hm = np.maximum(hm, 0)
    co = S['base'].copy()
    co[..., 1] = -hm * THICK
    S['me'].vertices.foreach_set('co', co.reshape(-1))
    S['me'].update()
    # Fin höjd + flytränder (bara för normalerna).
    hh = np.maximum(cv2.resize(h, (IW, IH), interpolation=cv2.INTER_CUBIC), 0)
    hh = cv2.GaussianBlur(hh, (0, 0), 2.0)
    shift = int(sim.flow * IH * 0.6) % IH
    speed = np.clip(cv2.resize(K_FLOW * sim.wet * sim.h * sim.h, (IW, IH)) / 0.06, 0, 1)
    fine = THICK * 0.012 * hh * np.roll(stria, shift, 0) * (0.3 + 0.7 * speed) * np.clip(hh, 0, 1)
    hpx = np.repeat(np.flipud(fine)[..., None], 4, -1)
    hpx[..., 3] = 1
    S['img_h'].pixels.foreach_set(hpx.astype(np.float32).reshape(-1))
    S['img_h'].update()
    S['img_h'].update_tag()
    # Färg (linjär) och täckning.
    C = np.stack([cv2.resize(sim.C[c], (IW, IH), interpolation=cv2.INTER_LINEAR) for c in range(3)], -1)
    C = np.clip(C, 0, 1) ** 2.2
    depth = np.exp(-hh * 0.6)[..., None]
    C = C * (0.75 + 0.25 * depth)                     # tjock färg något djupare
    a = 1 - np.exp(-hh / 0.05)
    px = np.concatenate([C, a[..., None]], -1)
    S['img_c'].pixels.foreach_set(np.flipud(px).astype(np.float32).reshape(-1))
    S['img_c'].update()
    S['img_c'].update_tag()


def worker(jobfile, k):
    import bpy
    with open(jobfile, 'rb') as fh:
        J = pickle.load(fh)
    g = J['common']
    f0, f1, state0, out = J['chunks'][k]
    W, H, fps = g['W'], g['H'], g['fps']
    S = build_scene(W, H, g['samples'], g['threads'])
    sim = Sim(g['nx'], g['ny'], g['wet'], fps, g['env'])
    sim.set_state(state0)
    stria = stripes(3)
    step = g['step']
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'bgr24', '-s', f'{W}x{H}',
         '-r', f'{fps}/{step}', '-i', '-', '-c:v', 'libx264', '-preset', 'medium', '-crf', '16',
         '-pix_fmt', 'yuv420p', '-threads', '1', out], stdin=subprocess.PIPE)
    png = out + '.png'
    bpy.context.scene.render.filepath = png
    t0 = time.time()
    for f in range(f0, f1):
        sim.step(f, g['pours'])
        if f % step:
            continue                    # simuleringen tar alla steg, Blender renderar var step:e
        update(S, sim, stria)
        bpy.ops.render.render(write_still=True)
        img = cv2.imread(png, cv2.IMREAD_COLOR)
        enc.stdin.write(img.tobytes())
        if (f - f0) % 100 == 0:
            el = time.time() - t0
            print(f'[del {k}] {f - f0 + 1}/{f1 - f0}  {el / (f - f0 + 1):.1f} s/bild', file=sys.stderr, flush=True)
    enc.stdin.close()
    enc.wait()
    os.remove(png)
    open(out + '.ok', 'w').close()


def render(args):
    W, H = (int(v) for v in args.size.lower().split('x'))
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    env = envelopes(level, onsets, fps)
    ny = args.sim
    nx = int(round(ny * WALL_W / WALL_H))
    pours = make_pours(env, onsets, fps, args.seed, nx, WALL_W / WALL_H)
    wet = make_wet(nx, ny, args.seed)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, {len(pours)} hällningar', file=sys.stderr)
    n_chunks = max(1, min(args.chunks, n_frames // (fps * 3) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int) // args.step * args.step
    bounds[-1] = n_frames
    tmp = args.resume or tempfile.mkdtemp(prefix='paintbl-')
    os.makedirs(tmp, exist_ok=True)
    jobfile = os.path.join(tmp, 'jobb.pkl')
    if not os.path.exists(jobfile):
        print('Simulerar flödet …', file=sys.stderr)
        sim = Sim(nx, ny, wet, fps, env)
        chunks = []
        for k in range(n_chunks):
            chunks.append((int(bounds[k]), int(bounds[k + 1]), sim.state(), os.path.join(tmp, f'del{k:03d}.mp4')))
            for f in range(bounds[k], bounds[k + 1]):
                sim.step(f, pours)
        J = dict(common=dict(W=W, H=H, fps=fps, nx=nx, ny=ny, wet=wet, env=env, pours=pours,
                             samples=args.samples, threads=args.threads, step=args.step), chunks=chunks)
        with open(jobfile, 'wb') as fh:
            pickle.dump(J, fh)
    with open(jobfile, 'rb') as fh:
        J = pickle.load(fh)
    todo = [k for k, c in enumerate(J['chunks']) if not os.path.exists(c[3] + '.ok')]
    print(f'Renderar {len(J["chunks"])} delar, {len(todo)} kvar, {args.procs} samtidigt ({tmp})', file=sys.stderr)

    def run(k):
        subprocess.run([sys.executable, os.path.abspath(__file__), '--worker', jobfile, str(k)], check=True)
        return k
    done = len(J['chunks']) - len(todo)
    with ThreadPoolExecutor(args.procs) as ex:
        for _ in ex.map(run, todo):
            done += 1
            print(f'  {done}/{len(J["chunks"])} delar klara', file=sys.stderr, flush=True)

    lst = os.path.join(tmp, 'lista.txt')
    with open(lst, 'w') as fh:
        for c in J['chunks']:
            fh.write(f"file '{c[3]}'\n")
    cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', lst]
    if args.start:
        cmd += ['-ss', str(args.start)]
    cmd += ['-i', args.audio]
    if args.seconds:
        cmd += ['-t', str(args.seconds)]
    flt = []
    if args.step > 1:
        flt.append(f'framerate=fps={fps}')          # mjuka mellanbilder
    if args.upscale:
        UW, UH = (int(v) for v in args.upscale.lower().split('x'))
        flt.append(f'scale={UW}:{UH}:flags=lanczos')
    vf = ['-vf', ','.join(flt)] if flt else []
    cmd += ['-map', '0:v', '-map', '1:a', *vf, '-c:v', 'libx264', '-preset', 'medium', '-crf', str(args.crf),
            '-pix_fmt', 'yuv420p', *(['-maxrate', args.maxrate, '-bufsize', args.maxrate] if args.maxrate else []),
            '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', args.out]
    subprocess.run(cmd, check=True)
    print(f'Klar: {args.out}  (delarna finns kvar i {tmp})', file=sys.stderr)


if __name__ == '__main__':
    if len(sys.argv) == 4 and sys.argv[1] == '--worker':
        worker(sys.argv[2], int(sys.argv[3]))
        sys.exit(0)
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('audio')
    ap.add_argument('out')
    ap.add_argument('--size', default='1920x1080', help='Blenders renderstorlek')
    ap.add_argument('--upscale', default='', help='t.ex. 3840x2160: skala upp den färdiga filmen')
    ap.add_argument('--fps', type=int, default=30)
    ap.add_argument('--start', type=float, default=0)
    ap.add_argument('--seconds', type=float, default=0, help='0 = hela låten')
    ap.add_argument('--seed', type=int, default=5)
    ap.add_argument('--sim', type=int, default=540, help='simuleringens höjd i celler')
    ap.add_argument('--samples', type=int, default=8)
    ap.add_argument('--step', type=int, default=2, help='rendera var n:e bildruta, mellanbilder tonas in')
    ap.add_argument('--procs', type=int, default=2, help='Blender-processer samtidigt')
    ap.add_argument('--threads', type=int, default=2, help='trådar per Blender-process')
    ap.add_argument('--chunks', type=int, default=24)
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--resume', default='', help='mapp med redan renderade delar att fortsätta från')
    render(ap.parse_args())
