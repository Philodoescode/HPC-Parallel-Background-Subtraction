"""TH tuning: run seq.exe over a range of thresholds, score each mask against the
CDnet2014 ground truth, and build a side-by-side montage for the report.

Data (both from https://changedetection.net/static/dataset/baseline/highway.zip):
  highway/input/*.jpg       -> datasets/highway/
  highway/groundtruth/*.png -> datasets/highway_groundtruth/
Ground truth is only valid for frames 470-1700 (highway/temporalROI.txt).
GT labels: 0 static, 50 shadow (counted as background), 85 outside ROI and
170 unknown (both ignored), 255 moving object.

usage (from the repo root, after building bin/seq.exe):
  uv run --no-project --with pillow -- python -I scripts/th_sweep.py
"""

import subprocess
from pathlib import Path

from PIL import Image, ImageDraw

SEQ = str(Path("bin/seq.exe").resolve())  # Windows won't run a relative exe path
FRAMES = "datasets/highway/in%06d.jpg"
GT_DIR = Path("datasets/highway_groundtruth")
MONTAGE = Path("output/th_tuning.png")
THS = [10, 15, 20, 25, 30, 40, 50]
TARGETS = [600, 1000, 1400]  # inside the GT-valid range 470-1700
M = 1700


def score(mask_path, gt_path):
    mask = Image.open(mask_path).tobytes()
    gt = Image.open(gt_path).convert("L").tobytes()
    tp = fp = fn = 0
    for m, g in zip(mask, gt):
        if g in (85, 170):
            continue
        if m and g == 255:
            tp += 1
        elif m:
            fp += 1
        elif g == 255:
            fn += 1
    p = tp / (tp + fp) if tp + fp else 0
    r = tp / (tp + fn) if tp + fn else 0
    return p, r, (2 * p * r / (p + r) if p + r else 0)


print(f"{'TH':>4} {'precision':>9} {'recall':>7} {'F1':>6}   (mean over frames {TARGETS}, M={M})")
for th in THS:
    scores = []
    for t in TARGETS:
        out = f"output/th/TH{th}_t{t}"
        subprocess.run([SEQ, FRAMES, str(M), str(t), str(th), out], check=True, capture_output=True)
        scores.append(score(f"{out}/Foreground_Mask.png", GT_DIR / f"gt{t:06d}.png"))
    p, r, f = (sum(s[i] for s in scores) / len(scores) for i in range(3))
    print(f"{th:>4} {p:>9.3f} {r:>7.3f} {f:>6.3f}")

# Montage: one row per target frame: input | ground truth | mask for each TH
w, h, label = 320, 240, 18
sheet = Image.new("L", ((2 + len(THS)) * w, len(TARGETS) * (h + label)), 255)
draw = ImageDraw.Draw(sheet)
for row, t in enumerate(TARGETS):
    y = row * (h + label)
    tiles = [(f"input #{t}", Image.open(FRAMES % t).convert("L")),
             ("ground truth", Image.open(GT_DIR / f"gt{t:06d}.png").convert("L"))]
    tiles += [(f"TH={th}", Image.open(f"output/th/TH{th}_t{t}/Foreground_Mask.png")) for th in THS]
    for col, (name, img) in enumerate(tiles):
        sheet.paste(img, (col * w, y + label))
        draw.text((col * w + 4, y + 3), name, fill=0)
sheet.save(MONTAGE)
print("montage ->", MONTAGE)
