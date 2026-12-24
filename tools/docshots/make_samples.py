#!/usr/bin/env python3
"""도움말 그림에 쓰는 예제 파일을 만든다 (모두 여기서 그린 것 — 남의 사진 · 모델을 쓰지 않는다).

    python tools/docshots/make_samples.py <출력 폴더>

이미지 8장, 투명 PNG 1장, 3D 모델 2개(OBJ + MTL, STL), 바탕 그림 1장을 만든다.
"""
import math, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else "build/docshots/samples"
os.makedirs(OUT, exist_ok=True)
rng = np.random.default_rng(7)


def save(im, name, **kw):
    im.save(os.path.join(OUT, name), **kw)
    print(name, im.size)


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))


def vgrad(w, h, stops):
    """세로 그라데이션. stops = [(0..1, (r,g,b)), ...]"""
    y = np.linspace(0, 1, h)
    out = np.zeros((h, 3))
    for c in range(3):
        out[:, c] = np.interp(y, [s[0] for s in stops], [s[1][c] for s in stops])
    return Image.fromarray(np.repeat(out[:, None, :], w, axis=1).astype(np.uint8))


def noise(w, h, scale, seed):
    r = np.random.default_rng(seed)
    small = r.random((max(2, h // scale), max(2, w // scale)))
    return np.asarray(Image.fromarray((small * 255).astype(np.uint8)).resize((w, h), Image.BICUBIC), dtype=float) / 255


def ridge(w, base, amp, seed, rough=5):
    r = np.random.default_rng(seed)
    x = np.linspace(0, 1, w)
    y = np.zeros(w)
    for o in range(rough):
        f = 2 ** o * 1.7
        y += np.sin(x * f * math.pi * 2 + r.random() * 9) * amp / (1.8 ** o)
    return base + y


# 1. 노을 지는 산 ---------------------------------------------------------
def sunset():
    w, h = 1600, 1000
    im = vgrad(w, h, [(0, (38, 30, 84)), (.35, (150, 60, 120)), (.62, (250, 140, 90)), (.8, (255, 205, 140)), (1, (255, 225, 170))])
    glow = Image.new("L", (w, h), 0)
    ImageDraw.Draw(glow).ellipse((w * .62 - 260, h * .58 - 260, w * .62 + 260, h * .58 + 260), fill=255)
    glow = glow.filter(ImageFilter.GaussianBlur(120))
    im = Image.composite(Image.new("RGB", (w, h), (255, 236, 190)), im, glow.point(lambda v: int(v * .8)))
    d = ImageDraw.Draw(im)
    d.ellipse((w * .62 - 70, h * .58 - 70, w * .62 + 70, h * .58 + 70), fill=(255, 246, 220))
    layers = [(.60, 70, (150, 78, 120)), (.68, 80, (104, 52, 104)), (.77, 60, (64, 34, 84)), (.87, 45, (30, 20, 52))]
    for i, (b, a, col) in enumerate(layers):
        ys = ridge(w, h * b, a, 11 + i)
        d.polygon([(0, h)] + [(x, float(ys[x])) for x in range(w)] + [(w, h)], fill=col)
    save(im, "01_sunset.jpg", quality=92)


# 2. 밤의 도시 (세로) ------------------------------------------------------
def city():
    w, h = 900, 1300
    im = vgrad(w, h, [(0, (8, 12, 34)), (.6, (28, 44, 96)), (1, (90, 80, 140))])
    d = ImageDraw.Draw(im)
    for _ in range(260):
        x, y = rng.integers(0, w), rng.integers(0, int(h * .6))
        v = int(rng.integers(120, 255))
        d.point((x, y), fill=(v, v, v))
    d.ellipse((640, 130, 760, 250), fill=(244, 240, 220))
    d.ellipse((610, 110, 720, 220), fill=(11, 16, 42))
    for depth, col, lit in [(0, (26, 34, 70), .25), (1, (16, 20, 46), .45), (2, (8, 10, 24), .6)]:
        x = -20
        while x < w:
            bw = int(rng.integers(70, 170))
            bh = int(rng.integers(260, 760) * (0.75 + depth * .12))
            top = h - bh
            d.rectangle((x, top, x + bw, h), fill=col)
            for wy in range(top + 18, h - 10, 26):
                for wx in range(x + 12, x + bw - 14, 22):
                    if rng.random() < lit:
                        d.rectangle((wx, wy, wx + 10, wy + 14), fill=lerp((255, 196, 96), (255, 240, 190), rng.random()))
            x += bw + int(rng.integers(4, 26))
    save(im, "02_city.jpg", quality=92)


# 3. 색상표 ---------------------------------------------------------------
def palette():
    w, h = 1400, 800
    cols = [(34, 40, 62), (58, 96, 132), (120, 170, 168), (238, 226, 200), (232, 150, 96), (196, 78, 82)]
    im = Image.new("RGB", (w, h), (246, 244, 240))
    d = ImageDraw.Draw(im)
    font = ImageFont.truetype("consola.ttf", 30)
    cw = (w - 120) // len(cols)
    for i, c in enumerate(cols):
        x = 60 + i * cw
        d.rounded_rectangle((x + 8, 70, x + cw - 8, 620), radius=22, fill=c)
        d.text((x + 14, 650), "#%02X%02X%02X" % c, fill=(60, 60, 66), font=font)
    save(im, "03_palette.png")


# 4. 평면도 ---------------------------------------------------------------
def plan():
    w = h = 1200
    im = Image.new("RGB", (w, h), (252, 252, 250))
    d = ImageDraw.Draw(im)
    for g in range(0, w, 50):
        d.line((g, 0, g, h), fill=(232, 236, 240))
        d.line((0, g, w, g), fill=(232, 236, 240))
    ink = (36, 44, 58)
    T = 14
    d.rectangle((150, 150, 1050, 1000), outline=ink, width=T)
    for seg in [(150, 560, 620, 560), (620, 150, 620, 430), (620, 560, 620, 1000), (620, 760, 1050, 760)]:
        d.line(seg, fill=ink, width=T)
    for box, start in [((520, 560, 720, 760), (180, 270)), ((620, 330, 820, 530), (90, 180))]:
        d.arc(box, *start, fill=ink, width=3)
    for seg in [(300, 150, 480, 150), (150, 700, 150, 880), (760, 1000, 940, 1000)]:   # 창
        d.line(seg, fill=(252, 252, 250), width=T)
        d.line(seg, fill=(70, 130, 190), width=4)
    d.rounded_rectangle((220, 220, 480, 330), radius=14, outline=(120, 130, 150), width=4)      # 소파
    d.ellipse((290, 380, 410, 500), outline=(120, 130, 150), width=4)                           # 탁자
    d.rectangle((700, 220, 980, 420), outline=(120, 130, 150), width=4)                         # 침대
    d.rectangle((700, 220, 980, 270), outline=(120, 130, 150), width=4)
    d.rectangle((220, 640, 420, 940), outline=(120, 130, 150), width=4)                         # 식탁
    d.rectangle((700, 820, 990, 950), outline=(120, 130, 150), width=4)                         # 주방
    for cx in (760, 840, 920):
        d.ellipse((cx - 22, 862, cx + 22, 906), outline=(120, 130, 150), width=3)
    font = ImageFont.truetype("arial.ttf", 34)
    for txt, pos in [("LIVING", (300, 420 + 110)), ("BEDROOM", (760, 450)), ("DINING", (450, 780)), ("KITCHEN", (760, 780))]:
        d.text(pos, txt, fill=(150, 156, 170), font=font)
    d.line((150, 1080, 1050, 1080), fill=ink, width=3)
    for x in (150, 1050):
        d.line((x, 1065, x, 1095), fill=ink, width=3)
    d.text((545, 1092), "9 000", fill=ink, font=font)
    save(im, "04_plan.png")


# 5. 대리석 질감 -----------------------------------------------------------
def marble():
    w = h = 1000
    n = sum(noise(w, h, s, 30 + i) / (i + 1) for i, s in enumerate((220, 90, 40, 16)))
    yy, xx = np.mgrid[0:h, 0:w]
    v = np.abs(np.sin((xx * .006 + yy * .004 + n * 2.6) * math.pi))
    v = v ** .35
    base = np.stack([236 * v + 60 * (1 - v), 232 * v + 66 * (1 - v), 224 * v + 78 * (1 - v)], axis=-1)
    gold = (np.abs(np.sin((xx * .003 - yy * .007 + n * 3.4) * math.pi)) < .035)[..., None]
    base = np.where(gold, np.array([196, 160, 96]), base)
    save(Image.fromarray(base.astype(np.uint8)).filter(ImageFilter.GaussianBlur(.7)), "05_marble.jpg", quality=93)


# 6. 물결 (가로로 긴 그림) --------------------------------------------------
def waves():
    w, h = 2000, 760
    im = vgrad(w, h, [(0, (250, 238, 214)), (1, (246, 214, 190))])
    d = ImageDraw.Draw(im)
    cols = [(244, 176, 140), (226, 124, 120), (160, 96, 140), (86, 82, 140), (40, 58, 110), (20, 34, 74)]
    for i, c in enumerate(cols):
        ys = ridge(w, h * (.28 + i * .12), 46 - i * 3, 50 + i, rough=3)
        d.polygon([(0, h)] + [(x, float(ys[x])) for x in range(w)] + [(w, h)], fill=c)
    save(im, "06_waves.jpg", quality=92)


# 7. 기하 무늬 -------------------------------------------------------------
def pattern():
    w, h = 1100, 1100
    im = Image.new("RGB", (w, h), (24, 28, 44))
    d = ImageDraw.Draw(im)
    cols = [(240, 196, 92), (232, 110, 92), (92, 170, 190), (238, 232, 216), (60, 84, 140)]
    n = 5
    s = w // n
    for j in range(n):
        for i in range(n):
            x, y = i * s, j * s
            c = cols[int(rng.integers(0, len(cols)))]
            k = int(rng.integers(0, 4))
            box = [(x - s, y - s, x + s, y + s), (x, y - s, x + 2 * s, y + s), (x, y, x + 2 * s, y + 2 * s), (x - s, y, x + s, y + 2 * s)][k]
            tile = Image.new("RGB", (s, s), (24, 28, 44))
            td = ImageDraw.Draw(tile)
            td.pieslice((box[0] - x, box[1] - y, box[2] - x, box[3] - y), 0, 360, fill=c)
            td.pieslice((box[0] - x + s * .45, box[1] - y + s * .45, box[2] - x - s * .45, box[3] - y - s * .45), 0, 360, fill=(24, 28, 44))
            im.paste(tile, (x, y))
            d.rectangle((x, y, x + s, y + s), outline=(24, 28, 44), width=6)
    save(im, "07_pattern.png")


# 8. 숲과 호수 (세로) -------------------------------------------------------
def forest():
    w, h = 1000, 1400
    im = vgrad(w, h, [(0, (196, 226, 236)), (.45, (236, 240, 226)), (.5, (210, 226, 214)), (1, (60, 110, 120))])
    d = ImageDraw.Draw(im)
    for i, (b, col) in enumerate([(.36, (150, 184, 186)), (.42, (104, 150, 150)), (.47, (62, 110, 112))]):
        ys = ridge(w, h * b, 60 - i * 12, 70 + i)
        d.polygon([(0, h * .5)] + [(x, float(ys[x])) for x in range(w)] + [(w, h * .5)], fill=col)
    for _ in range(90):
        x = int(rng.integers(-20, w))
        base = h * .5 + rng.random() * 14
        th = int(rng.integers(60, 190))
        col = lerp((24, 66, 62), (48, 104, 86), rng.random())
        for k in range(4):
            y0 = base - th * (1 - k * .22)
            y1 = base - th * (.62 - k * .22)
            half = th * (.10 + k * .05)
            d.polygon([(x, y0), (x - half, y1), (x + half, y1)], fill=col)
    top = im.crop((0, int(h * .2), w, int(h * .5 + 16))).transpose(Image.FLIP_TOP_BOTTOM).filter(ImageFilter.GaussianBlur(3))
    top = top.resize((w, h - int(h * .5 + 16)))
    lake = Image.blend(top, Image.new("RGB", top.size, (40, 90, 104)), .35)
    im.paste(lake, (0, int(h * .5 + 16)))
    save(im, "08_forest.jpg", quality=92)


# 투명 PNG ---------------------------------------------------------------
def logo():
    s = 900
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.ellipse((90, 90, 810, 810), fill=(255, 196, 76, 255))
    d.ellipse((230, 230, 670, 670), fill=(0, 0, 0, 0))
    d.pieslice((90, 90, 810, 810), 300, 360, fill=(0, 0, 0, 0))
    d.rounded_rectangle((420, 380, 860, 520), radius=70, fill=(60, 120, 220, 255))
    d.ellipse((330, 330, 570, 570), fill=(236, 92, 100, 235))
    sh = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse((140, 760, 760, 860), fill=(0, 0, 0, 90))
    im = Image.alpha_composite(sh.filter(ImageFilter.GaussianBlur(26)), im)
    save(im, "logo_transparent.png")


# 바탕 그림 (캡처할 때 바탕화면 대신 깐다) -----------------------------------
def backdrop():
    w, h = 2560, 1440
    yy, xx = np.mgrid[0:h, 0:w]
    t = (xx / w * .55 + yy / h * .45)
    n = noise(w, h, 500, 99) * .25
    t = np.clip(t + n - .1, 0, 1)[..., None]
    a, b, c = np.array([34, 52, 92]), np.array([64, 104, 150]), np.array([150, 176, 200])
    img = np.where(t < .5, a + (b - a) * (t * 2), b + (c - b) * ((t - .5) * 2))
    save(Image.fromarray(img.astype(np.uint8)), "backdrop.png")


# 3D 모델 ----------------------------------------------------------------
class Mesh:
    def __init__(self):
        self.v, self.n, self.groups = [], [], {}

    def grid(self, mtl, pts, nrm, closed_u=True, flip=False):
        """pts[i][j] 격자를 사각형 면으로."""
        nu, nv = len(pts), len(pts[0])
        base = len(self.v)
        for i in range(nu):
            for j in range(nv):
                self.v.append(pts[i][j]); self.n.append(nrm[i][j])
        f = self.groups.setdefault(mtl, [])
        for i in range(nu if closed_u else nu - 1):
            i2 = (i + 1) % nu
            for j in range(nv - 1):
                q = [base + i * nv + j, base + i2 * nv + j, base + i2 * nv + j + 1, base + i * nv + j + 1]
                f.append(q[::-1] if flip else q)

    def lathe(self, mtl, profile, seg=64, cx=0.0, cy=0.0, z0=0.0):
        """Z축 둘레로 돌린 회전체. profile = [(반지름, 높이), ...]"""
        pts, nrm = [], []
        m = len(profile)
        for i in range(seg):
            a = 2 * math.pi * i / seg
            ca, sa = math.cos(a), math.sin(a)
            row, nr = [], []
            for j, (r, z) in enumerate(profile):
                r0, z0_ = profile[max(j - 1, 0)]
                r1, z1 = profile[min(j + 1, m - 1)]
                dr, dz = r1 - r0, z1 - z0_
                l = math.hypot(dr, dz) or 1
                nr_, nz = dz / l, -dr / l
                row.append((cx + r * ca, cy + r * sa, z0 + z))
                nr.append((nr_ * ca, nr_ * sa, nz))
            pts.append(row); nrm.append(nr)
        self.grid(mtl, pts, nrm, flip=True)

    def write_obj(self, name, mtls):
        with open(os.path.join(OUT, name + ".mtl"), "w") as f:
            for m, (kd, ks, ns) in mtls.items():
                f.write("newmtl %s\nKd %.3f %.3f %.3f\nKs %.3f %.3f %.3f\nNs %d\n\n" % (m, *kd, ks, ks, ks, ns))
        with open(os.path.join(OUT, name + ".obj"), "w") as f:
            f.write("mtllib %s.mtl\n" % name)
            for p in self.v:
                f.write("v %.5f %.5f %.5f\n" % (p[0], p[2], -p[1]))        # OBJ는 Y가 위
            for p in self.n:
                f.write("vn %.5f %.5f %.5f\n" % (p[0], p[2], -p[1]))
            for m, faces in self.groups.items():
                f.write("usemtl %s\n" % m)
                for q in faces:
                    f.write("f " + " ".join("%d//%d" % (i + 1, i + 1) for i in q) + "\n")
        print(name + ".obj", len(self.v), "verts")


def table_scene():
    m = Mesh()
    # 둥근 탁자 상판 + 기둥 + 받침
    m.lathe("wood", [(0, 72), (40, 72), (46, 72.6), (47.5, 74), (47.5, 76.5), (46, 78), (40, 78.6), (0, 78.6)], seg=96)
    m.lathe("metal", [(0, 0), (26, 0), (27, 1), (26, 2.2), (8, 4), (4, 8), (3.2, 30), (3.2, 60), (5, 68), (12, 72), (0, 72)], seg=64)
    # 꽃병
    m.lathe("ceramic", [(0, 0), (6, 0), (7, .6), (10, 6), (11.5, 13), (10.5, 20), (6, 27), (4.2, 32), (4.6, 36), (5.6, 38), (5.2, 38.5), (4.2, 38.2), (3.6, 37), (0, 36.6)],
            seg=72, cx=-14, cy=6, z0=78.6)
    # 과일 그릇과 과일
    m.lathe("bowl", [(0, 0), (7, 0), (8, .8), (14, 4), (17, 8), (17.6, 8.6), (16.6, 8.6), (13, 4.8), (7, 1.6), (0, 1.4)], seg=64, cx=16, cy=-8, z0=78.6)
    for (fx, fy, fz, r, mt) in [(13, -10, 6.2, 4.6, "orange"), (20, -6, 6.4, 4.4, "apple"), (16, -3, 9.6, 4.2, "orange"), (11, -4, 6.0, 4.0, "apple")]:
        prof = [(r * math.sin(math.pi * k / 16), r - r * math.cos(math.pi * k / 16)) for k in range(17)]
        m.lathe(mt, prof, seg=32, cx=fx, cy=fy, z0=78.6 + fz - r + 1.2)
    m.write_obj("table_scene", {
        "wood": ((.62, .40, .22), .25, 40), "metal": ((.16, .17, .19), .8, 160), "ceramic": ((.90, .91, .93), .7, 220),
        "bowl": ((.20, .36, .46), .6, 120), "orange": ((.95, .52, .12), .3, 40), "apple": ((.76, .14, .14), .5, 90)})


def torus_knot_stl():
    P, Q, nu, nv, R, r, tube = 2, 3, 360, 28, 30.0, 12.0, 5.5

    def c(t):
        return np.array([(R + r * math.cos(Q * t)) * math.cos(P * t), (R + r * math.cos(Q * t)) * math.sin(P * t), r * math.sin(Q * t)])

    pts = np.zeros((nu, nv, 3))
    for i in range(nu):
        t = 2 * math.pi * i / nu
        p, d = c(t), c(t + 1e-3) - c(t - 1e-3)
        d /= np.linalg.norm(d)
        nrm = p - np.array([0, 0, 0]); nrm -= d * nrm.dot(d); nrm /= np.linalg.norm(nrm)
        b = np.cross(d, nrm)
        for j in range(nv):
            a = 2 * math.pi * j / nv
            pts[i, j] = p + tube * (math.cos(a) * nrm + math.sin(a) * b)
    tris = []
    for i in range(nu):
        for j in range(nv):
            a, b_, c_, d_ = pts[i, j], pts[(i + 1) % nu, j], pts[(i + 1) % nu, (j + 1) % nv], pts[i, (j + 1) % nv]
            tris += [(a, b_, c_), (a, c_, d_)]
    with open(os.path.join(OUT, "torus_knot.stl"), "wb") as f:
        f.write(b"docshots torus knot".ljust(80, b" "))
        f.write(struct.pack("<I", len(tris)))
        for a, b_, c_ in tris:
            n = np.cross(b_ - a, c_ - a); l = np.linalg.norm(n) or 1
            f.write(struct.pack("<12fH", *(n / l), *a, *b_, *c_, 0))
    print("torus_knot.stl", len(tris), "tris")


for fn in (sunset, city, palette, plan, marble, waves, pattern, forest, logo, backdrop, table_scene, torus_knot_stl):
    fn()
