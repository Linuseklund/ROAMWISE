#!/usr/bin/env python3
"""
Färg som rinner ner över skärmen i takt till musiken – 16:9-film lika lång som låten.

  python3 paint.py låt.mp3 film.mp4
  python3 paint.py låt.mp3 prov.mp4 --start 60 --seconds 15
  python3 paint.py låt.mp3 film.mp4 --size 3840x2160 --maxrate 7M

Varje anslag i musiken släpper en droppe blank färg uppe på skärmen. Färgen beror på
frekvensbandet (röd sub-bas, orange bas, gul låga mellan, turkos höga mellan, blålila
diskant) och kraftiga anslag ger tjockare rännilar. Dropparna rinner nedåt med en
bulig, blank framkant och snabbas på när deras band spelar; svansen lossnar efter en
stund och hela rännilen glider ut nederkant, kvar blir en svag fläck som torkar bort.
En blank yta (höjdkarta + ljus och reflex) gör att färgen ser våt ut.

Kräver: Python 3, numpy, scipy, ffmpeg.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from scipy.ndimage import gaussian_filter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from balls import BANDS, SR, analyze, load_audio  # noqa: E402
from particles import envelopes  # noqa: E402

STAIN_LIFE = 14.0   # sekunder som fläcken efter en droppe syns


def make_drips(env, onsets, fps, seed, rate):
    """Skapar dropparna och räknar ut framkant (huvud) och svans för varje bildruta."""
    rng = np.random.default_rng(seed)
    n = len(env)
    drips = []
    for f in range(n):
        for b in range(len(BANDS)):
            o = float(onsets[f, b])
            if o <= 0 or rng.random() > rate:
                continue
            for _ in range(1 + (o > 0.8 and rng.random() < 0.5)):
                base = np.array(BANDS[b][3])
                col = np.clip(base * rng.uniform(0.85, 1.1) + rng.normal(0, 0.04, 3), 0, 1)
                fat = 1.6 if b <= 1 else 1.0
                drips.append(dict(
                    f0=f, band=b, col=col.astype(np.float32),
                    x0=rng.uniform(0.015, 0.985), y0=rng.uniform(-0.07, -0.035),
                    w=rng.uniform(0.005, 0.012) * fat * (0.7 + 0.7 * o),
                    amp=rng.uniform(0.0005, 0.003), k=rng.uniform(0.8, 3), ph=rng.uniform(0, 6.3),
                    v0=rng.uniform(0.035, 0.11), y_stop=rng.uniform(0.25, 1.5),
                    hold=rng.uniform(2.0, 7.0), drain=rng.uniform(0.18, 0.4),
                    jit=rng.uniform(0, 100),
                ))
    dt = 1.0 / fps
    for d in drips:
        # Huvudet kryper nedåt (pulserar med bandets ljud) tills det stannar eller rinner ut.
        steps = n - d['f0']
        e = env[d['f0']:, d['band']]
        t = np.arange(steps) * dt
        v = d['v0'] * np.minimum(1, 0.3 + t / 1.5)
        v = v * (0.35 + 0.65 * np.abs(np.sin(t * 0.45 + d['jit']))) * (1 + 1.4 * e)
        head = np.minimum(d['y0'] + np.concatenate([[0], np.cumsum(v[:-1]) * dt]), d['y_stop'])
        reach = np.nonzero(head >= min(d['y_stop'], 1.02) - 1e-6)[0]
        i_drain = (int(reach[0]) if len(reach) else steps) + int(d['hold'] * fps)
        # Sedan rinner färgen av: svansen lossnar uppe och glider ner efter huvudet.
        tail = np.full(steps, d['y0'])
        if i_drain < steps:
            tail[i_drain:] = d['y0'] + d['drain'] * t[:steps - i_drain]
        d['head'], d['tail'] = head, tail
        gone = np.nonzero(tail[i_drain:] >= np.minimum(head[i_drain:], 1.02))[0]
        d['f_out'] = d['f0'] + (i_drain + int(gone[0]) if len(gone) else steps)
        d['f_end'] = d['f_out'] + int(STAIN_LIFE * fps)
    return drips


def draw_drip(canvas, hgt, d, f, fps, W, H, aa):
    i = f - d['f0']
    head = d['head'][i] * H
    tail = d['tail'][i] * H
    y0 = d['y0'] * H
    w = d['w'] * H
    amp = d['amp'] * H
    rb = w * 1.3                       # bulig framkant

    def xc(rows):
        return d['x0'] * W + amp * np.sin(d['k'] * rows / H * 6.28 + d['ph'])

    # Fläck där färgen runnit av (svag, torkar bort).
    st_a = 0.28 * np.exp(-max(0.0, f - d['f_out'] + (d['f_out'] - d['f0']) * 0.15) / fps / (STAIN_LIFE * 0.4))
    r0, r1 = int(max(0, y0)), int(min(H, tail))
    if r1 > r0 and st_a > 0.01:
        rows = np.arange(r0, r1, dtype=np.float32)
        cx = xc(rows)
        c0, c1 = int(max(0, cx.min() - w - 2)), int(min(W, cx.max() + w + 3))
        if c1 > c0:
            dx = np.abs(np.arange(c0, c1, dtype=np.float32)[None, :] - cx[:, None])
            a = np.clip((w * 0.8 - dx) / aa + 0.5, 0, 1) * st_a
            sub = canvas[r0:r1, c0:c1]
            sub *= (1 - a[..., None])
            sub += a[..., None] * (d['col'] * 0.55)

    if d['f0'] + i > d['f_out']:
        return
    # Själva rännilen: från svansen till huvudet, tunnare bakåt, rundad svans.
    r0 = int(max(0, tail - 2))
    r1 = int(min(H, head + rb * 0.6 + 2))
    if r1 <= r0:
        return
    rows = np.arange(r0, r1, dtype=np.float32)
    cx = xc(rows)
    L = max(head - tail, 1.0)
    s = np.clip((rows - tail) / L, 0, 1)
    hw = w * (0.6 + 0.4 * s) * np.sqrt(np.clip((rows - tail) / (w * 1.5), 0, 1))
    if tail <= 0:   # fäst i överkanten: bred fot som smalnar av nedåt
        hw = hw * (1 + 1.8 * np.exp(-rows / (w * 3)))
    hw[rows > head] = 0
    c0 = int(max(0, cx.min() - rb - 2))
    c1 = int(min(W, cx.max() + rb + 3))
    if c1 <= c0:
        return
    X = np.arange(c0, c1, dtype=np.float32)[None, :]
    dx = np.abs(X - cx[:, None])
    cov = np.clip((hw[:, None] - dx) / aa + 0.5, 0, 1)
    h = np.sqrt(np.clip(1 - (dx / np.maximum(hw[:, None], 1e-3)) ** 2, 0, 1)) * hw[:, None]
    # Droppformat huvud.
    hy = head - rb * 0.35
    hx = d['x0'] * W + amp * np.sin(d['k'] * hy / H * 6.28 + d['ph'])
    dist = np.sqrt((X - hx) ** 2 + ((rows[:, None] - hy) * 0.85) ** 2)
    bc = np.clip((rb - dist) / aa + 0.5, 0, 1)
    bh = np.sqrt(np.clip(1 - (dist / rb) ** 2, 0, 1)) * rb
    cov = np.maximum(cov, bc)
    h = np.maximum(h, bh) * cov
    sub = canvas[r0:r1, c0:c1]
    sub *= (1 - cov[..., None])
    sub += cov[..., None] * d['col']
    hs = hgt[r0:r1, c0:c1]
    hs *= (1 - cov)
    hs += h


def render_chunk(job):
    (f0, f1, W, H, fps, drips, crf, preset, maxrate, out) = job
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    vign = 1 - 0.45 * (((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H * 0.8)) ** 2)
    grain = gaussian_filter(np.random.default_rng(3).normal(0, 1, (H, W)).astype(np.float32), 1.5 * s)
    bg = (0.045 * vign + 0.006 * grain)[..., None] * np.array([1.0, 0.97, 0.93], np.float32)
    bg = bg.clip(0, 1).astype(np.float32)
    del yy, xx, grain
    L = np.array([-0.45, -0.65, 0.62], np.float32)
    L /= np.linalg.norm(L)
    Hh = L + np.array([0, 0, 1], np.float32)
    Hh /= np.linalg.norm(Hh)
    live = [d for d in drips if d['f0'] < f1 and d['f_end'] >= f0]
    for f in range(f0, f1):
        canvas = bg.copy()
        hgt = np.zeros((H, W), np.float32)
        for d in live:
            if d['f0'] <= f <= d['f_end']:
                draw_drip(canvas, hgt, d, f, fps, W, H, 1.2 * s)
        hb = gaussian_filter(hgt, 1.4 * s)
        gy, gx = np.gradient(hb)
        k = 0.9
        nz = 1 / np.sqrt(1 + (k * gx) ** 2 + (k * gy) ** 2)
        nx, ny = -k * gx * nz, -k * gy * nz
        ndl = nx * L[0] + ny * L[1] + nz * L[2]
        ndh = np.clip(nx * Hh[0] + ny * Hh[1] + nz * Hh[2], 0, 1)
        wet = np.clip(hb / (2.0 * s), 0, 1)
        shade = 1 + wet * (ndl - L[2]) * 0.7
        spec = (ndh ** 90 * 0.7 + ndh ** 10 * 0.05) * wet
        img = canvas * shade[..., None] + spec[..., None]
        enc.stdin.write((np.clip(img, 0, 1) ** (1 / 1.1) * 255).astype(np.uint8).tobytes())
    enc.stdin.close()
    enc.wait()
    return out


def render(args):
    W, H = (int(v) for v in args.size.lower().split('x'))
    assert W % 8 == 0 and H % 8 == 0, 'Bredd och höjd måste vara delbara med 8'
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    env = envelopes(level, onsets, fps)
    drips = make_drips(env, onsets, fps, args.seed, args.rate)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, {len(drips)} droppar', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    tmp = tempfile.mkdtemp(prefix='paint-')
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, drips,
             args.crf, args.preset, args.maxrate, os.path.join(tmp, f'del{k:03d}.mp4'))
            for k in range(n_chunks)]
    print(f'Renderar {n_chunks} delar på {workers} kärnor …', file=sys.stderr)
    done = 0
    with ProcessPoolExecutor(workers) as ex:
        for _ in ex.map(render_chunk, jobs):
            done += 1
            print(f'  {done}/{n_chunks} delar klara', file=sys.stderr, flush=True)

    lst = os.path.join(tmp, 'lista.txt')
    with open(lst, 'w') as fh:
        for j in jobs:
            fh.write(f"file '{j[-1]}'\n")
    cmd = ['ffmpeg', '-v', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', lst]
    if args.start:
        cmd += ['-ss', str(args.start)]
    cmd += ['-i', args.audio]
    if args.seconds:
        cmd += ['-t', str(args.seconds)]
    cmd += ['-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k',
            '-shortest', '-movflags', '+faststart', args.out]
    subprocess.run(cmd, check=True)
    for j in jobs:
        os.remove(j[-1])
    os.remove(lst)
    os.rmdir(tmp)
    print(f'Klar: {args.out}', file=sys.stderr)


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('audio')
    ap.add_argument('out')
    ap.add_argument('--size', default='1920x1080')
    ap.add_argument('--fps', type=int, default=30)
    ap.add_argument('--start', type=float, default=0)
    ap.add_argument('--seconds', type=float, default=0, help='0 = hela låten')
    ap.add_argument('--seed', type=int, default=5)
    ap.add_argument('--rate', type=float, default=0.4, help='andel anslag som ger en droppe')
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    render(ap.parse_args())
