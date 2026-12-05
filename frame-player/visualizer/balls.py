#!/usr/bin/env python3
"""
Studsande bollar i takt till musik – renderar en 16:9-film lika lång som låten.

  python3 balls.py låt.mp3 film.mp4
  python3 balls.py låt.mp3 prov.mp4 --start 60 --seconds 15     # provbit
  python3 balls.py låt.mp3 film.mp4 --size 3840x2160            # 4K

100 bollar i olika färg och storlek. Ljudet delas i 5 frekvensband; varje band
har sin färg och 20 bollar. När ett band får ett anslag (kick, virvel, hi-hat …)
får dess bollar en skjuts uppåt och studsar sedan mot golvet med tyngdkraft.
Storlek och ljusstyrka pulserar med bandets energi.

Kräver: Python 3, numpy, ffmpeg.
"""
import argparse
import math
import subprocess
import sys

import numpy as np

# Band: (namn, lägsta Hz, högsta Hz, färg RGB 0-1)
BANDS = [
    ('sub',     25,    70, (1.00, 0.17, 0.30)),   # röd
    ('bas',     70,   250, (1.00, 0.55, 0.16)),   # orange
    ('lågmid', 250,  1200, (1.00, 0.86, 0.29)),   # gul
    ('högmid', 1200, 5000, (0.24, 0.90, 0.76)),   # turkos
    ('diskant', 5000, 16000, (0.45, 0.50, 1.00)), # blålila
]
N_BALLS = 40
SR = 44100
_l = np.array([-0.45, -0.55, 0.70]); LIGHT = _l / np.linalg.norm(_l)
_h = LIGHT + np.array([0, 0, 1.0]); HALF = _h / np.linalg.norm(_h)


def load_audio(path, start, seconds):
    cmd = ['ffmpeg', '-v', 'error']
    if start:
        cmd += ['-ss', str(start)]
    cmd += ['-i', path]
    if seconds:
        cmd += ['-t', str(seconds)]
    cmd += ['-ac', '1', '-ar', str(SR), '-f', 'f32le', '-']
    raw = subprocess.run(cmd, check=True, capture_output=True).stdout
    return np.frombuffer(raw, dtype=np.float32)


