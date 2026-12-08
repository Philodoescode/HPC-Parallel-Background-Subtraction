"""TH tuning: run the sequential version (bin/main seq) over a range of thresholds,
score each mask against the CDnet2014 ground truth, and build a side-by-side
montage for the report.

Data (CDnet2014, https://changedetection.net):
  highway  : static/dataset/baseline/highway.zip
  turnpike : static/dataset/lowFramerate/turnpike_0_5fps.zip
  <zip>/input/*.jpg       -> datasets/<name>/
  <zip>/groundtruth/*.png -> datasets/<name>_groundtruth/
Ground truth is only valid inside each sequence's temporalROI.txt range.
GT labels: 0 static, 50 shadow (counted as background), 85 outside ROI and
170 unknown (both ignored), 255 moving object.

usage (from the repo root, after building bin/main with `make all`):
  uv run --no-project --with pillow -- python -I scripts/th_sweep.py [highway|turnpike]
"""

import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw

# Windows won't run a relative exe path, so resolve it; the Makefile builds
# bin/main (gcc adds .exe on Windows).
MAIN = next((p for p in (Path("bin/main.exe"), Path("bin/main")) if p.is_file()), None)
if MAIN is None:
    raise SystemExit("bin/main not found; build it first with `make all`")
MAIN = str(MAIN.resolve())
# name -> (frames to average, target frames inside the GT-valid range)
DATASETS = {
    "highway": (1700, [600, 1000, 1400]),   # GT valid 470-1700
    "turnpike": (1500, [900, 1000, 1100]),  # GT published only for 800-1149
}
NAME = sys.argv[1] if len(sys.argv) > 1 else "highway"
M, TARGETS = DATASETS[NAME]
FOLDER = f"datasets/{NAME}"  # bin/main finds the frame naming pattern by itself
FRAMES = f"{FOLDER}/in%06d.jpg"  # used only to load input tiles for the montage
GT_DIR = Path(f"datasets/{NAME}_groundtruth")
MONTAGE = Path(f"output/th_tuning_{NAME}.png")
THS = [10, 15, 20, 25, 30, 40, 50]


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
    if tp + fp + fn == 0 and all(g in (85, 170) for g in gt):
        raise SystemExit(f"{gt_path} has no labelled pixels; pick another target frame")
    p = tp / (tp + fp) if tp + fp else 0
    r = tp / (tp + fn) if tp + fn else 0
    return p, r, (2 * p * r / (p + r) if p + r else 0)


print(f"{'TH':>4} {'precision':>9} {'recall':>7} {'F1':>6}   ({NAME}, mean over frames {TARGETS}, M={M})")
for th in THS:
    scores = []
    for t in TARGETS:
        out = f"output/th/{NAME}/TH{th}_t{t}"
        subprocess.run([MAIN, "seq", FOLDER, str(M), str(t), str(th), out], check=True, capture_output=True)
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
    tiles += [(f"TH={th}", Image.open(f"output/th/{NAME}/TH{th}_t{t}/Foreground_Mask.png")) for th in THS]
    for col, (name, img) in enumerate(tiles):
        sheet.paste(img, (col * w, y + label))
        draw.text((col * w + 4, y + 3), name, fill=0)
sheet.save(MONTAGE)
print("montage ->", MONTAGE)
