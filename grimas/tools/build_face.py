"""Pack ICT-FaceKit (github.com/USC-ICT/ICT-FaceKit, MIT) into face.json.

    pip install numpy trimesh embreex
    python tools/build_face.py path/to/ICT-FaceKit/FaceXModel face.json

Keeps the skin, mouth, teeth and eyeballs; drops the extra Unreal eye meshes and
the lashes. Each expression is stored sparsely, as the vertices it moves. Also
bakes soft shading (ambient occlusion) for a closed and an open mouth, and marks
which part of the face every vertex belongs to, so the page knows what you grab.
"""
import base64, json, os, struct, sys
import numpy as np, trimesh

src, out = sys.argv[1], sys.argv[2]
SHAPES = json.load(open(f"{src}/vertex_indices.json"))["expressions"]

def verts(name):
    with open(f"{src}/{name}.obj") as f:
        return np.array([[float(x) for x in l.split()[1:4]] for l in f if l.startswith("v ")])

neutral = verts("generic_neutral_mesh")
quads = [[int(c.split("/")[0]) - 1 for c in l.split()[1:]]
         for l in open(f"{src}/generic_neutral_mesh.obj") if l.startswith("f ")]

# ---- which vertices to keep (ranges from the ICT-FaceKit README)
keep = np.r_[0:22221, 23021:23791]           # all up to left sclera, then right sclera
remap = np.full(len(neutral), -1); remap[keep] = np.arange(len(keep))
base = neutral[keep]
deltas = {s: (verts(s) - neutral)[keep] for s in SHAPES}

def group(v):                                  # v is an original index
    if v < 11248 or 13294 <= v < 14062: return 0   # skin and eye sockets
    if v < 13294: return 1                         # lining of the mouth
    if v < 17039: return 2                         # gums and tongue
    if v < 21451: return 3                         # teeth
    return 4                                       # eyeballs

tris = [[], [], [], [], []]
for q in quads:
    if (remap[q] < 0).any(): continue
    g = max(group(v) for v in q)
    r = remap[q]
    tris[g].append((r[0], r[1], r[2]))
    if len(r) == 4: tris[g].append((r[0], r[2], r[3]))
tris = [np.array(t, np.uint16) for t in tris]
alltris = np.concatenate(tris).astype(np.int64)
print("verts", len(base), "tris", [len(t) for t in tris])

# ---- ambient occlusion, closed and open mouth
def normals(p):
    n = np.zeros_like(p)
    f = np.cross(p[alltris[:, 1]] - p[alltris[:, 0]], p[alltris[:, 2]] - p[alltris[:, 0]])
    for k in range(3): np.add.at(n, alltris[:, k], f)
    return n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)

def occlusion(p, rays=320, reach=9.0):
    n = normals(p)
    mesh = trimesh.Trimesh(p, alltris, process=False)
    rng = np.random.default_rng(1)
    total = np.zeros(len(p))
    for _ in range(rays):
        d = rng.normal(size=p.shape); d /= np.linalg.norm(d, axis=1, keepdims=True)
        d += n * 1.001; d /= np.linalg.norm(d, axis=1, keepdims=True)   # cosine weighted
        o = p + n * 0.03
        loc, idx, _ = mesh.ray.intersects_location(o, d, multiple_hits=False)
        vis = np.ones(len(p))
        vis[idx] = np.clip(np.linalg.norm(loc - o[idx], axis=1) / reach, 0, 1) ** 1.5
        total += vis
    return total / rays

ao_closed = occlusion(base)
ao_open = occlusion(base + 0.55 * deltas["jawOpen"])

# ---- which part each skin vertex belongs to: nearest anchor in the neutral pose
MP = [1225,1888,1052,367,1719,1722,2199,1447,966,3661,4390,3927,3924,2608,3272,4088,3443,268,493,1914,2044,1401,3615,
      4240,4114,2734,2509,978,4527,4942,4857,1140,2075,1147,4269,3360,1507,1542,1537,1528,1518,1511,3742,3751,3756,
      3721,3725,3732,5708,5695,2081,0,4275,6200,6213,6346,6461,5518,5957,5841,5702,5711,5533,6216,6207,6470,5517,5966]
