# HPC-Parallel-Background-Subtraction
Parallel Background Subtraction using Mean Averaging, implemented in Sequential, OpenMP, and MPI with dynamic input sizes and thread/process scaling.

## Setup (Windows)

Toolchain: MSYS2 UCRT64 gcc + OpenMP + MS-MPI headers.

```powershell
winget install --id MSYS2.MSYS2 -e
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libgomp mingw-w64-ucrt-x86_64-msmpi"
```

Add `C:\msys64\ucrt64\bin` to your PATH. Running MPI programs also needs the Microsoft MS-MPI runtime (`mpiexec`).

## Dataset

Two CDnet2014 traffic scenes, both 320×240. Put each zip's `input/*.jpg` in `datasets/<name>/` (and `groundtruth/*.png` in `datasets/<name>_groundtruth/` if you want to run the TH sweep). `datasets/` is git-ignored.

| Name | Frames | Download |
|--|--|--|
| `highway` | 1700 | [highway.zip](https://changedetection.net/static/dataset/baseline/highway.zip) (27.8 MB) |
| `turnpike` | 1500 | [turnpike_0_5fps.zip](https://changedetection.net/static/dataset/lowFramerate/turnpike_0_5fps.zip) (17.3 MB) |

Larger copies for scaling tests (same file names):

```powershell
uv run --no-project --with pillow -- python -I scripts/resize_frames.py datasets/highway 2   # -> datasets/highway_640x480
uv run --no-project --with pillow -- python -I scripts/resize_frames.py datasets/highway 4   # -> datasets/highway_1280x960
```

## Build and run

```powershell
g++ -O2 -fopenmp -static -Wall src/seq.cpp src/image_io.cpp -o bin/seq.exe
.\bin\seq.exe "datasets/highway/in%06d.jpg" 300 150 40 output/seq
```

Arguments: `<frame_pattern> <M frames> <target frame 1..M> <TH> <out_dir>`. Writes `Estimated_Background.png` and `Foreground_Mask.png`, and prints one line:

```
seq M=300 W=320 H=240 TH=40 algo=0.003000 io=0.211323
```

`algo` is Step 1 + Step 2 only. `io` is disk read + write. Both are timed with `omp_get_wtime()`. On MSYS2 it only ticks every 1 ms, so benchmark with the 640×480 and 1280×960 sets.

Self-check: `g++ -O2 tests/test_seq.cpp -o bin/test_seq.exe; .\bin\test_seq.exe` prints `OK`.

## Shared code (use it in the OpenMP and MPI versions)

- `src/image_io.h`: `load_gray`, `save_gray`, `load_frames`. Images are flattened 1D `unsigned char` arrays, `N = W*H`. Frame `m` starts at `frames + (size_t)m*N`.
- `src/bgsub_seq.h`: the sequential reference kernel.

## Parity contract

The OpenMP and MPI outputs must match the sequential ones byte for byte. Use exactly:

| Step | Rule |
|--|--|
| Sum | `int` per pixel (exact in any order, so any split or reduction gives the same result). Never sum in `float`. |
| Background | `B = (float)sum / M`, saved as `(unsigned char)(B + 0.5f)` |
| Mask | `fabsf(B - target) > TH ? 255 : 0` (strict `>`) |
| TH | Same value in all three versions for a given scene: **40 for highway** (F1 0.770), **20 for turnpike** (F1 0.847). Tuned against CDnet ground truth with `scripts/th_sweep.py <name>`. |

Check: write through `save_gray`, then compare:

```powershell
fc.exe /b output\seq\Foreground_Mask.png output\omp\Foreground_Mask.png
```

## Note for OpenMP

Keep the frame loop outside and the pixel loop inside, and put `#pragma omp for` on the pixel loop. Each thread then owns a range of pixels across all frames, so no array reduction is needed. Swapping the loops (pixel-outer) gives the same result but runs 4.5–15.6× slower sequentially, because it reads memory with a stride of a whole frame.
