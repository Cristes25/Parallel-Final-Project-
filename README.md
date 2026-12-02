# CDA 4125 – Final Project: Parallel Image Processing

Performance comparison between a sequential baseline and two parallel mechanisms
(**OpenMP** and **Pthreads**) on two grayscale image operations:

- **Filtering:** 3×3 Box Blur (weight 1/9), zero-padding on borders, no border renormalization.
- **Scaling:** Bilinear interpolation (0.5× and 2.0×), out-of-bound coordinates clamped to edge pixels.

## Team
| Member | Responsibility |
|---|---|
| Thelma | Sequential baseline, image I/O, correctness verification |
| Cristiana | OpenMP version (static vs. dynamic scheduling) and benchmark program |
| Jorge | Pthreads version and plots/tables |

## Repository Structure
```
include/      image.h, kernels.h        (shared interfaces)
src/          image.c, kernels.c, main.c
              omp_kernels.c             (Cristiana)
              pthread_kernels.c         (Jorge)
              bench.c                   (Cristiana)
tests/        test_small.c              (hand-checkable 4x4 tests)
third_party/  stb_image.h, stb_image_write.h
images/       test images (portrait/landscape, 512 and 1024)
results/      outputs, one subfolder per image, plus benchmark CSVs
scripts/      plotting / utilities
```

## Build and Test
```bash
make          # builds seq_demo, test_small and bench
make test     # runs the 4x4 tests that can be verified by hand
./build/seq_demo images/portrait_512.png results/portrait_512
make bench    # full benchmark: sequential vs OpenMP (vs Pthreads) -> results/bench.csv
```
Requires `gcc` and `make` with OpenMP (on Windows, use WSL/Ubuntu: `sudo apt install build-essential`). To read/write PNG/JPG, `stb_image.h` and
`stb_image_write.h` must be in `third_party/` (the Makefile detects them automatically).
Without them, only `.pgm` files work.

`seq_demo` writes three outputs into the given folder: `blur_seq.png` (same size as the input),
`down_0.5x_seq.png` and `up_2.0x_seq.png`. These are the reference results that the parallel
versions are compared against.

## Dataset
The two test images come from the **DIV2K** dataset (Agustsson & Timofte, 2017),
downloaded from Kaggle: https://www.kaggle.com/datasets/soumikrakshit/div2k-high-resolution-images

| Class | Original file | Files in `images/` |
|---|---|---|
| Portrait | `0268.png` | `portrait_512.png`, `portrait_1024.png` |
| Landscape | `0022.png` | `landscape_512.png`, `landscape_1024.png` |

Each image was center-cropped to a square and then resized to 1024×1024 and 512×512 from
the same crop. Images are converted to a single grayscale channel when loaded.

## Sequential Baseline and Shared Design (Thelma)
- **Image:** 1 channel, `unsigned char`, stored row by row: `pixel(x,y) = data[y*w + x]`.
- **Blur:** integer sum of the 9 neighbors, then `(sum + 4) / 9`. Out-of-bound pixels count as 0
  and the sum is always divided by 9 (no renormalization). Because it uses integer arithmetic, the
  result is exact and **identical** in any parallel version.
- **Bilinear:** pixel-center mapping, `src = (dst + 0.5)/factor - 0.5`; out-of-range coordinates
  are clamped to the border. Output size = `round(n * factor)`.
- **Interface for parallelization:** `blur_rows(..., y0, y1)` and `scale_rows(..., y0, y1)` process
  a range of rows. `blur_seq` / `scale_seq` only call them with the full range, so every parallel
  version can split the rows without rewriting the kernels.
- **Correctness:** `image_compare()` reports whether two images are identical, the maximum
  difference and the number of differing pixels. Every parallel version must give
  `max_diff = 0` against the sequential one.

## OpenMP Implementation (Cristiana)
**Files:** `include/omp_kernels.h`, `src/omp_kernels.c` — `blur_omp(..., p, sched)` and `scale_omp(..., p, sched)`.

- **Decomposition:** `#pragma omp parallel for num_threads(p)` over the **output rows**. Each iteration calls `blur_rows` / `scale_rows` for one row (`[y, y+1)`), so the per-pixel math is exactly Thelma's sequential code and the output is identical (`max_diff = 0`).
- **Scheduling compared:**
  - `schedule(static)`: each thread gets one contiguous block of ~h/p rows. Lowest overhead; each thread streams through its own band of the image.
  - `schedule(dynamic, 1)`: threads take one row at a time from a shared counter. It balances uneven work, but every row costs an atomic grab, and neighbouring rows land on different threads. Our rows all cost the same, so we expect no load-balancing benefit, only overhead.
- **Races / deadlock:** `default(none)` declares every variable's sharing explicitly (pattern from the course example `openmp/image-kernel-apply`). Each iteration writes only its own output row and the input is read-only, so there are no data races and no locks or atomics are needed. The only synchronisation is the implicit barrier at the end of `parallel for`, so deadlock is impossible.
- **What we did not take from the course example:** it averages only valid neighbours at the border (renormalisation, which the spec forbids), uses a 31×31 RGB kernel, averages 3 runs with no warm-up and never compares outputs.

## Pthreads Implementation (Jorge)
_(pending: file, row-range decomposition, join/barrier usage, how to run, issues found)_

## Benchmark Methodology
- 2 image classes (portrait, landscape) × 2 resolutions (512×512, 1024×1024).
- 1 untimed warm-up run + 5 timed runs per configuration; report median and range.
- Disk I/O is excluded from timing.
- Threads p ∈ {1, 2, 4, 8}; OpenMP compares `static` vs. `dynamic` scheduling.

**Benchmark program (Cristiana):** `src/bench.c` → `./build/bench [-o results/bench.csv] [-r 5] [-t 1,2,4,8] [image ...]`
- Runs sequential, OpenMP static, OpenMP dynamic and (once `src/pthread_kernels.c` exists) Pthreads for blur, down 0.5× and up 2.0× on the four test images (or the images given on the command line, any size).
- Keeps the CPU busy for ~0.5 s before the first timed run so the laptop's clock has ramped up (otherwise the sequential baseline, measured first, can run slower and inflate every speedup).
- Times only the kernel call with `omp_get_wtime()`; loading, saving and allocation are outside the timed region.
- Compares every parallel output with the sequential one using `image_compare` and records `max_diff` and `n_diff` in the CSV; exits with code 2 if any differ.
- CSV columns: `image, class, size, operation, in_w, in_h, out_w, out_h, mechanism, schedule, threads, median_ms, min_ms, max_ms, range_ms, speedup, efficiency, max_diff, n_diff`.
- Saves `results/<image>/{blur,down_0.5x,up_2.0x}_{seq,omp,pth}.png`.
- `results/` is in `.gitignore`; commit the final CSV with `git add -f results/bench.csv`.

**Before the final run:** laptop plugged in, Windows power mode *Best performance*, other apps closed. The Ryzen 5 7235HS has 4 cores / 8 threads, so p = 8 uses hyper-threading.

## Results and Analysis

### Sequential baseline (Thelma)
_(pending: timing tables, median and range per image and operation)_

### OpenMP (Cristiana)
_(pending: tables, static vs. dynamic comparison, speedup plots and discussion)_

### Pthreads (Jorge)
_(pending: tables, speedup plots and discussion)_

### Comparison
_(pending: OpenMP vs. Pthreads vs. sequential, conclusions)_