def analyze(audio, fps):
    """Bandenergi (0..1) och anslagsstyrka per videobildruta och band."""
    hop = SR / fps
    n_frames = int(math.ceil(len(audio) / hop))
    win = 4096
    window = np.hanning(win).astype(np.float32)
    freqs = np.fft.rfftfreq(win, 1 / SR)
    masks = [(freqs >= lo) & (freqs < hi) for _, lo, hi, _ in BANDS]
    padded = np.concatenate([np.zeros(win // 2, np.float32), audio, np.zeros(win, np.float32)])

    energy = np.zeros((n_frames, len(BANDS)), np.float32)
    for f in range(n_frames):
        s = int(f * hop)
        spec = np.abs(np.fft.rfft(padded[s:s + win] * window))
        for b, m in enumerate(masks):
            energy[f, b] = np.sqrt(np.mean(spec[m] ** 2))

    # Logaritmisk skala och normalisering per band (robust mot låtens nivå).
    e = np.log1p(energy * 50)
    lo = np.percentile(e, 5, axis=0)
    hi = np.percentile(e, 98, axis=0)
    level = np.clip((e - lo) / np.maximum(hi - lo, 1e-6), 0, 1)

    # Anslag: positiv förändring över ett glidande tröskelvärde, med spärrtid.
    flux = np.maximum(0, np.diff(level, axis=0, prepend=level[:1]))
    k = max(3, int(fps * 0.4))
    kernel = np.ones(k) / k
    onsets = np.zeros_like(level)
    refractory = [int(fps * x) for x in (0.7, 0.7, 0.7, 0.7, 0.7)]  # högst ett anslag per ~1,5 taktslag
    for b in range(len(BANDS)):
        mean = np.convolve(flux[:, b], kernel, mode='same')
        sq = np.convolve(flux[:, b] ** 2, kernel, mode='same')
        std = np.sqrt(np.maximum(sq - mean ** 2, 0))
        thr = mean + 1.6 * std + 0.06
        last = -10 ** 9
        for f in range(1, n_frames - 1):
            v = flux[f, b]
            if v > thr[f] and v >= flux[f - 1, b] and v >= flux[f + 1, b] and f - last >= refractory[b]:
                onsets[f, b] = min(1.0, v / (thr[f] + 1e-6) * 0.5 + level[f, b] * 0.5)
                last = f
    return level, onsets, n_frames


class Balls:
    def __init__(self, W, H, rng):
        self.W, self.H = W, H
        s = H / 1080.0
        n_per = N_BALLS // len(BANDS)
        self.band = np.repeat(np.arange(len(BANDS)), n_per)
        n = len(self.band)
        # Storlek: log-likformig; basbollar lite större, diskantbollar lite mindre.
        size_bias = np.array([1.35, 1.2, 1.0, 0.85, 0.7])[self.band]
        self.r0 = np.exp(rng.uniform(np.log(22), np.log(80), n)) * size_bias * s
        hue_jitter = rng.uniform(-0.08, 0.08, (n, 3))
        base = np.array([BANDS[b][3] for b in self.band])
        self.color = np.clip(base + hue_jitter, 0, 1).astype(np.float32)
        self.x = rng.uniform(self.r0, W - self.r0)
        self.y = H - self.r0 - rng.uniform(0, H * 0.5, n)
        self.vx = rng.normal(0, 60 * s, n)
        self.vy = np.zeros(n)
        self.g = 750.0 * s  # låg tyngdkraft = lugna, svävande studsar
        self.rng = rng
        self.s = s

    def step(self, dt, level, onset):
        H, W = self.H, self.W
        hit = onset[self.band]
        lvl = level[self.band]
        r = self.r0 * (1 + 0.28 * lvl)
        # Anslag: skjuts uppåt. Höjd beror på anslagets styrka; små bollar hoppar högre.
        # Bara bollar som är på väg ner eller nära golvet får skjuts – då studsar de i takt
        # i stället för att samlas i taket.
        ready = (self.vy >= 0) & (self.y > H * 0.62)
        kick = (hit > 0) & ready & (self.rng.random(len(hit)) < 0.35)  # ungefär var tredje boll per anslag
        if kick.any():
            height = (0.10 + 0.42 * hit[kick]) * H * (30 * self.s / self.r0[kick]) ** 0.3
            height *= self.rng.uniform(0.75, 1.15, kick.sum())
            # Hoppa till en absolut höjd över golvet, inte högre än ~70 % av bilden.
            above = np.maximum(H - r[kick] - self.y[kick], 0)
            target = np.minimum(height + above * 0.3, H * 0.7)
            self.vy[kick] = -np.sqrt(2 * self.g * np.maximum(target - above, H * 0.04))
            self.vx[kick] += self.rng.normal(0, 70 * self.s, kick.sum())
        self.vy += self.g * dt
        self.x += self.vx * dt
        self.y += self.vy * dt
        # Golv och tak
        floor = H - r
        below = self.y > floor
        self.y[below] = floor[below]
        self.vy[below] = -self.vy[below] * 0.45
        self.vy[below & (np.abs(self.vy) < 40 * self.s)] = 0
        top = self.y < r
        self.y[top] = r[top]
        self.vy[top] = np.abs(self.vy[top]) * 0.5
        # Väggar
        left = self.x < r
        right = self.x > W - r
        self.x[left] = r[left]
        self.x[right] = (W - r)[right]
        self.vx[left | right] *= -0.8
        self.vx *= 0.995
        return r, lvl


def simulate(W, H, fps, level, onsets, seed):
    """Fysik för hela låten i förväg (billigt), så att renderingen kan delas upp."""
    balls = Balls(W, H, np.random.default_rng(seed))
    n = level.shape[0]
    X = np.zeros((n, N_BALLS), np.float32)
    Y = np.zeros_like(X)
    R = np.zeros_like(X)
    L = np.zeros_like(X)
    for f in range(n):
        r, lvl = balls.step(1.0 / fps, level[f], onsets[f])
        X[f], Y[f], R[f], L[f] = balls.x, balls.y, r, lvl
    return X, Y, R, L, balls.color


def render_chunk(job):
    """Renderar bildrutor [f0, f1) till en egen videofil (utan ljud)."""
    (f0, f1, W, H, fps, X, Y, R, L, color, level, trail, crf, preset, maxrate, out) = job
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    vign = 1 - 0.55 * (((xx - W / 2) / (W / 2)) ** 2 + ((yy - H * 0.55) / (H * 0.8)) ** 2)
    floor = np.clip((yy - H * 0.72) / (H * 0.28), 0, 1) ** 1.5 * 0.07
    bg = np.stack([0.030 * vign + floor, 0.032 * vign + floor * 0.95, 0.045 * vign + floor * 0.9], -1).clip(0, 1).astype(np.float32)
    frame = bg.copy()
    glow_k = 1.9
    warm = 15  # bygg upp svansarna några bildrutor innan delen börjar
    for f in range(max(0, f0 - warm), f1):
        frame -= bg
        frame *= trail
        frame += bg
        x, y, r, lvl = X[f], Y[f], R[f], L[f]
        # Mjuka skuggor på golvet: mörkare och skarpare ju närmare golvet bollen är.
        for i in range(len(r)):
            rr = float(r[i])
            gap = max(0.0, H - (y[i] + rr))
            k = 1.0 / (1.0 + gap / (H * 0.25))
            sw, sh = rr * (1.1 + 0.6 * (1 - k)), rr * 0.18 + 4
            x0, x1 = int(max(0, x[i] - sw * 1.6)), int(min(W, x[i] + sw * 1.6))
            y0 = int(max(0, H - sh * 3))
            if x0 >= x1:
                continue
            ex = (xx[y0:H, x0:x1] - x[i]) / sw
            ey = (yy[y0:H, x0:x1] - (H - 2)) / sh
            shadow = np.exp(-(ex * ex + ey * ey) * 1.5) * 0.85 * k
            frame[y0:H, x0:x1] *= (1 - shadow)[..., None]
        for i in np.argsort(-r):  # stora först, små ovanpå
            rr = float(r[i])
            gr = rr * glow_k
            x0, x1 = int(max(0, x[i] - gr - 2)), int(min(W, x[i] + gr + 3))
            y0, y1 = int(max(0, y[i] - gr - 2)), int(min(H, y[i] + gr + 3))
            if x0 >= x1 or y0 >= y1:
                continue
            px = xx[y0:y1, x0:x1] - x[i]
            py = yy[y0:y1, x0:x1] - y[i]
            d = np.sqrt(px * px + py * py)
            body = np.clip(rr - d + 0.5, 0, 1)                       # kantutjämnad skiva
            # Klotets normal -> ljussättning (ljus snett uppifrån vänster, mot betraktaren).
            nx, ny = px / rr, py / rr
            nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
            diffuse = np.clip(nx * LIGHT[0] + ny * LIGHT[1] + nz * LIGHT[2], 0, 1)
            spec = np.clip(nx * HALF[0] + ny * HALF[1] + nz * HALF[2], 0, 1) ** 48
            rim = (1 - nz) ** 3
            e = float(lvl[i])
            col = color[i] * (0.75 + 0.45 * e)
            shade = col * (0.10 + 0.95 * diffuse)[..., None] \
                + (spec * (0.75 + 0.25 * e))[..., None] \
                + (rim * (0.15 + 0.35 * e))[..., None] * col
            halo = np.exp(-np.maximum(d - rr, 0) ** 2 / (2 * (rr * 0.25) ** 2)) * (d > rr)
            patch = frame[y0:y1, x0:x1]
            a = body[..., None]
            patch *= (1 - a)
            patch += a * shade
            patch += (halo * (0.04 + 0.22 * e))[..., None] * col
        if f >= f0:
            enc.stdin.write((np.clip(frame, 0, 1) ** (1 / 1.1) * 255).astype(np.uint8).tobytes())
    enc.stdin.close()
    enc.wait()
    return out


def render(args):
    import os
    import tempfile
    from concurrent.futures import ProcessPoolExecutor

    W, H = (int(v) for v in args.size.lower().split('x'))
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, anslag per band: '
          f'{(onsets > 0).sum(axis=0).tolist()}', file=sys.stderr)
    X, Y, R, L, color = simulate(W, H, fps, level, onsets, args.seed)

    workers = args.workers or max(1, (os.cpu_count() or 2))
    tmp = tempfile.mkdtemp(prefix='balls-')
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, X, Y, R, L, color, level,
             args.trail, args.crf, args.preset, args.maxrate, os.path.join(tmp, f'del{k:03d}.mp4'))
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
    cmd += ['-map', '0:v', '-map', '1:a', '-c:v', 'copy', '-c:a', 'aac', '-b:a', '256k',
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
    ap.add_argument('--seed', type=int, default=7)
    ap.add_argument('--trail', type=float, default=0.35, help='0 = inga svansar, 0.9 = långa')
    ap.add_argument('--crf', type=int, default=18)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--workers', type=int, default=0, help='0 = alla kärnor')
    ap.add_argument('--maxrate', default='', help='t.ex. 7M för att begränsa filstorleken')
    render(ap.parse_args())
