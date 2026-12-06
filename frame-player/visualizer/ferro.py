#!/usr/bin/env python3
"""
En svävande klump ferrofluid som reagerar på musikens frekvenser – 16:9-film lika lång som låten.

  python3 ferro.py låt.m4a film.mp4
  python3 ferro.py låt.m4a prov.mp4 --start 60 --seconds 15
  python3 ferro.py låt.m4a film.mp4 --size 3840x2160 --maxrate 8M

Klumpen är svart, blank vätska som speglar ett studioljus. Ytan är indelad i fem
områden, ett per frekvensband (sub, bas, lågmid, högmid, diskant). När ett band
låter reser sig taggar i dess område, som när ett magnetfält slås på. Låga band ger
breda, tunga taggar och högre band ger smala nålar. Basslagen får hela klumpen att
pulsera, och diskanten får taggarna att darra. Bilden raymarchas mot en
radiell höjdkarta på sfären.

Kräver: Python 3, numpy, scipy, opencv-python-headless, ffmpeg.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor

import cv2
import numpy as np
from scipy.ndimage import gaussian_filter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from balls import SR, analyze, load_audio  # noqa: E402
from particles import envelopes  # noqa: E402

cv2.setNumThreads(1)

TH, TW = 512, 1024         # höjdkartans upplösning (latitud x longitud)
N_SPIKES = 320
W0 = 0.135                 # taggarnas basradie (radianer)
H_MAX = 0.36               # största tagghöjd (klumpens radie = 1)
R_MAX = 1.0 + 0.09 + 0.06 + H_MAX * 1.15   # yttre gräns för strålarna
CAM_D = 4.3
BAND_WIDTH = np.array([1.35, 1.2, 1.0, 0.8, 0.62])   # tagg-bredd per band
BAND_HEIGHT = np.array([0.95, 1.0, 0.95, 0.85, 0.7])


def asym(x, fps, att, rel):
    a1 = 1 - np.exp(-1.0 / (fps * att))
    a2 = 1 - np.exp(-1.0 / (fps * rel))
    out = np.empty_like(x)
    acc = x[0].copy()
    for i in range(len(x)):
        d = x[i] - acc
        acc = acc + d * np.where(d > 0, a1, a2)
        out[i] = acc
    return out


def make_params(level, onsets, fps):
    n = len(level)
    dt = 1.0 / fps
    g = asym(level, fps, 0.05, 0.28)
    g = np.clip((g - 0.22) / 0.78, 0, 1) ** 1.35
    kick = envelopes(level, onsets, fps, release=0.3)
    loud = asym(level.mean(1), fps, 0.6, 1.5)
    treb = asym(level[:, 4], fps, 0.03, 0.12)
    mid = asym(level[:, 2:4].mean(1), fps, 0.4, 1.0)
    tau = np.cumsum(dt * (0.06 + 0.14 * loud + 0.06 * mid))
    bk = np.maximum(kick[:, 0], kick[:, 1])
    return dict(g=g.astype(np.float32), kick=kick.astype(np.float32), loud=loud, treb=treb,
                mid=mid, tau=tau, bk=bk, t=np.arange(n) / fps)


def rot(yaw, pitch, roll):
    cy, sy, cp, sp, cr, sr = np.cos(yaw), np.sin(yaw), np.cos(pitch), np.sin(pitch), np.cos(roll), np.sin(roll)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    Rz = np.array([[cr, -sr, 0], [sr, cr, 0], [0, 0, 1]])
    return Rz @ Rx @ Ry


def fib_sphere(n):
    i = np.arange(n) + 0.5
    y = 1 - 2 * i / n
    r = np.sqrt(1 - y * y)
    th = np.pi * (3 - np.sqrt(5)) * i
    return np.stack([r * np.sin(th), y, r * np.cos(th)], 1)


class Field:
    """Klumpens radie som funktion av riktning, lagrad som latitud/longitud-karta."""

    def __init__(self, seed):
        rng = np.random.default_rng(seed)
        self.lat = (np.pi / 2 - (np.arange(TH) + 0.5) * np.pi / TH).astype(np.float32)
        self.lon = (-np.pi + (np.arange(TW) + 0.5) * 2 * np.pi / TW).astype(np.float32)
        cl, sl = np.cos(self.lat)[:, None], np.sin(self.lat)[:, None]
        self.U = np.stack([cl * np.sin(self.lon)[None], np.broadcast_to(sl, (TH, TW)),
                           cl * np.cos(self.lon)[None]], -1).astype(np.float32)
        s = fib_sphere(N_SPIKES)
        s += rng.normal(0, 0.035, s.shape)
        self.S = (s / np.linalg.norm(s, axis=1, keepdims=True)).astype(np.float32)
        self.slat = np.arcsin(np.clip(self.S[:, 1], -1, 1))
        self.slon = np.arctan2(self.S[:, 0], self.S[:, 2])
        self.ph = rng.uniform(0, 2 * np.pi, N_SPIKES)
        self.om = rng.uniform(9, 17, N_SPIKES)
        self.hv = rng.uniform(0.82, 1.12, N_SPIKES)
        c = fib_sphere(5) @ rot(0.4, 0.9, 0.2).T
        self.C0 = c
        self.wob_ax = fib_sphere(4) @ rot(1.1, 0.3, 0.7).T
        self.wob_ph = rng.uniform(0, 2 * np.pi, 4)
        self.rip_d = rng.normal(size=(6, 3))
        self.rip_d /= np.linalg.norm(self.rip_d, axis=1, keepdims=True)
        self.rip_f = rng.uniform(22, 38, 6)
        self.rip_p = rng.uniform(0, 2 * np.pi, 6)

    def band_weights(self, tau):
        C = self.C0 @ rot(0.31 * tau, 0.17 * np.sin(0.23 * tau), 0.11 * tau).T
        e = np.exp(7.0 * (self.S @ C.T))
        return e / e.sum(1, keepdims=True)

    def build(self, P, f):
        g, kick = P['g'][f], P['kick'][f]
        tau, t = P['tau'][f], P['t'][f]
        U = self.U
        r = np.full((TH, TW), 1.0 + 0.055 * P['bk'][f] + 0.03 * P['loud'][f], np.float32)
        # Mjuk, långsam formändring (klumpen andas och gungar).
        amp = 0.035 + 0.05 * P['mid'][f]
        for k in range(4):
            c = U @ self.wob_ax[k].astype(np.float32)
            r += (amp * np.sin(0.7 * tau * (k + 1) + self.wob_ph[k]) * (1.5 * c * c - 0.5)).astype(np.float32)
        # Fina krusningar av diskanten.
        tr = P['treb'][f]
        if tr > 0.02:
            for k in range(6):
                r += (0.0045 * tr * np.sin(U @ (self.rip_d[k] * self.rip_f[k]).astype(np.float32)
                                         + self.rip_p[k] + t * 9)).astype(np.float32)
        # Taggar: höjd och bredd från bandens vikter.
        Wb = self.band_weights(tau)
        drive = Wb @ (BAND_HEIGHT * (0.8 * g + 0.4 * kick))
        h = H_MAX * np.clip(0.06 * P['loud'][f] + drive, 0, 1.15) * self.hv
        h *= 1 + 0.22 * tr * np.sin(self.om * t + self.ph)
        w = W0 * (Wb @ BAND_WIDTH) * (0.85 + 0.3 * np.clip(drive, 0, 1))
        dl = np.pi / TH
        for i in np.nonzero(h > 0.004)[0]:
            wi = w[i]
            j0 = max(0, int((np.pi / 2 - self.slat[i] - wi) / dl))
            j1 = min(TH, int((np.pi / 2 - self.slat[i] + wi) / dl) + 2)
            cosm = max(np.cos(min(abs(self.slat[i]) + wi, np.pi / 2)), 0.02)
            span = min(np.pi, wi / cosm)
            k0 = int((self.slon[i] - span + np.pi) / (2 * np.pi) * TW) - 1
            k1 = int((self.slon[i] + span + np.pi) / (2 * np.pi) * TW) + 2
            if k1 - k0 >= TW:
                k0, k1 = 0, TW
            cols = np.arange(k0, k1) % TW
            rows = np.arange(j0, j1)
            win = U[rows[:, None], cols[None, :]]
            c = win @ self.S[i]
            a = np.sqrt(np.maximum(0, (1 - c) / (1 - np.cos(wi))))
            prof = np.where(a < 1, (1 - np.minimum(a, 1)) ** 1.85, 0).astype(np.float32)
            r[rows[:, None], cols[None, :]] += h[i] * prof
        # Fördjupningar mellan taggarna blir mörkare (skuggning).
        r = gaussian_filter(r, (0.7, 1.0), mode=('nearest', 'wrap'))
        cav = np.clip((gaussian_filter(r, (7, 13), mode=('nearest', 'wrap')) - r) * 9, 0, 0.75)
        # Lutning i kartan (för normalerna), räknad exakt i stället för med finita skillnader.
        gy = np.gradient(r, axis=0)
        gx = 0.5 * (np.roll(r, -1, 1) - np.roll(r, 1, 1))
        return pad(r), pad(1 - cav), pad(gx), pad(gy)


def pad(tex):
    t = np.concatenate([tex[:, -3:], tex, tex[:, :3]], 1)
    return np.ascontiguousarray(np.concatenate([t[:1], t[:1], t, t[-1:], t[-1:]], 0)).astype(np.float32)


def sample(tex, u, interp=cv2.INTER_LINEAR):
    """Läs kartan i riktningarna u (N,3)."""
    n = len(u)
    lon = np.arctan2(u[:, 0], u[:, 2])
    lat = np.arcsin(np.clip(u[:, 1], -1, 1))
    x = (lon + np.pi) / (2 * np.pi) * TW - 0.5 + 3
    y = (np.pi / 2 - lat) / np.pi * TH - 0.5 + 2
    cols = 4096
    rows = -(-n // cols)
    mx = np.zeros(rows * cols, np.float32)
    my = np.zeros(rows * cols, np.float32)
    mx[:n] = x
    my[:n] = y
    out = cv2.remap(tex, mx.reshape(rows, cols), my.reshape(rows, cols), interp,
                    borderMode=cv2.BORDER_REPLICATE)
    return out.reshape(-1)[:n]


def march(o, d, tex):
    """Första träffen längs strålarna o + t*d (objektets koordinater). Returnerar t (nan = miss)."""
    n = len(d)
    b = d @ o
    c = o @ o - R_MAX * R_MAX
    disc = b * b - c
    T = np.full(n, np.nan, np.float32)
    idx = np.nonzero(disc > 0)[0]
    sq = np.sqrt(disc[idx])
    t = (-b[idx] - sq).astype(np.float32)
    tfar = (-b[idx] + sq).astype(np.float32)
    dd = d[idx]
    tp = t.copy()
    for _ in range(110):
        if len(idx) == 0:
            break
        p = o + t[:, None] * dd
        rp = np.sqrt((p * p).sum(1))
        f = rp - sample(tex, p / rp[:, None])
        hit = f < 0
        if hit.any():
            lo, hi = tp[hit], t[hit]
            ddh = dd[hit]
            for _ in range(6):
                m = 0.5 * (lo + hi)
                q = o + m[:, None] * ddh
                rq = np.sqrt((q * q).sum(1))
                inside = rq - sample(tex, q / rq[:, None]) < 0
                hi = np.where(inside, m, hi)
                lo = np.where(inside, lo, m)
            T[idx[hit]] = 0.5 * (lo + hi)
        tp = t
        t = t + np.maximum(f * 0.3, 0.0035)
        keep = ~hit & (t < tfar)
        idx, t, tp, tfar, dd = idx[keep], t[keep], tp[keep], tfar[keep], dd[keep]
    return T


def sample_exact(tex, u):
    """Bilinjär läsning med full precision (cv2.remap avrundar vikterna till 1/32)."""
    lon = np.arctan2(u[:, 0], u[:, 2])
    lat = np.arcsin(np.clip(u[:, 1], -1, 1))
    x = (lon + np.pi) / (2 * np.pi) * TW - 0.5 + 3
    y = np.clip((np.pi / 2 - lat) / np.pi * TH - 0.5 + 2, 0, tex.shape[0] - 1.001)
    x0 = np.floor(x).astype(np.int32)
    y0 = np.floor(y).astype(np.int32)
    fx = (x - x0)[:, None] if tex.ndim == 3 else (x - x0)
    fy = (y - y0)[:, None] if tex.ndim == 3 else (y - y0)
    a = tex[y0, x0] * (1 - fx) + tex[y0, x0 + 1] * fx
    b = tex[y0 + 1, x0] * (1 - fx) + tex[y0 + 1, x0 + 1] * fx
    return a * (1 - fy) + b * fy, lon, lat


def normals(u, tex, grad):
    """Normal ur radiens lutning på sfären: n ~ u - grad_s(r) / r."""
    g, lon, lat = sample_exact(grad, u)
    r, _, _ = sample_exact(tex, u)
    drlat = -g[:, 1] / (np.pi / TH)
    drlon = g[:, 0] / (2 * np.pi / TW)
    cl = np.maximum(np.cos(lat), 0.03)
    sl, so, co = np.sin(lat), np.sin(lon), np.cos(lon)
    e_lat = np.stack([-sl * so, np.cos(lat), -sl * co], 1)
    e_lon = np.stack([co, np.zeros_like(co), -so], 1)
    nrm = u - (drlat[:, None] * e_lat + (drlon / cl)[:, None] * e_lon) / r[:, None]
    return (nrm / np.linalg.norm(nrm, axis=1, keepdims=True)).astype(np.float32)


def normals_fd(u, tex):
    """Ytnormaler ur radiekartan med bikubisk läsning (mjuka reflexer)."""
    a = np.where(np.abs(u[:, 1:2]) < 0.9, np.array([[0, 1, 0]], np.float32), np.array([[1, 0, 0]], np.float32))
    t1 = np.cross(u, a)
    t1 /= np.linalg.norm(t1, axis=1, keepdims=True)
    t2 = np.cross(u, t1)
    e = np.float32(1.2 * np.pi / TH)
    u1 = u + e * t1
    u1 /= np.linalg.norm(u1, axis=1, keepdims=True)
    u2 = u + e * t2
    u2 /= np.linalg.norm(u2, axis=1, keepdims=True)
    p0 = sample(tex, u, cv2.INTER_CUBIC)[:, None] * u
    p1 = sample(tex, u1, cv2.INTER_CUBIC)[:, None] * u1
    p2 = sample(tex, u2, cv2.INTER_CUBIC)[:, None] * u2
    nrm = np.cross(p1 - p0, p2 - p0)
    nrm /= np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9
    nrm *= np.sign((nrm * u).sum(1, keepdims=True) + 1e-9)
    return nrm


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def panel(R, c, up, hw, hh, soft):
    c = np.asarray(c, np.float32)
    c /= np.linalg.norm(c)
    up = np.asarray(up, np.float32)
    ax = np.cross(up, c)
    ax /= np.linalg.norm(ax)
    ay = np.cross(c, ax)
    dc = R @ c
    ok = dc > 0.05
    a = (R @ ax) / np.maximum(dc, 0.05)
    b = (R @ ay) / np.maximum(dc, 0.05)
    return ok * smoothstep(hw + soft, hw - soft, np.abs(a)) * smoothstep(hh + soft, hh - soft, np.abs(b))


def env_light(R, P, f):
    bass = P['bk'][f]
    tr = P['treb'][f]
    lo = P['g'][f][:2].max()
    hi = P['g'][f][3:].max()
    top = panel(R, (0.15, 1, 0.45), (0, 0, -1), 0.6, 0.38, 0.22)[:, None] * np.array([4.2, 4.1, 4.0], np.float32)
    key = panel(R, (-0.55, 0.35, 1), (0, 1, 0), 0.32, 0.45, 0.08)[:, None] * np.array([4.2, 4.1, 4.0], np.float32)
    warm = panel(R, (-1, 0.1, -0.35), (0, 1, 0), 0.07, 1.4, 0.05)[:, None] * \
        (np.array([3.2, 1.45, 0.55], np.float32) * (0.75 + 0.9 * lo + 0.5 * bass))
    cool = panel(R, (1, 0.05, -0.25), (0, 1, 0), 0.06, 1.4, 0.05)[:, None] * \
        (np.array([0.5, 1.4, 3.3], np.float32) * (0.75 + 0.9 * hi + 0.4 * tr))
    spots = (panel(R, (0.7, 0.75, 0.6), (0, 1, 0), 0.07, 0.07, 0.04)
             + panel(R, (-0.2, 0.55, 1), (0, 1, 0), 0.05, 0.05, 0.03))[:, None] * np.array([9.0, 9.0, 9.0], np.float32)
    floor = smoothstep(0.1, -0.5, R[:, 1])[:, None] * np.array([0.05, 0.05, 0.06], np.float32)
    sky = (0.03 + 0.05 * np.clip(R[:, 1], 0, 1))[:, None] * np.array([0.8, 0.9, 1.0], np.float32)
    return top + key + warm + cool + spots + floor + sky


def render_chunk(job):
    (f0, f1, WO, HO, fps, P, seed, crf, preset, maxrate, out) = job
    # Rendera i lägre intern upplösning och skala upp mjukt (ytan är slät, så det syns knappt).
    H = min(HO, int(os.environ.get('FERRO_INTERNAL', '1440')))
    W = WO * H // HO
    s = H / 1080.0
    enc = subprocess.Popen(
        ['ffmpeg', '-v', 'error', '-y', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{WO}x{HO}',
         '-r', str(fps), '-i', '-', '-c:v', 'libx264', '-preset', preset, '-crf', str(crf),
         '-pix_fmt', 'yuv420p', '-profile:v', 'high', '-level', '5.1' if HO > 1080 else '4.2',
         *(['-maxrate', maxrate, '-bufsize', maxrate] if maxrate else []),
         '-threads', '2', out],
        stdin=subprocess.PIPE)
    field = Field(seed)
    rng = np.random.default_rng(f0 + 99)
    foc = (H / 2) * CAM_D / 1.62
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    D = np.stack([(xx - W / 2) / foc, -(yy - H / 2) / foc, -np.ones_like(xx)], -1)
    D /= np.linalg.norm(D, axis=-1, keepdims=True)
    rr = np.sqrt(((xx - W / 2) / H) ** 2 + ((yy - H * 0.47) / H) ** 2)
    bg_base = (0.010 + 0.022 * (yy / H))[..., None] * np.array([0.75, 0.85, 1.0], np.float32)
    halo_shape = np.exp(-(rr / 0.42) ** 2)[..., None]
    del xx, yy
    lim = R_MAX / np.sqrt(CAM_D ** 2 - R_MAX ** 2) * foc * 1.02
    ys, xs = np.nonzero((np.abs(np.arange(H) - H / 2)[:, None] < lim) &
                        (np.hypot(np.arange(W)[None, :] - W / 2, np.arange(H)[:, None] - H / 2) < lim))
    Dsel = D[ys, xs].astype(np.float32)
    del D
    for f in range(f0, f1):
        tau = P['tau'][f]
        M = rot(0.55 * tau + 0.25 * np.sin(0.13 * tau), 0.3 * np.sin(0.21 * tau) + 0.15,
                0.12 * np.sin(0.17 * tau + 1)).astype(np.float32)
        bob = np.array([0, 0.03 * np.sin(0.9 * tau) - 0.04 * P['bk'][f], 0], np.float32)
        tex, ao, gx, gy = field.build(P, f)
        grad = np.stack([gx, gy], -1)
        o = (M.T @ (np.array([0, 0, CAM_D], np.float32) - bob)).astype(np.float32)
        d = Dsel @ M            # = (M.T @ d) radvis
        T = march(o, d, tex)
        hit = ~np.isnan(T)
        p = o + T[hit, None] * d[hit]
        u = p / np.linalg.norm(p, axis=1, keepdims=True)
        n_obj = normals(u, tex, grad)
        nw = n_obj @ M.T
        dw = Dsel[hit]
        cosv = np.clip(-(dw * nw).sum(1), 0, 1)
        R = dw + 2 * cosv[:, None] * nw
        fres = 0.045 + 0.955 * (1 - cosv) ** 5
        occ = sample_exact(ao, u)[0]
        col = env_light(R, P, f) * (fres * (0.35 + 0.65 * occ))[:, None]
        col += 0.006 * occ[:, None]
        blob = np.zeros((H, W, 3), np.float32)
        mask = np.zeros((H, W), np.float32)
        blob[ys[hit], xs[hit]] = col
        mask[ys[hit], xs[hit]] = 1
        sg = 0.55 * s
        blob = cv2.GaussianBlur(blob, (0, 0), sg)
        mask = cv2.GaussianBlur(mask, (0, 0), sg)
        glow = 0.08 + 0.14 * P['loud'][f] + 0.06 * P['bk'][f]
        bg = bg_base + halo_shape * glow * np.array([0.35, 0.42, 0.6], np.float32)
        img = blob + bg * (1 - mask[..., None])
        img = 1 - np.exp(-img * 1.6)
        img = np.power(np.clip(img, 0, 1), 1 / 1.05)
        if (W, H) != (WO, HO):
            img = cv2.resize(img, (WO, HO), interpolation=cv2.INTER_CUBIC)
        img += rng.normal(0, 0.006, (HO // 2, WO // 2, 1)).astype(np.float32).repeat(2, 0).repeat(2, 1)[:HO, :WO]
        enc.stdin.write((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8).tobytes())
    enc.stdin.close()
    enc.wait()
    open(out + '.ok', 'w').close()
    return out


def render(args):
    W, H = (int(v) for v in args.size.lower().split('x'))
    fps = args.fps
    print('Analyserar ljud …', file=sys.stderr)
    audio = load_audio(args.audio, args.start, args.seconds)
    level, onsets, n_frames = analyze(audio, fps)
    P = make_params(level, onsets, fps)
    print(f'{len(audio) / SR:.1f} s, {n_frames} bildrutor', file=sys.stderr)

    workers = args.workers or (os.cpu_count() or 2)
    tmp = args.resume or tempfile.mkdtemp(prefix='ferro-')
    os.makedirs(tmp, exist_ok=True)
    n_chunks = max(1, min(workers * 3, n_frames // (fps * 5) or 1))
    bounds = np.linspace(0, n_frames, n_chunks + 1).astype(int)
    jobs = [(int(bounds[k]), int(bounds[k + 1]), W, H, fps, P, args.seed,
             args.crf, args.preset, args.maxrate, os.path.join(tmp, f'del{k:03d}.mp4'))
            for k in range(n_chunks)]
    todo = [j for j in jobs if not os.path.exists(j[-1] + '.ok')]
    print(f'Renderar {n_chunks} delar på {workers} kärnor, {len(jobs) - len(todo)} redan klara ({tmp})',
          file=sys.stderr)
    done = len(jobs) - len(todo)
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
    ap.add_argument('--crf', type=int, default=20)
    ap.add_argument('--preset', default='medium')
    ap.add_argument('--maxrate', default='')
    ap.add_argument('--workers', type=int, default=0)
    ap.add_argument('--resume', default='', help='mapp med redan renderade delar att fortsätta från')
    render(ap.parse_args())
