#!/usr/bin/env python3
"""
Luddiga, organiska partikelmoln som rör sig i takt till musiken – 16:9-film lika lång som låten.

  python3 particles.py låt.mp3 film.mp4
  python3 particles.py låt.mp3 prov.mp4 --start 60 --seconds 15
  python3 particles.py låt.mp3 film.mp4 --size 3840x2160 --maxrate 5500k

10 moln med några hundra mjuka, glödande partiklar var. Varje moln hör till ett av
fem frekvensband (två moln per färg). Molnen driver långsamt och ändrar form hela
tiden; på anslag i sitt band andas de ut (vidgas och lyser upp), får en knuff och
virvlar snabbare – sedan sjunker de mjukt tillbaka.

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

N_CLUSTERS = 10
N_PER = 700


def envelopes(level, onsets, fps, release=0.55):
    """Anslag -> mjuk kurva: snabb attack, långsam avklingning."""
    env = np.zeros_like(level)
    decay = np.exp(-1.0 / (fps * release))
    for f in range(len(level)):
        prev = env[f - 1] if f else 0
        env[f] = np.maximum(onsets[f], prev * decay)
    return env


def make_clusters(seed, scale=1.0, gray=False):
    rng = np.random.default_rng(seed)
    cl = []
    N_PER = int(globals()['N_PER'] * scale ** 1.5)   # större moln -> fler partiklar
    for c in range(N_CLUSTERS):
        band = c % len(BANDS)
        # Partiklarnas grundform: en mjuk klump + några spiralarmar (tentakler).
        n_arm = int(N_PER * 0.35)
        blob = rng.normal(0, 0.45, (N_PER - n_arm, 2))
        arms = rng.integers(3, 6)
        ang = rng.integers(0, arms, n_arm) * (2 * np.pi / arms) + rng.normal(0, 0.18, n_arm)
        rad = rng.exponential(0.5, n_arm) + 0.15
        arm = np.stack([np.cos(ang) * rad, np.sin(ang) * rad], 1)
        u = np.concatenate([blob, arm]).astype(np.float32)
        base = np.array(BANDS[band][3])
        if gray:
            # Gråskala: varje band får sin egen grå ton (bas mörkare, diskant ljusast).
            g = 0.55 + 0.1 * band + rng.normal(0, 0.06, (N_PER, 1))
            col = np.clip(np.repeat(g, 3, 1), 0, 1).astype(np.float32)
        else:
            col = np.clip(base + rng.normal(0, 0.07, (N_PER, 3)), 0, 1).astype(np.float32)
        cl.append(dict(
            band=band,
            u=u,
            r=np.linalg.norm(u, axis=1),
            col=col,
            w=(rng.lognormal(0, 0.55, N_PER) * scale ** 0.25).astype(np.float32),   # partikelns ljusstyrka
            # Brusfält (summa av sinusvågor) som får formen att bölja organiskt.
            F=rng.normal(0, 1.6, (3, 2, 2)).astype(np.float32),
            Wt=rng.uniform(0.25, 0.9, (3, 2)),
            Ph=rng.uniform(0, 2 * np.pi, (3, 2)),
            Amp=np.array([0.55, 0.3, 0.16]),
            twist=rng.uniform(0.6, 1.6) * rng.choice([-1, 1]),
            spread=rng.uniform(0.75, 1.25) * scale,
            # Varje partikel har egen banfart och eget lilla kretslopp -> de glider om varandra.
            om=(rng.normal(0, 0.55, N_PER) + rng.choice([-1, 1]) * 0.25).astype(np.float32),
            wob_f=rng.uniform(0.3, 1.1, N_PER).astype(np.float32),
            wob_p=rng.uniform(0, 2 * np.pi, N_PER).astype(np.float32),
            rad_f=rng.uniform(0.15, 0.5, N_PER).astype(np.float32),
            # Långsam vandring: Lissajous-bana för molnets mål.
            liss=rng.uniform(0.006, 0.018, 2), lph=rng.uniform(0, 2 * np.pi, 2),
            home=rng.uniform([0.15, 0.2], [0.85, 0.8]),
        ))
    return cl


def simulate_centers(clusters, env, level, fps, W, H, seed):
    """Molnens mittpunkter (fjädrar mot en vandrande bana + knuffar på anslag) och virveltid."""
    rng = np.random.default_rng(seed + 1)
    n = len(env)
    C = np.zeros((n, N_CLUSTERS, 2))
    TAU = np.zeros((n, N_CLUSTERS))
    pos = np.array([[c['home'][0] * W, c['home'][1] * H] for c in clusters])
    vel = np.zeros_like(pos)
    tau = rng.uniform(0, 100, N_CLUSTERS)
    dt = 1.0 / fps
    prev_env = np.zeros(N_CLUSTERS)
    for f in range(n):
        t = f * dt
        for k, c in enumerate(clusters):
            e = env[f, c['band']]
            target = np.array([
                (c['home'][0] + 0.28 * np.sin(2 * np.pi * c['liss'][0] * t + c['lph'][0])) * W,
                (c['home'][1] + 0.25 * np.sin(2 * np.pi * c['liss'][1] * t + c['lph'][1])) * H,
            ])
            acc = (target - pos[k]) * 0.18 - vel[k] * 0.8
            if e > prev_env[k] + 0.25:       # nytt anslag -> mjuk knuff
                a = rng.uniform(0, 2 * np.pi)
                vel[k] += np.array([np.cos(a), np.sin(a)]) * H * 0.08 * e
            vel[k] += acc * dt
            pos[k] += vel[k] * dt
            pos[k] = np.clip(pos[k], [W * 0.06, H * 0.08], [W * 0.94, H * 0.92])
            tau[k] += dt * (0.06 + 0.22 * e + 0.08 * level[f, c['band']])
            prev_env[k] = e
        C[f] = pos
        TAU[f] = tau
    return C, TAU


def particle_positions(c, center, tau, e, H):
    u = c['u']
    d = np.zeros_like(u)
    for o in range(3):
        arg = u @ c['F'][o] * (1 + o)          # (N,2)
        d += c['Amp'][o] * np.sin(arg + tau * c['Wt'][o] + c['Ph'][o])
    p = u + d * 0.6
    # Egen radie som andas och eget litet kretslopp per partikel.
    p = p * (1 + 0.18 * np.sin(tau * c['rad_f'] + c['wob_p']))[:, None]
    p = p + 0.14 * np.stack([np.cos(tau * c['wob_f'] + c['wob_p']),
                             np.sin(tau * c['wob_f'] * 1.3 + c['wob_p'])], 1)
    # Differentiell virvel: varje partikel roterar i egen takt, så de passerar varandra.
    th = tau * (0.25 + c['om']) + c['twist'] * np.exp(-c['r'] * 0.8)
    cs, sn = np.cos(th), np.sin(th)
    p = np.stack([p[:, 0] * cs - p[:, 1] * sn, p[:, 0] * sn + p[:, 1] * cs], 1)
    spread = H * 0.055 * c['spread'] * (1 + 0.55 * e)
    return center + p * spread


def pool2(a):
    h, w = a.shape
    return a.reshape(h // 2, 2, w // 2, 2).sum((1, 3))


def up2(a):
    """Snabb bilinjär uppskalning ×2."""
    h, w = a.shape
    r = np.empty((h, 2 * w), a.dtype)
    r[:, 0::2] = a
    r[:, 1::2] = (a + np.concatenate([a[:, 1:], a[:, -1:]], 1)) * 0.5
    out = np.empty((2 * h, 2 * w), a.dtype)
    out[0::2] = r
    out[1::2] = (r + np.concatenate([r[1:], r[-1:]], 0)) * 0.5
    return out


def render_chunk(job):
    (f0, f1, W, H, fps, clusters, C, TAU, env, level, trail, crf, preset, maxrate, gray, out) = job
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    vign = 1 - 0.6 * (((xx - W / 2) / (W / 2)) ** 2 + ((yy - H / 2) / (H * 0.75)) ** 2)
    bgc = (0.016, 0.016, 0.016) if gray else (0.010, 0.014, 0.030)
    bg = np.stack([bgc[0] * vign, bgc[1] * vign, bgc[2] * vign], -1).clip(0, 1).astype(np.float32)
    del yy, xx
    acc = np.zeros((3, H, W), np.float32)   # en kontinuerlig matris per färgkanal
    rng = np.random.default_rng(f0)
    warm = 20
    for f in range(max(0, f0 - warm), f1):
        acc *= trail
        idx_all, w_all = [], []
        for k, c in enumerate(clusters):
            e = float(env[f, c['band']])
            lv = float(level[f, c['band']])
            pts = particle_positions(c, C[f, k], TAU[f, k], e, H)
            xi = pts[:, 0].astype(np.int32)
            yi = pts[:, 1].astype(np.int32)
            ok = (xi >= 0) & (xi < W) & (yi >= 0) & (yi < H)
            bright = c['w'][ok] * (0.35 + 0.9 * e + 0.25 * lv)
            if c['band'] >= 3:   # diskant: skimrar
                bright = bright * rng.uniform(0.6, 1.4, ok.sum())
            idx_all.append(yi[ok] * W + xi[ok])
            w_all.append(bright[:, None] * c['col'][ok])
        idx = np.concatenate(idx_all)
        wts = np.concatenate(w_all)
        for ch in range(3):
            acc[ch] += np.bincount(idx, weights=wts[:, ch], minlength=W * H).reshape(H, W).astype(np.float32)
        # Tre lager mjukhet: luddiga kärnor, gloria (halv upplösning), dis (kvarts upplösning).
        light = np.empty((H, W, 3), np.float32)
        for ch in range(3):
            core = gaussian_filter(acc[ch], 1.8 * s)
            half = pool2(acc[ch])
            fuzz = gaussian_filter(half, 3.2 * s)
            haze = up2(gaussian_filter(pool2(half), 5.0 * s))
            light[..., ch] = core * 3.0 + up2(fuzz * 1.15 + haze * 0.55)
        img = bg + 1 - np.exp(-light)
        if f >= f0:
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
    clusters = make_clusters(args.seed, args.scale, args.gray)
    C, TAU = simulate_centers(clusters, env, level, fps, W, H, args.seed)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    tmp = tempfile.mkdtemp(prefix='particles-')
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, clusters, C, TAU, env, level,
             args.trail, args.crf, args.preset, args.maxrate, args.gray, os.path.join(tmp, f'del{k:03d}.mp4'))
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
    ap.add_argument('--seed', type=int, default=11)
    ap.add_argument('--trail', type=float, default=0.35, help='0 = inga svansar, 0.85 = långa')
    ap.add_argument('--scale', type=float, default=1.0, help='molnens storlek, 2 = dubbelt så stora')
    ap.add_argument('--gray', action='store_true', help='gråskala i stället för färg')
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    render(ap.parse_args())
