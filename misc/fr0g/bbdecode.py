#!/usr/bin/env python3
"""fr0gOS 5.1 flight barcode decoder: reads the black-box rails back out of a DVR file, a YouTube download or a
screen recording, and writes one CSV row per good frame.

usage: bbdecode.py <video or image...> [-o out.csv]

Rails (1080p geometry, scaled for other sizes): a column of 48 blocks at each outer screen edge, x 2..14 and
1906..1918, y 30 + 21 i, 18 px tall. Blocks 0-3 are references (black, dark, light, white); blocks 4-47 carry
88 bits, 2 per block, MSB first: frame 8, yaw 7, thr 7, roll stick 7, pitch stick 7, roll 8, pitch 8, G 6, cell 6,
LQ 5, flags 3, rpm 8, CRC-8 (poly 0x07). Either rail decoding with a good CRC counts.
Needs ffmpeg on the PATH for video, Pillow for images, numpy.
"""
import argparse, csv, subprocess, sys
import numpy as np

FIELDS = [("frame", 8), ("yaw", 7), ("thr", 7), ("roll_stick", 7), ("pitch_stick", 7), ("roll", 8), ("pitch", 8),
          ("g", 6), ("cell", 6), ("lq", 5), ("flags", 3), ("rpm", 8)]


def crc8(bits):
    r = 0
    for i in range(0, len(bits), 8):
        v = 0
        for j in range(8):
            v = v << 1 | (bits[i + j] if i + j < len(bits) else 0)
        r ^= v
        for _ in range(8):
            r = ((r << 1) ^ 7) & 255 if r & 128 else (r << 1) & 255
    return r


def rail(gray, side):
    h, w = gray.shape
    s = h / 1080.0
    x0 = (2 if side == 0 else 1906) * s * (w / h) / (1920 / 1080)
    xc = int(round(x0 + 6 * s))
    vals = []
    for i in range(48):
        yc = int(round((30 + 21 * i + 9) * s))
        r = max(1, int(3 * s))
        vals.append(float(gray[yc - r:yc + r + 1, xc - r:xc + r + 1].mean()))
    cal = vals[:4]
    if not (cal[0] < cal[1] < cal[2] < cal[3]) or cal[3] - cal[0] < 60:
        return None
    th = [(cal[i] + cal[i + 1]) / 2 for i in range(3)]
    bits = []
    for v in vals[4:]:
        lvl = 0 if v < th[0] else 1 if v < th[1] else 2 if v < th[2] else 3
        bits += [lvl >> 1, lvl & 1]
    data, crc = bits[:80], bits[80:88]
    if crc8(data) != int("".join(map(str, crc)), 2):
        return None
    out, p = {}, 0
    for k, n in FIELDS:
        out[k] = int("".join(map(str, data[p:p + n])), 2)
        p += n
    return {
        "frame": out["frame"],
        "yaw": round(out["yaw"] / 127 * 100), "thr": round(out["thr"] / 127 * 100),
        "roll_stick": round(out["roll_stick"] / 127 * 100), "pitch_stick": round(out["pitch_stick"] / 127 * 100),
        "roll_deg": round(((out["roll"] * 360 / 256 + 180) % 360) - 180, 1),
        "pitch_deg": round(((out["pitch"] * 360 / 256 + 180) % 360) - 180, 1),
        "g": round(out["g"] / 5 - 2, 1), "cell_v": round(3 + out["cell"] / 50, 2), "lq": round(out["lq"] / 31 * 100),
        "armed": out["flags"] & 1, "crash_mode": out["flags"] >> 1 & 1, "air": out["flags"] >> 2 & 1,
        "rpm": round(out["rpm"] / 255 * 50000),
    }


def decode(gray):
    return rail(gray, 0) or rail(gray, 1)


def frames(path):
    if path.lower().endswith((".png", ".jpg", ".jpeg", ".ppm", ".bmp")):
        from PIL import Image
        yield 0.0, np.asarray(Image.open(path).convert("L"), dtype=np.float32)
        return
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height,r_frame_rate",
                            "-of", "csv=p=0", path], capture_output=True, text=True, check=True).stdout.strip().split(",")
    w, h = int(probe[0]), int(probe[1])
    num, den = probe[2].split("/")
    fps = float(num) / float(den)
    p = subprocess.Popen(["ffmpeg", "-v", "error", "-i", path, "-f", "rawvideo", "-pix_fmt", "gray", "-"], stdout=subprocess.PIPE)
    n = 0
    while True:
        buf = p.stdout.read(w * h)
        if len(buf) < w * h:
            break
        yield n / fps, np.frombuffer(buf, np.uint8).reshape(h, w).astype(np.float32)
        n += 1


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("inputs", nargs="+")
    ap.add_argument("-o", "--out", default="-")
    a = ap.parse_args()
    f = sys.stdout if a.out == "-" else open(a.out, "w", newline="")
    wr = None
    good = bad = 0
    for path in a.inputs:
        for t, g in frames(path):
            r = decode(g)
            if not r:
                bad += 1
                continue
            good += 1
            row = {"file": path, "t": round(t, 3), **r}
            if wr is None:
                wr = csv.DictWriter(f, fieldnames=list(row))
                wr.writeheader()
            wr.writerow(row)
    print(f"{good} frames decoded, {bad} without a readable barcode", file=sys.stderr)


if __name__ == "__main__":
    main()
