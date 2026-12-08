# HPC-Parallel-Background-Subtraction
Parallel Background Subtraction using Mean Averaging, implemented in Sequential, OpenMP, and MPI with dynamic input sizes and thread/process scaling.

## Setup (Windows)

Toolchain: MSYS2 UCRT64 gcc + OpenMP + MS-MPI headers.

```powershell
winget install --id MSYS2.MSYS2 -e
C:\msys64\usr\bin\bash.exe -lc "pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-libgomp mingw-w64-ucrt-x86_64-msmpi mingw-w64-ucrt-x86_64-make"
```

Add `C:\msys64\ucrt64\bin` to your PATH. Running MPI programs also needs the Microsoft MS-MPI runtime (`mpiexec`, from `Microsoft MPI` installer).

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

Using `make` (in MSYS2 / Git Bash / Linux):

```bash
make all                                      # builds bin/main (seq+omp) and bin/mpi
make run-seq  DATASET=highway M=300 TARGET=150 TH=40
make run-omp  DATASET=highway M=300 TARGET=150 TH=40 THREADS=4
make run-mpi  DATASET=highway M=300 TARGET=150 TH=40 PROCS=4
make verify   DATASET=highway M=300 TARGET=150 TH=40 THREADS=4 PROCS=4
```

Or directly with `g++`:

```powershell
g++ -O2 -fopenmp -Wall -std=c++17 src/main.cpp src/image_io.cpp -o bin/main.exe
g++ -O2 -Wall -std=c++17 src/mpi.cpp src/image_io.cpp -lmsmpi -o bin/mpi.exe

.\bin\main.exe seq datasets/highway 300 150 40 output/highway/seq
.\bin\main.exe omp datasets/highway 300 150 40 4 output/highway/omp
mpiexec -n 4 .\bin\mpi.exe datasets/highway 300 150 40 output/highway/mpi
```

Arguments: `<frames_folder> <M frames (0=all)> <target frame 1..M (0=middle)> <TH> [num_threads for omp] <out_dir>`. Writes `Estimated_Background.png` and `Foreground_Mask.png`, and prints one line:

```
seq M=300 W=320 H=240 TH=40 algo=0.003000 io=0.211323
omp threads=4 M=300 W=320 H=240 TH=40 algo=0.001500 io=0.210000
mpi procs=4 M=300 W=320 H=240 TH=40 algo=0.004200 io=0.215000
```

`algo` is Step 1 + Step 2 only (including MPI collective communication for `mpi`). `io` is disk read + write. On MSYS2, `omp_get_wtime()` only ticks every 1 ms, so benchmark with the 640×480 and 1280×960 sets.

## Unit tests

```bash
make test       # runs test-seq, test-omp, and test-mpi
make test-seq   # sequential kernel self-check
make test-omp   # OpenMP kernel self-check
make test-mpi   # MPI kernel self-check (tests 2x2, uneven 5x7, synthetic 17x123)
```

## Shared code

- `src/image_io.h`: `load_gray`, `save_gray`, `load_frames`. Images are flattened 1D `unsigned char` arrays, `N = W*H`. Frame `m` starts at `frames + (size_t)m*N`.
- `src/frame_pattern.h`: `find_frames` lists the frames of a folder: the biggest group of numbered files (same prefix and extension) sorted by number, gaps allowed; if the folder has no such sequence, every image in it, sorted by name.
- `src/bgsub_seq.h`: the sequential reference kernel.
- `src/bgsub_omp.h`: the OpenMP kernel.
- `src/bgsub_mpi.h`: the MPI distributed-memory kernel.

## Parity contract

The OpenMP and MPI outputs must match the sequential ones byte for byte. Use exactly:

| Step | Rule |
|--|--|
| Sum | `int` per pixel (exact in any order, so any split or reduction gives the same result). Never sum in `float`. |
| Background | `B = (float)sum / M`, saved as `(unsigned char)(B + 0.5f)` |
| Mask | `fabsf(B - target) > TH ? 255 : 0` (strict `>`) |
| TH | Same value in all three versions for a given scene: **40 for highway** (F1 0.770), **20 for turnpike** (F1 0.847). Tuned against CDnet ground truth with `scripts/th_sweep.py <name>`. |

Check byte-for-byte parity on Windows:

```powershell
fc.exe /b output\highway\seq\Estimated_Background.png output\highway\omp\Estimated_Background.png
fc.exe /b output\highway\seq\Foreground_Mask.png output\highway\omp\Foreground_Mask.png
fc.exe /b output\highway\seq\Estimated_Background.png output\highway\mpi\Estimated_Background.png
fc.exe /b output\highway\seq\Foreground_Mask.png output\highway\mpi\Foreground_Mask.png
```

## Note for OpenMP

Keep the frame loop outside and the pixel loop inside, and put `#pragma omp for` on the pixel loop. Each thread then owns a range of pixels across all frames, so no array reduction is needed. Swapping the loops (pixel-outer) gives the same result but runs 4.5–15.6× slower sequentially, because it reads memory with a stride of a whole frame.
