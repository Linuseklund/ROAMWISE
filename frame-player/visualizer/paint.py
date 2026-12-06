#!/usr/bin/env python3
"""
Verklighetstrogen tjock färg som rinner ner över hela skärmen i takt till musiken.

  python3 paint.py låt.mp3 film.mp4
  python3 paint.py låt.mp3 prov.mp4 --start 60 --seconds 30
  python3 paint.py låt.mp3 film.mp4 --size 3840x2160 --maxrate 8M

Färgen simuleras som en trögflytande hinna på en vägg (tunnfilmsflöde): flödet växer
med tjockleken i kubik, så tjocka partier rinner ifrån och bildar naturliga fingrar och
droppar, medan tunna partier blir kvar som ett halvgenomskinligt lager. Väggen har en
ojämn yta som får framkanterna att slingra sig.

Musiken: kraftiga slag häller nya, breda omgångar färg uppifrån (färgen följer
frekvensbandet), basen trycker på mer färg medan hällningen pågår och diskanten släpper
smala strålar. Ytan renderas blank och våt: reflexer från en mjuk ljuslåda, glans,
kontaktskugga mot väggen och tunna lager som lyser igenom.

Kräver: Python 3, numpy, scipy, opencv-python (cv2), ffmpeg.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import cv2
import numpy as np
from scipy.ndimage import gaussian_filter, gaussian_filter1d

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from balls import SR, analyze, load_audio  # noqa: E402
from particles import envelopes  # noqa: E402

# Riktiga färgpigment (ungefärliga), ett per frekvensband + vitt som extra.
PAINT = [
    (0.72, 0.06, 0.07),   # kadmiumröd   – sub-bas
    (0.92, 0.38, 0.04),   # orange       – bas
    (0.95, 0.72, 0.08),   # kadmiumgul   – låga mellan
    (0.02, 0.48, 0.47),   # turkos       – höga mellan
    (0.10, 0.14, 0.58),   # ultramarin   – diskant
]
WHITE = (0.90, 0.89, 0.86)
K_FLOW = 0.040           # flödeskoefficient: q = k·h³ (skärmhöjder/s)
DIFF = 3.6e-4             # utjämning (ytspänning)
H_CAP = 3.6              # tak för tjockleken vid hällningen


def make_pours(env, onsets, fps, seed, nx, aspect):
    rng = np.random.default_rng(seed)
    n = len(env)
    dt = 1.0 / fps
    pours = []
    last = -1e9
    last_band = -1
    for f in range(n):
        t = f * dt
        strong = onsets[f].max()
        if (t - last >= 4.0 and strong > 0.6) or t - last >= 9.0:
            band = int(np.argmax(onsets[f])) if strong > 0 else int(rng.integers(5))
            if band == last_band:
                band = int((band + rng.integers(1, 5)) % 5)
            last, last_band = t, band
            col = WHITE if rng.random() < 0.12 else PAINT[band]
            if rng.random() < 0.7:
                xa, xb = -0.05, 1.05
            else:
                w = rng.uniform(0.3, 0.75)
                xa = rng.uniform(-0.1, 1.0 - w * 0.6)
                xb = xa + w
            prof = gaussian_filter1d(rng.normal(0, 1, nx), rng.uniform(8, 16) * nx / 640, mode='wrap')
            prof = 1 + 1.1 * prof / (prof.std() + 1e-6)
            xs = (np.arange(nx) + 0.5) / nx
            edge = np.clip((xs - xa) / 0.03, 0, 1) * np.clip((xb - xs) / 0.03, 0, 1)
            pours.append(dict(f0=f, f1=f + int(rng.uniform(3.0, 6.0) * fps), band=band,
                              col=np.array(col, np.float32) * rng.uniform(0.93, 1.05),
                              rate=rng.uniform(0.3, 0.5), prof=np.clip(prof, 0.05, None) * edge,
                              y=rng.uniform(0.0, 0.03)))
        # Smala strålar på diskant/högmellan.
        for b in (3, 4):
            if onsets[f, b] > 0.5 and rng.random() < 0.18:
                xc = rng.uniform(0.02, 0.98)
                wdt = rng.uniform(0.006, 0.02)
                xs = (np.arange(nx) + 0.5) / nx
                prof = np.exp(-((xs - xc) * aspect / wdt) ** 2)
                pours.append(dict(f0=f, f1=f + int(rng.uniform(0.6, 1.6) * fps), band=b,
                                  col=np.array(PAINT[int(rng.integers(5))], np.float32),
                                  rate=rng.uniform(0.8, 1.3), prof=prof, y=rng.uniform(0.0, 0.03)))
    return pours


class Sim:
    """Tunnfilmsflöde på vertikal vägg. h = tjocklek, C = färgen i ytan."""

    def __init__(self, nx, ny, wet, fps, env):
        self.nx, self.ny = nx, ny
        self.dy = 1.0 / ny
        self.h = np.zeros((ny, nx), np.float32)
        self.C = np.zeros((3, ny, nx), np.float32)
        self.wet = wet
        self.fps = fps
        self.env = env
        yy = (np.arange(ny) + 0.5) / ny
        self.yy = yy[:, None]
        gy, gx = np.mgrid[0:ny, 0:nx].astype(np.float32)
        self.gx, self.gy = gx, gy
        self.flow = 0.0
        # Omrörningsfält: rinnande färg drar med sig grannfärgerna i slingor (marmorering).
        r = np.random.default_rng(7)
        self.stir = [gaussian_filter(r.normal(0, 1, (ny, nx)), (6 * ny / 270, 3 * ny / 270)).astype(np.float32)
                     for _ in range(2)]
        for m in self.stir:
            m /= m.std() + 1e-6

    def state(self):
        return self.h.copy(), self.C.copy(), self.flow

    def set_state(self, st):
        self.h, self.C, self.flow = st[0].copy(), st[1].copy(), st[2]

    def step(self, f, pours):
        dtf = 1.0 / self.fps
        # Hällningar: tillför färg nära sin starthöjd.
        for p in pours:
            if p['f0'] <= f < p['f1']:
                age = (f - p['f0']) / self.fps
                ramp = min(1.0, age / 0.4) * min(1.0, (p['f1'] - f) / (0.5 * self.fps))
                bass = max(self.env[f, 0], self.env[f, 1])
                vert = np.exp(-((self.yy - p['y']) / 0.02) ** 2).astype(np.float32)
                add = (p['rate'] * ramp * (0.6 + 0.8 * bass) * dtf / 0.035) * vert * p['prof'][None, :]
                add *= np.clip((H_CAP - self.h) / H_CAP, 0, 1)
                cover = add / (add + 0.14)      # blandas delvis med färgen som redan finns
                cover = np.maximum(cover, np.exp(-self.h / 0.04))   # på bar vägg: ren kulör, ingen inblandning
                for c in range(3):
                    self.C[c] += (p['col'][c] - self.C[c]) * cover
                self.h += add
        # Flöde: upwind, med deltidssteg för stabilitet.
        hmax = float(self.h.max())
        vmax = 3 * K_FLOW * float(self.wet.max()) * hmax * hmax
        nsub = max(1, int(np.ceil(vmax * dtf / (self.dy * 0.8))))
        nsub = max(nsub, int(np.ceil(dtf * 4 * DIFF / (self.dy * self.dy) / 0.8)))
        dt = dtf / nsub
        k = K_FLOW * self.wet
        for _ in range(nsub):
            h = self.h
            q = k * h * h * h
            dh = np.empty_like(h)
            dh[0] = -q[0]
            dh[1:] = q[:-1] - q[1:]
            # Utjämning (ytspänning) av tjockleken.
            lap = np.zeros_like(h)
            lap[1:-1, :] += h[2:, :] + h[:-2, :] - 2 * h[1:-1, :]
            lap[:, 1:-1] += h[:, 2:] + h[:, :-2] - 2 * h[:, 1:-1]
            self.h = np.maximum(h + dt / self.dy * dh + dt * DIFF / (self.dy * self.dy) * lap, 0)
        # Ytans färg följer ytans hastighet (1,5 × medel), bakåtspårning en gång per bildruta.
        vs = 1.5 * k * self.h * self.h
        move = vs * dtf / self.dy                       # celler per bildruta
        src_y = (self.gy - move).astype(np.float32)
        ph = f * 0.004
        side = (self.stir[0] * np.cos(ph) + self.stir[1] * np.sin(ph)) * 0.9 * np.minimum(move, 2.0)
        src_x = (self.gx - side).astype(np.float32)
        for c in range(3):
            cc = cv2.remap(self.C[c], src_x, src_y, cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
            self.C[c] = cv2.GaussianBlur(cc, (0, 0), 0.4)   # färgerna flyter mjukt ihop
        self.flow += float(np.mean(vs)) * dtf


def make_wet(nx, ny, seed):
    """Väggens ojämnhet: hur lätt färgen rinner på varje ställe."""
    rng = np.random.default_rng(seed + 99)
    a = gaussian_filter(rng.normal(0, 1, (ny, nx)), 14 * nx / 640)
    b = gaussian_filter(rng.normal(0, 1, (ny, nx)), 40 * nx / 640)
    w = 1 + 0.18 * a / a.std() + 0.2 * b / b.std()
    return np.clip(w, 0.35, 1.9).astype(np.float32)


def env_light(rx, ry):
    """Studiomiljö som speglas i den blanka färgen: två ljuslådor + svagt tak."""
    def box(cx, cy, hx, hy, soft):
        return (np.clip((hx - np.abs(rx - cx)) / soft, 0, 1) * np.clip((hy - np.abs(ry - cy)) / soft, 0, 1))
    r2 = rx * rx + ry * ry
    return 3.2 * box(-0.22, -0.30, 0.24, 0.15, 0.14) + 1.4 * box(0.38, -0.18, 0.07, 0.25, 0.10) \
        + 1.2 * np.clip(-ry, 0, 1) + 0.9 * np.exp(-r2 / 0.02)


def render_chunk(job):
    (f0, f1, W, H, fps, nx, ny, wet, env, pours, state0, crf, preset, maxrate, out) = job
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{W}x{H}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if H > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    sim = Sim(nx, ny, wet, fps, env)
    sim.set_state(state0)
    # Vägg: mörk, lite ojämn puts.
    rng = np.random.default_rng(1)
    lo = cv2.resize(gaussian_filter(rng.normal(0, 1, (ny, nx)), 6).astype(np.float32), (W, H),
                    interpolation=cv2.INTER_CUBIC)
    grain = gaussian_filter(rng.normal(0, 1, (H, W)).astype(np.float32), 0.8 * s)
    wall = 0.085 + 0.012 * lo / (lo.std() + 1e-6) + 0.008 * grain
    wall = (wall[..., None] * np.array([1.0, 0.98, 0.95], np.float32)).astype(np.float32)
    pig = cv2.resize(gaussian_filter(rng.normal(0, 1, (ny, nx)), 6).astype(np.float32), (W, H))
    pig /= pig.std() + 1e-6
    del lo, grain
    st = rng.normal(0, 1, (H // 4, W // 4)).astype(np.float32)
    st = gaussian_filter(st, (12 * s, 2.5 * s), mode='wrap')     # periodisk -> ingen söm
    stria = cv2.resize(st / (st.std() + 1e-6), (W, H), interpolation=cv2.INTER_LINEAR)
    hs = 55.0 * s                       # visuell höjd (px per tjockleksenhet)
    Lk = np.array([-0.35, -0.6, 0.72], np.float32)
    Lk /= np.linalg.norm(Lk)
    Hk = Lk + np.array([0, 0, 1], np.float32)
    Hk /= np.linalg.norm(Hk)
    sh_dx, sh_dy = int(5 * s), int(8 * s)
    for f in range(f0, f1):
        sim.step(f, pours)
        h = cv2.resize(sim.h, (W, H), interpolation=cv2.INTER_CUBIC)
        h = np.maximum(h, 0)
        h = cv2.GaussianBlur(h, (0, 0), 4.0 * s)
        # Flytränder: långsträckta ojämnheter som glider nedåt där färgen rinner.
        sh = int(sim.flow * H * 0.6) % H
        strie = np.roll(stria, sh, 0)
        speed = np.clip(cv2.resize(K_FLOW * sim.wet * sim.h * sim.h, (W, H)) / 0.06, 0, 1)
        hr = h + 0.007 * h * strie * (0.3 + 0.7 * speed)
        C = np.stack([cv2.resize(sim.C[c], (W, H), interpolation=cv2.INTER_LINEAR) for c in range(3)], -1)
        C = np.clip(C, 0, 1)
        alpha = 1 - np.exp(-h / 0.06)
        # Normaler.
        gy, gx = np.gradient(hr * hs)
        nz = 1 / np.sqrt(1 + gx * gx + gy * gy)
        nx_, ny_ = -gx * nz, -gy * nz
        ndl = np.clip(nx_ * Lk[0] + ny_ * Lk[1] + nz * Lk[2], 0, 1)
        ndh = np.clip(nx_ * Hk[0] + ny_ * Hk[1] + nz * Hk[2], 0, 1)
        rx, ry = 2 * nz * nx_, 2 * nz * ny_
        fres = 0.04 + 0.96 * (1 - nz) ** 5
        refl = (env_light(rx, ry) * fres * 0.7 + ndh ** 60 * 0.35 + ndh ** 10 * 0.08) * alpha
        # Färgens kropp: tjockare = mättare/mörkare; lite ljus från sidan.
        # Fyllig kropp: tjock färg djupare och mättad, tunna kanter ljusare (ljus tränger in).
        depth = np.exp(-h * 0.7)
        body = C ** (1.0 + 0.35 * (1 - depth))[..., None] * (0.70 + 0.30 * depth)[..., None]
        body = body * (1 + 0.025 * pig)[..., None]
        # Hålkälsskugga: fåror och veck mellan tjocka partier blir mörkare.
        cav = np.clip((cv2.GaussianBlur(h, (0, 0), 10 * s) - h) * 1.2, 0, 0.45)
        diffuse = ((0.40 + 0.72 * ndl / Lk[2]) * (1 - cav))[..., None]
        # Kontaktskugga på väggen bredvid tjock färg.
        shadow = cv2.GaussianBlur(np.roll(np.roll(h, sh_dy, 0), sh_dx, 1), (0, 0), 7 * s)
        wall_sh = wall * (1 - 0.6 * np.clip(shadow * 1.5, 0, 1))[..., None]
        img = wall_sh * (1 - alpha[..., None]) + body * diffuse * alpha[..., None] + refl[..., None]
        img = 1 - np.exp(-img * 1.3)           # mjuk högdager
        enc.stdin.write((np.clip(img, 0, 1) ** (1 / 1.1) * 255).astype(np.uint8).tobytes())
    enc.stdin.close()
    enc.wait()
    open(out + '.ok', 'w').close()      # markerar att delen är klar (för --resume)
    return out


def render(args):
    W, H = (int(v) for v in args.size.lower().split('x'))
    assert W % 8 == 0 and H % 8 == 0, 'Bredd och höjd måste vara delbara med 8'
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    env = envelopes(level, onsets, fps)
    ny = args.sim
    nx = int(round(ny * W / H))
    pours = make_pours(env, onsets, fps, args.seed, nx, W / H)
    wet = make_wet(nx, ny, args.seed)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor, {len(pours)} hällningar', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    # Simulera hela låten en gång för att få startläget för varje del.
    print('Simulerar flödet …', file=sys.stderr)
    sim = Sim(nx, ny, wet, fps, env)
    states = []
    for k in range(n_chunks):
        states.append(sim.state())
        for f in range(bounds[k], bounds[k + 1]):
            sim.step(f, pours)
    tmp = args.resume or tempfile.mkdtemp(prefix='paint-')
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, nx, ny, wet, env, pours, states[k],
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
    ap.add_argument('--seed', type=int, default=5)
    ap.add_argument('--sim', type=int, default=270, help='simuleringens höjd i celler')
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    ap.add_argument('--resume', default='', help='mapp med redan renderade delar att fortsätta från')
    render(ap.parse_args())
