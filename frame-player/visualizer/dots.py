#!/usr/bin/env python3
"""
Böjda 3D-ytor av lysande prickar som vrids och bågnar i takt till musiken – 16:9-film lika lång som låten.

  python3 dots.py låt.mp3 film.mp4
  python3 dots.py låt.mp3 prov.mp4 --start 60 --seconds 15
  python3 dots.py låt.mp3 film.mp4 --size 3840x2160 --maxrate 7M

Två rutnät av prickar (ett böljande lakan och ett vridet band) ses i perspektiv nära
kameran. Basen får ytan att bukta ut mot tittaren och kameran att dras in, mellanregistret
driver vågor och vridning, diskanten får prickarna att gnistra. Överexponerat vitt ljus,
rörelseoskärpa och färgkanter (orange nedtill, blått upptill) ger en analog videokänsla.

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
from balls import SR, analyze, load_audio  # noqa: E402
from particles import envelopes, pool2, up2  # noqa: E402

SUB = 3            # delbilder per bildruta (rörelseoskärpa)
N_BINS = 15        # storleksklasser för prickarna (3 per oktav)
SIG0 = 2.0         # minsta oskärpa i pixlar (vid 1080p)


def smooth(x, fps, sec):
    a = 1 - np.exp(-1.0 / (fps * sec))
    out = np.empty_like(x)
    acc = x[0]
    for i, v in enumerate(x):
        acc += (v - acc) * a
        out[i] = acc
    return out


def make_params(env, level, onsets, fps, seed):
    """Kamerans och ytornas styrkurvor, en per bildruta (beräknas i förväg)."""
    rng = np.random.default_rng(seed)
    n = len(env)
    dt = 1.0 / fps
    bass = smooth(np.maximum(env[:, 0], env[:, 1]), fps, 0.45)
    mid = smooth(np.maximum(env[:, 2], env[:, 3]), fps, 0.8)
    high = smooth(env[:, 4], fps, 0.08)
    loud = smooth(level.mean(1), fps, 1.5)
    tau = np.cumsum(dt * (0.09 + 0.22 * mid + 0.12 * loud))
    # Knuffar på kraftiga basslag: kameran rullar/vrids och fjädrar tillbaka.
    kick = np.zeros((n, 3))
    vel = np.zeros(3)
    pos = np.zeros(3)
    prev = 0.0
    for f in range(n):
        b = max(onsets[f, 0], onsets[f, 1])
        if b > 0.5 and env[f, 1] > prev + 0.3:
            vel += rng.normal(0, 1, 3) * np.array([0.08, 0.06, 0.07]) * b
        vel += (-pos * 1.5 - vel * 2.2) * dt
        pos += vel * dt
        kick[f] = pos
        prev = env[f, 1]
    return dict(tau=tau, bass=bass, mid=mid, high=high, loud=loud, kick=kick)


def rot(ax, ay, az):
    cx, sx, cy, sy, cz, sz = np.cos(ax), np.sin(ax), np.cos(ay), np.sin(ay), np.cos(az), np.sin(az)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return Rz @ Ry @ Rx


def grids():
    u, v = np.meshgrid(np.linspace(-1, 1, 42), np.linspace(-1, 1, 27))
    sheet = np.stack([u.ravel(), v.ravel()], 1)
    a, h = np.meshgrid(np.linspace(-1, 1, 22), np.linspace(-1, 1, 26))
    tube = np.stack([a.ravel(), h.ravel()], 1)
    pts = np.concatenate([sheet, tube])
    rng = np.random.default_rng(42)
    n = len(pts)
    # Varje prick: egen slumpförskjutning + eget långsamt kretslopp i 3D.
    own = dict(jit=rng.uniform(-0.5, 0.5, (n, 3)),
               fq=rng.uniform(0.25, 0.9, (n, 3)) * rng.choice([-1, 1], (n, 3)),
               ph=rng.uniform(0, 2 * np.pi, (n, 3)),
               amp=rng.uniform(0.6, 1.4, (n, 1)))
    return sheet, tube, own


def surfaces(sheet, tube, own, P, f, frac):
    """Prickarnas 3D-lägen (kamerakoordinater) vid bildruta f + frac."""
    i0 = min(int(f), len(P['tau']) - 1)
    i1 = min(i0 + 1, len(P['tau']) - 1)

    def g(k):
        return P[k][i0] * (1 - frac) + P[k][i1] * frac

    t = g('tau')
    bass, mid, high = g('bass'), g('mid'), g('high')
    kick = P['kick'][i0] * (1 - frac) + P['kick'][i1] * frac

    # 1) Böljande lakan, buktar ut mot kameran på basen.
    u, v = sheet[:, 0], sheet[:, 1]
    x = u * 2.3
    y = v * 1.45
    z = (0.28 * np.sin(2.1 * u + 1.2 * v + t * 1.3)
         + 0.18 * np.sin(3.3 * v - 1.6 * u - t * 1.7)
         + 0.10 * np.sin(5.0 * u + 4.0 * v + t * 2.3) * (0.4 + mid))
    cx, cy = 0.35 * np.sin(t * 0.37), 0.3 * np.sin(t * 0.29 + 1)
    z -= (0.25 + 0.75 * bass) * 0.55 * np.exp(-((u - cx) ** 2 + (v - cy) ** 2) / 0.35)
    phi = (0.55 + 0.25 * np.sin(t * 0.21)) * v + (0.35 * np.sin(t * 0.17)) * u   # vridning
    x, z = x * np.cos(phi) - z * np.sin(phi), x * np.sin(phi) + z * np.cos(phi)
    A = np.stack([x, y, z], 1) @ rot(0.25 * np.sin(t * 0.13) - 0.35, 0.5 * np.sin(t * 0.11) + 0.25,
                                     0.25 * np.sin(t * 0.09)).T
    A += np.array([-0.35, 0.05, 0.0])

    # 2) Vridet band (halvcylinder) på sidan.
    a, h = tube[:, 0], tube[:, 1]
    ang = a * 1.9 + h * (1.2 + 0.6 * np.sin(t * 0.23)) + t * 0.35
    r = 0.55 + 0.12 * np.sin(3 * h + t * 1.1) + 0.12 * bass
    B = np.stack([np.cos(ang) * r, h * 1.6, np.sin(ang) * r], 1)
    B = B @ rot(0.2 * np.sin(t * 0.15), 0.3, 0.45 + 0.3 * np.sin(t * 0.12)).T
    B += np.array([1.65 + 0.3 * np.sin(t * 0.19), -0.1, 0.35])

    pts = np.concatenate([A, B])
    # Prickarna svävar fritt kring sina platser – mjukt, och lite mer när musiken spelar.
    a = (0.055 + 0.07 * mid + 0.04 * bass) * own['amp']
    pts = pts + own['jit'] * 0.09 + a * np.sin(own['fq'] * t * 2.2 + own['ph'])
    R = rot(0.25 * np.sin(t * 0.07) + kick[0], 0.3 * np.sin(t * 0.05) + kick[1], kick[2])
    pts = pts @ R.T
    pts[:, 2] += 2.05 - 0.45 * bass + 0.25 * np.sin(t * 0.08)
    spark = np.ones(len(pts))
    return pts, spark, high


def render_chunk(job):
    (f0, f1, W, H, fps, P, crf, preset, maxrate, out) = job
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    sheet, tube, own = grids()
    rng = np.random.default_rng(f0 + 7)
    foc = H * 0.95
    dot_r = 0.024                      # prickens radie i världen
    sig_b = SIG0 * s * 2 ** (np.arange(N_BINS) / 3)
    lvl_b = np.clip((np.arange(N_BINS) // 3), 0, 4)
    ca = max(1, int(round(4 * s)))
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    vign = 1 - 0.5 * (((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H * 0.8)) ** 2)
    del yy, xx
    for f in range(f0, f1):
        bins = [np.zeros((-(-H >> lvl_b[b]), -(-W >> lvl_b[b])), np.float32) for b in range(N_BINS)]
        for j in range(SUB):
            pts, spark, high = surfaces(sheet, tube, own, P, f, j / SUB)
            Z = pts[:, 2]
            ok = Z > 0.3
            Z = Z[ok]
            X = pts[ok, 0] / Z * foc + W / 2
            Y = -pts[ok, 1] / Z * foc + H / 2
            sig = dot_r / Z * foc / 2.4            # oskärpa så att toningen ger rätt prickstorlek
            fb = np.clip(np.log2(sig / (SIG0 * s)) * 3, 0, N_BINS - 1.001)
            b0 = fb.astype(int)
            wt = fb - b0
            bright = (0.55 + 0.45 * np.clip(2.6 / Z, 0, 1.3))
            bright = bright * (1 + high * 0.9 * rng.uniform(-0.6, 1.0, len(Z)))
            for bb, ww in ((b0, 1 - wt), (b0 + 1, wt)):
                for b in np.unique(bb):
                    m = bb == b
                    L = lvl_b[b]
                    sl = sig_b[b] / (1 << L)
                    xi = (X[m] / (1 << L)).astype(np.int32)
                    yi = (Y[m] / (1 << L)).astype(np.int32)
                    hh, wwid = bins[b].shape
                    ok2 = (xi >= 0) & (xi < wwid) & (yi >= 0) & (yi < hh)
                    w = ww[m][ok2] * bright[m][ok2] * (2 * np.pi * sl * sl) / SUB
                    bins[b] += np.bincount(yi[ok2] * wwid + xi[ok2], weights=w,
                                           minlength=hh * wwid).reshape(hh, wwid).astype(np.float32)
        light = np.zeros((H, W), np.float32)
        for b in range(N_BINS):
            L = lvl_b[b]
            img = gaussian_filter(bins[b], sig_b[b] / (1 << L))
            for _ in range(L):
                img = up2(img)
            light += img[:H, :W]
        q = light[:H - H % 4, :W - W % 4]
        bloom = np.zeros_like(light)
        bloom[:q.shape[0], :q.shape[1]] = up2(up2(gaussian_filter(pool2(pool2(q)) / 16, 10 * s / 4)))
        light = light + bloom * 0.6
        k = 9.0 * (1 + 0.6 * P['bass'][f])
        r = 1 - np.exp(-k * np.roll(light, ca, 0))
        g_ = 1 - np.exp(-k * np.roll(light, ca // 2, 0) * 0.97)
        bl = 1 - np.exp(-k * np.roll(light, -ca, 0) * 1.05)
        img = np.stack([r, g_ * 0.98, bl], -1) * vign[..., None]
        img += np.array([0.006, 0.010, 0.020], np.float32)
        enc.stdin.write((np.clip(img, 0, 1) * 255).astype(np.uint8).tobytes())
    enc.stdin.close()
    enc.wait()
    open(out + '.ok', 'w').close()      # markerar att delen är klar (för --resume)
    return out


def render(args):
    W, H = (int(v) for v in args.size.lower().split('x'))
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    env = envelopes(level, onsets, fps)
    P = make_params(env, level, onsets, fps, args.seed)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    tmp = args.resume or tempfile.mkdtemp(prefix='dots-')
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, P,
             args.crf, args.preset, args.maxrate, os.path.join(tmp, f'del{k:03d}.mp4'))
            for k in range(n_chunks)]
    print(f'Renderar {n_chunks} delar på {workers} kärnor …', file=sys.stderr)
    done = 0
    todo = [j for j in jobs if not os.path.exists(j[-1] + '.ok')]
    print(f'{len(jobs) - len(todo)} delar redan klara, {len(todo)} kvar ({tmp})', file=sys.stderr)
    with ProcessPoolExecutor(workers) as ex:
        for _ in ex.map(render_chunk, todo):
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
        if os.path.exists(j[-1] + '.ok'):
            os.remove(j[-1] + '.ok')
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
    ap.add_argument('--seed', type=int, default=3)
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    ap.add_argument('--resume', default='', help='mapp med redan renderade delar att fortsätta från')
    render(ap.parse_args())
