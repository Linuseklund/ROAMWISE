"""
Kör färgfilmen i Blender på en Mac med Apple-grafik (Cycles + Metal), en bildruta i taget.

  /Applications/Blender.app/Contents/MacOS/Blender -b --python blender_mac.py -- låt.m4a film.mp4 [--upscale 3840x2160]

Extra Python-paket (scipy, opencv) läses från mappen ../../blender_deps om den finns:
  /Applications/Blender.app/Contents/Resources/5.2/python/bin/python3.13 -m pip install \
      --target "SAMSUNG APP/blender_deps" scipy opencv-python-headless

Filmen renderas i delar. Varje färdig del markeras, så att körningen kan avbrytas och
startas om utan att något går förlorat.
"""
import os
import pickle
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
DEPS = os.path.abspath(os.path.join(HERE, '..', '..', 'blender_deps'))
if os.path.isdir(DEPS):
    sys.path.insert(0, DEPS)
sys.path.insert(0, HERE)
os.environ['PATH'] = os.path.expanduser('~/bin') + ':/opt/homebrew/bin:/usr/local/bin:' + os.environ.get('PATH', '')

import argparse  # noqa: E402
import bpy  # noqa: E402
import cv2  # noqa: E402
import numpy as np  # noqa: E402

import paint_blender as pb  # noqa: E402
if os.environ.get('NAT'):                       # t.ex. NAT=480x272 för glesare nät
    pb.MX, pb.MY = (int(v) for v in os.environ['NAT'].split('x'))
from balls import SR, analyze, load_audio  # noqa: E402
from paint import Sim, make_pours, make_wet  # noqa: E402
from particles import envelopes  # noqa: E402


def use_gpu():
    try:
        prefs = bpy.context.preferences.addons['cycles'].preferences
        prefs.compute_device_type = 'METAL'
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type != 'CPU'          # bara grafikkortet (CPU+GPU tillsammans är långsammare)
        bpy.context.scene.cycles.device = 'GPU'
        try:
            bpy.context.scene.cycles.denoising_use_gpu = True
        except Exception:
            pass
        bpy.context.scene.render.threads_mode = 'AUTO'
        return [d.name for d in prefs.devices]
    except Exception as e:     # faller tillbaka på processorn
        print('GPU gick inte att slå på:', e, file=sys.stderr)
        return []


def main():
    argv = sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument('audio')
    ap.add_argument('out')
    ap.add_argument('--size', default='1920x1080')
    ap.add_argument('--upscale', default='3840x2160')
    ap.add_argument('--fps', type=int, default=30)
    ap.add_argument('--samples', type=int, default=12)
    ap.add_argument('--step', type=int, default=1, help='rendera var n:e bildruta, mellanbilder tonas in')
    ap.add_argument('--seed', type=int, default=5)
    ap.add_argument('--sim', type=int, default=540)
    ap.add_argument('--seg', type=int, default=600, help='bildrutor per del')
    ap.add_argument('--frames', type=int, default=0, help='rendera bara så många (prov)')
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--maxrate', default='8M')
    a = ap.parse_args(argv)

    W, H = (int(v) for v in a.size.lower().split('x'))
    fps = a.fps
    print('Analyserar ljud …', file=sys.stderr, flush=True)
    audio = load_audio(a.audio, 0, 0)
    level, onsets, n_frames = analyze(audio, fps)
    if a.frames:
        n_frames = min(n_frames, a.frames)
    env = envelopes(level, onsets, fps)
    ny = a.sim
    nx = int(round(ny * pb.WALL_W / pb.WALL_H))
    pours = make_pours(env, onsets, fps, a.seed, nx, pb.WALL_W / pb.WALL_H)
    wet = make_wet(nx, ny, a.seed)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, {len(pours)} hällningar', file=sys.stderr, flush=True)

    S = pb.build_scene(W, H, a.samples, 1)
    print('Grafik:', use_gpu(), file=sys.stderr, flush=True)
    if os.environ.get('NOPERSIST'):
        bpy.context.scene.render.use_persistent_data = False
    stria = pb.stripes(3)
    work = os.path.splitext(a.out)[0] + '_delar'
    os.makedirs(work, exist_ok=True)
    png = os.path.join(work, 'bild.png')
    bpy.context.scene.render.filepath = png
    sim = Sim(nx, ny, wet, fps, env)
    segs = list(range(0, n_frames, a.seg))
    t0 = time.time()
    rendered = 0
    for k, f0 in enumerate(segs):
        f1 = min(n_frames, f0 + a.seg)
        vid = os.path.join(work, f'del{k:03d}.mp4')
        stf = os.path.join(work, f'lage{k:03d}.pkl')        # simuleringens läge efter delen
        if os.path.exists(vid + '.ok') and os.path.exists(stf):
            with open(stf, 'rb') as fh:
                sim.set_state(pickle.load(fh))
            continue
        enc = subprocess.Popen(
            ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'bgr24', '-s', f'{W}x{H}',
             '-r', f'{fps}/{a.step}', '-i', '-', '-c:v', 'libx264', '-preset', 'medium', '-crf', '14',
             '-pix_fmt', 'yuv420p', vid], stdin=subprocess.PIPE)
        for f in range(f0, f1):
            ta = time.time()
            sim.step(f, pours)
            if f % a.step:
                continue
            tb = time.time()
            pb.update(S, sim, stria)
            tc = time.time()
            bpy.ops.render.render(write_still=True)
            td = time.time()
            enc.stdin.write(cv2.imread(png, cv2.IMREAD_COLOR).tobytes())
            rendered += 1
            if rendered % 30 == 0:
                per = (time.time() - t0) / rendered
                left = (n_frames - f - 1) / a.step * per / 3600
                print(f'  bildruta {f + 1}/{n_frames}  {per:.1f} s/bild  ca {left:.1f} h kvar'
                      f'  (sim {tb - ta:.2f}, upp {tc - tb:.2f}, render {td - tc:.2f})',
                      file=sys.stderr, flush=True)
        enc.stdin.close()
        enc.wait()
        with open(stf, 'wb') as fh:
            pickle.dump(sim.state(), fh)
        open(vid + '.ok', 'w').close()
        print(f'Del {k + 1}/{len(segs)} klar', file=sys.stderr, flush=True)

    lst = os.path.join(work, 'lista.txt')
    with open(lst, 'w') as fh:
        for k in range(len(segs)):
            fh.write(f"file 'del{k:03d}.mp4'\n")
    flt = []
    if a.step > 1:
        flt.append(f'framerate=fps={fps}')
    if a.upscale:
        UW, UH = (int(v) for v in a.upscale.lower().split('x'))
        flt.append(f'scale={UW}:{UH}:flags=lanczos')
    flt = ['-vf', ','.join(flt)] if flt else []
    cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', lst, '-i', a.audio,
           '-map', '0:v', '-map', '1:a', *flt, '-c:v', 'libx264', '-preset', 'medium', '-crf', str(a.crf),
           '-pix_fmt', 'yuv420p', *(['-maxrate', a.maxrate, '-bufsize', a.maxrate] if a.maxrate else []),
           '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', a.out]
    subprocess.run(cmd, check=True)
    print(f'Klar: {a.out}', file=sys.stderr, flush=True)


main()
