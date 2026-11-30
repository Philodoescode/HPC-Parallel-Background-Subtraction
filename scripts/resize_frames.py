"""Make a scaled grayscale copy of a frame folder, for resolution-scaling benchmarks.

usage: uv run --with pillow -- python -I scripts/resize_frames.py <src_dir> <scale>
  e.g. uv run --with pillow -- python -I scripts/resize_frames.py datasets/highway 4
       -> datasets/highway_1280x960/ with the same file names, so only the folder
          in the seq/omp/mpi frame pattern changes.
"""

import sys
from pathlib import Path

from PIL import Image

src, scale = Path(sys.argv[1]), float(sys.argv[2])
files = sorted(p for p in src.iterdir() if p.suffix.lower() in {".jpg", ".jpeg", ".png", ".bmp"})
if not files:
    sys.exit(f"no images in {src}")

w, h = Image.open(files[0]).size
W, H = round(w * scale), round(h * scale)
dst = src.with_name(f"{src.name}_{W}x{H}")
dst.mkdir(exist_ok=True)

for f in files:
    img = Image.open(f).convert("L").resize((W, H), Image.Resampling.BICUBIC)
    img.save(dst / f.name, quality=95)  # quality only applies to JPEG

print(f"{len(files)} frames {w}x{h} -> {dst} ({W}x{H})")