REGIONS = ["head", "brow", "lidUpper", "lidLower", "nose", "cheek", "corner", "lipUpper", "lipLower", "jaw", "eye", "mouth"]
R = {n: i for i, n in enumerate(REGIONS)}
anchors = []
def add(region, pts, bias=0.0):
    for p in pts: anchors.append((R[region], np.asarray(p, float), bias))
lm = lambda *i: [neutral[MP[k]] for k in i]
front = neutral[:6706]
def surf(x, y):                                # front surface point nearest to x, y
    d = np.hypot(front[:, 0] - x, front[:, 1] - y) - 0.02 * front[:, 2]
    return front[d.argmin()]
both = lambda x, y: [surf(x, y), surf(-x, y)]
add("brow", lm(*range(17, 27)), -0.5)
for x, y in [(1.5, 7.6), (4, 8), (6.2, 7.4), (2, 10), (5, 10), (1.2, 6.4)]: add("brow", both(x, y))
add("nose", lm(27, 28, 29, 30, 31, 32, 33, 34, 35)); add("nose", both(1.7, -0.3)); add("nose", both(1.2, 1))
add("lidUpper", lm(37, 38, 43, 44), -0.1); add("lidUpper", both(3.3, 4.7)); add("lidUpper", both(4.6, 4.4))
add("lidLower", lm(40, 41, 46, 47), -0.1); add("lidLower", both(3.2, 2.3))
add("corner", lm(48, 54), -0.45)
add("lipUpper", lm(49, 50, 51, 52, 53, 61, 62, 63)); add("lipUpper", both(0.8, -2.1))
add("lipLower", lm(55, 56, 57, 58, 59, 65, 66, 67))
add("jaw", lm(*range(2, 15))); add("jaw", [surf(0, -6.9), surf(0, -8)]); add("jaw", both(2.2, -7.2)); add("jaw", both(4, -7))
for x, y in [(3.4, 0.8), (5.3, 0.6), (4, -1), (5.8, -1.6), (4.2, -2.8), (6.6, 1.2), (5, -4), (6.8, -3)]: add("cheek", both(x, y))
A = np.array([a[1] for a in anchors]); Ab = np.array([a[2] for a in anchors]); Ar = np.array([a[0] for a in anchors])
region = np.full(len(base), R["mouth"], np.uint8)
d = np.linalg.norm(neutral[:11248, None] - A[None], axis=2) + Ab
region[:11248] = Ar[d.argmin(1)]
region[6706:11248][d.min(1)[6706:11248] > 0.8] = R["head"]
region[:6706][d.min(1)[:6706] > 3.2] = R["head"]
region[13294:14062] = R["lidUpper"]
region[21451:] = R["eye"]
print({n: int((region == i).sum()) for n, i in R.items()})

# ---- write: u32 header length, JSON header, then aligned little-endian arrays
blob = bytearray(); head = {"regions": REGIONS, "verts": len(base), "shapes": [], "groups": []}
def put(a):
    while len(blob) % 4: blob.append(0)
    at = len(blob); blob.extend(a.tobytes()); return at
lo, hi = base.min(0), base.max(0); span = (hi - lo).max()
head["origin"], head["span"] = lo.tolist(), float(span)
head["position"] = put(np.round((base - lo) / span * 65535).astype("<u2"))
head["ao"] = put(np.round(ao_closed * 255).astype("u1")); head["aoOpen"] = put(np.round(ao_open * 255).astype("u1"))
head["region"] = put(region)
for t in tris: head["groups"].append({"at": put(t.astype("<u2")), "count": int(t.size)})
for s in SHAPES:
    dd = deltas[s]; i = np.nonzero(np.abs(dd).max(1) > 0.003)[0]
    q = np.abs(dd).max() / 32767
    head["shapes"].append({"name": s, "count": len(i), "q": q, "index": put(i.astype("<u2")), "delta": put(np.round(dd[i] / q).astype("<i2"))})
head["landmarks"] = np.round(neutral[MP], 3).tolist()
h = json.dumps(head, separators=(",", ":")).encode(); h += b" " * (-len(h) % 4)
# Base64 inside JSON: some hosts refuse or block unknown binary files.
open(out, "w").write(json.dumps({"source": "USC-ICT/ICT-FaceKit, MIT", "data": base64.b64encode(struct.pack("<I", len(h)) + h + blob).decode()}))
print("wrote", out, os.path.getsize(out))
