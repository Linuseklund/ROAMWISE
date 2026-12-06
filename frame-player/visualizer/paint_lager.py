#!/usr/bin/env python3
"""
Tjock färg som rinner ner över hela skärmen i takt till musiken – 16:9-film lika lång som låten.

  python3 paint_lager.py låt.mp3 film.mp4
  python3 paint_lager.py låt.mp3 prov.mp4 --start 60 --seconds 30
  python3 paint_lager.py låt.mp3 film.mp4 --size 3840x2160 --maxrate 7M

Lager på lager av tjock, blank färg väller in från överkanten och rinner ner över hela
bilden. Varje nytt lager startar på ett kraftigt anslag och får färg efter det
frekvensband som slog (röd sub-bas, orange bas, gul låga mellan, turkos höga mellan,
blålila diskant). Framkanten är en tjock, blank vulst med fingrar som rinner olika
fort – fortare när musiken trycker på – och färgen har flytränder som glider nedåt.
Det nya lagret rinner över det gamla tills det täcker hela skärmen.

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
from particles import envelopes, up2  # noqa: E402

PAINT = [  # fylliga färgtoner per frekvensband
    (0.86, 0.10, 0.16), (0.98, 0.45, 0.06), (0.98, 0.80, 0.12),
    (0.08, 0.72, 0.66), (0.36, 0.34, 0.92),
]


def make_layers(env, onsets, fps, seed, min_gap, max_gap):
    """Ett nytt färglager på kraftiga anslag (minst min_gap s isär, senast efter max_gap s)."""
    rng = np.random.default_rng(seed)
    n = len(env)
    dt = 1.0 / fps
    layers = []
    last = -1e9
    last_band = -1
    for f in range(n):
        t = f * dt
        strong = onsets[f].max()
        if not ((t - last >= min_gap and strong > 0.6) or t - last >= max_gap):
            continue
        band = int(np.argmax(onsets[f])) if strong > 0 else int(rng.integers(5))
        if band == last_band:
            band = int((band + rng.integers(1, 5)) % 5)
        last, last_band = t, band
        col = np.clip(np.array(PAINT[band]) * rng.uniform(0.9, 1.05) + rng.normal(0, 0.03, 3), 0, 1)
        nf = int(rng.integers(12, 22))
        lay = dict(
            f0=f, band=band, col=col.astype(np.float32),
            fx=rng.uniform(-0.05, 1.05, nf),          # fingrarnas läge (andel av bredden)
            fw=rng.uniform(0.025, 0.09, nf),          # halvbredd (andel av höjden)
            fl=rng.uniform(0.05, 0.35, nf),           # hur långt före kanten de når
            ft=rng.uniform(1.5, 6.0, nf),             # hur fort de växer (s)
            wav=rng.uniform(0, 6.3, 3),
            rk=rng.uniform(25, 70, 3), rp=rng.uniform(0, 6.3, 3),   # flytränder
            thick=rng.uniform(0.8, 1.2),
        )
        # Kantens läge: rinner fortare när lagrets band (och helheten) är starkt.
        e = env[f:, band]
        tt = np.arange(n - f) * dt
        v = rng.uniform(0.07, 0.12) * np.minimum(1, 0.35 + tt / 2.0) * (1 + 1.3 * e)
        lay['base'] = -0.12 + np.concatenate([[0], np.cumsum(v[:-1]) * dt])
        lay['flow'] = np.cumsum(v) * dt
        full = np.nonzero(lay['base'] > 1.08)[0]           # då täcker lagret allt
        lay['f_full'] = f + (int(full[0]) if len(full) else n)
        layers.append(lay)
    return layers


def front(lay, i, xs, W, H, fps):
    """Framkantens y (pixlar) för varje kolumn."""
    age = i / fps
    base = lay['base'][i] * H
    xn = xs / W
    y = base + H * 0.012 * (np.sin(xn * 9 + lay['wav'][0] + age * 0.3)
                            + 0.6 * np.sin(xn * 23 + lay['wav'][1] - age * 0.5))
    grow = lay['fl'] * (1 - np.exp(-age / lay['ft']))
    for k in range(len(lay['fx'])):
        d = (xs - lay['fx'][k] * W) / (lay['fw'][k] * H)
        m = np.abs(d) < 1
        if m.any():
            y[m] = np.maximum(y[m], base + grow[k] * H * np.sqrt(1 - d[m] ** 2) ** 0.6)
    return y


def render_chunk(job):
    (f0, f1, W, H, fps, layers, crf, preset, maxrate, out) = job
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    H2, W2 = H // 2, W // 2                         # höjdkartan räknas i halv upplösning
    xs = np.arange(W, dtype=np.float32)
    xs2 = xs[::2]
    rows = np.arange(H, dtype=np.float32)[:, None]
    rows2 = np.arange(H2, dtype=np.float32)[:, None] * 2
    bg = np.full((H, W, 3), 0.03, np.float32)
    Ld = np.array([-0.4, -0.7, 0.6], np.float32)
    Ld /= np.linalg.norm(Ld)
    Hh = Ld + np.array([0, 0, 1], np.float32)
    Hh /= np.linalg.norm(Hh)
    aa = 1.5 * s
    for f in range(f0, f1):
        live = [la for la in layers if la['f0'] <= f]
        for j in range(len(live) - 1, -1, -1):       # lager under ett heltäckande lager syns inte
            if live[j]['f_full'] <= f:
                live = live[j:]
                break
        canvas = bg.copy()
        hgt = np.zeros((H2, W2), np.float32)
        for la in live:
            i = f - la['f0']
            fr = front(la, i, xs, W, H, fps)
            cov = np.clip((fr[None, :] - rows) / aa + 0.5, 0, 1)
            canvas *= (1 - cov[..., None])
            canvas += cov[..., None] * la['col']
            # Tjocklek: jämn bädd + tjock vulst vid kanten + flytränder som glider nedåt.
            dist = fr[::2][None, :] - rows2
            inside = np.clip(dist / (aa * 2) + 0.5, 0, 1)
            rim = np.exp(-np.maximum(dist, 0) / (26 * s))
            yy = (rows2 - la['flow'][i] * H) / H
            xn = xs2[None, :] / W
            rid = (0.35 * np.sin(xn * la['rk'][0] + la['rp'][0] + 1.5 * np.sin(yy * 3.0 + la['rp'][1]))
                   + 0.2 * np.sin(xn * la['rk'][1] * 2.1 + la['rp'][2] + 2.0 * np.sin(yy * 5.0)))
            h = (1.0 + 2.2 * rim + 0.5 * rid) * la['thick'] * 9 * s
            hgt = hgt * (1 - inside) + (hgt * 0.15 + h) * inside
        hb = gaussian_filter(hgt, 1.5 * s)
        gy, gx = np.gradient(hb, 2.0)
        k = 1.4
        nz = 1 / np.sqrt(1 + (k * gx) ** 2 + (k * gy) ** 2)
        nx, ny = -k * gx * nz, -k * gy * nz
        ndl = nx * Ld[0] + ny * Ld[1] + nz * Ld[2]
        ndh = np.clip(nx * Hh[0] + ny * Hh[1] + nz * Hh[2], 0, 1)
        shade = up2((1.0 + 0.45 * (ndl - Ld[2])).astype(np.float32))[:H, :W]
        spec = up2((ndh ** 80 * 0.85 + ndh ** 14 * 0.10).astype(np.float32))[:H, :W]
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
    layers = make_layers(env, onsets, fps, args.seed, args.min_gap, args.max_gap)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, {len(layers)} färglager', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    tmp = tempfile.mkdtemp(prefix='paint-')
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, layers,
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
    ap.add_argument('--min-gap', dest='min_gap', type=float, default=5.0, help='minst s mellan nya lager')
    ap.add_argument('--max-gap', dest='max_gap', type=float, default=11.0, help='senast s till nytt lager')
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    render(ap.parse_args())
