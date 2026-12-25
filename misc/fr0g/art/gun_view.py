# a Quake style view model seen by the player: eye at 0 0 0, looking along +x, z up. Textured, lit from above. In Doom sized pixels
import sys, struct, numpy as np
from PIL import Image
sys.path.insert(0, __import__('os').path.dirname(__file__))
import side_view as mdl
def quake(f, palf):
    v, t, st, skin, sw, sh = mdl.load(f); pal = np.frombuffer(open(palf, 'rb').read(), np.uint8).reshape(256, 3)
    uv = np.zeros((len(t), 3, 2))
    for k in range(3):
        s = st[t[:, k + 1]]; uv[:, k, 0] = s[:, 1] + ((s[:, 0] != 0) & (t[:, 0] == 0)) * sw / 2; uv[:, k, 1] = s[:, 2]
    glow = skin >= 224
    return v, t[:, 1:], (uv + .5) / (sw, sh), pal[skin], glow
def inter(f, tex, glow):
    b = open(f, 'rb').read(); h = struct.unpack_from('<27I', b, 16); nva, nv, ova, nt, ot = h[7:12]
    for i in range(nva):
        ty, fl, fo, sz, o = struct.unpack_from('<5I', b, ova + 20 * i)
        if ty == 0: v = np.frombuffer(b, '<f4', nv * 3, o).reshape(-1, 3).astype(float)
        if ty == 1: uv = np.frombuffer(b, '<f4', nv * 2, o).reshape(-1, 2).astype(float)
    t = np.frombuffer(b, '<u4', nt * 3, ot).reshape(-1, 3)
    T = np.asarray(Image.open(tex).convert('RGB').resize((512, 512), Image.BOX)); G = np.asarray(Image.open(glow).convert('RGB').resize((512, 512), Image.BOX)).max(-1) > 60
    return v, t, uv[t], T, G
def view(m, shift, focal, ss=4, W=320, H=240, light=1.0, gcol=None, rot=0):
    v, t, uv, T, G = m; v = v + np.array(shift, float); c, s = np.cos(rot), np.sin(rot); v = np.c_[v[:, 0] * c - v[:, 1] * s, v[:, 0] * s + v[:, 1] * c, v[:, 2]]
    w, h = W * ss, H * ss; Z = np.zeros((h, w)); I = np.zeros((h, w, 4), np.float32); th, tw = T.shape[:2]; f = focal * ss
    for n, q in enumerate(t):
        P = v[q]
        if P[:, 0].min() < 1.0: continue
        x = w / 2 - P[:, 1] / P[:, 0] * f; y = h / 2 - P[:, 2] / P[:, 0] * f; iz = 1 / P[:, 0]
        x0, x1, y0, y1 = max(0, int(x.min())), min(w - 1, int(x.max()) + 1), max(0, int(y.min())), min(h - 1, int(y.max()) + 1)
        if x1 < x0 or y1 < y0: continue
        d = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(d) < 1e-6: continue
        X, Y = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
        a = ((X - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (Y - y[0])) / d; b = ((x[1] - x[0]) * (Y - y[0]) - (X - x[0]) * (y[1] - y[0])) / d
        k = (a >= -1e-4) & (b >= -1e-4) & (a + b <= 1.0001)
        z = iz[0] * (1 - a - b) + iz[1] * a + iz[2] * b; k &= z > Z[y0:y1 + 1, x0:x1 + 1]
        if not k.any(): continue
        U = [(uv[n, 0, e] * iz[0] * (1 - a - b) + uv[n, 1, e] * iz[1] * a + uv[n, 2, e] * iz[2] * b) / np.maximum(z, 1e-9) for e in (0, 1)]
        N = np.cross(P[1] - P[0], P[2] - P[0]); N /= np.linalg.norm(N) + 1e-9
        if N @ P[0] > 0: N = -N
        l = light * (.55 + .5 * max(0, N[2]) + .25 * max(0, -N[0]) + .12 * max(0, N[1]))
        i, j = (U[0] * tw).astype(int) % tw, (U[1] * th).astype(int) % th; c3 = T[j, i].astype(np.float32); g = G[j, i]
        col = np.where(g[..., None], np.maximum(c3 * 1.3, 0) if gcol is None else np.array(gcol, np.float32), c3 * l)
        S = I[y0:y1 + 1, x0:x1 + 1]; S[k] = np.dstack([col, np.ones_like(z)])[k]; Z[y0:y1 + 1, x0:x1 + 1][k] = z[k]
    q = I.reshape(H, ss, W, ss, 4).mean((1, 3)); al = q[..., 3]; rgb = q[..., :3] / np.maximum(al, 1e-6)[..., None]
    o = np.dstack([rgb.clip(0, 255), (al > .5) * 255]).astype(np.uint8); o[al <= .5] = 0; return o
