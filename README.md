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
make          # builds seq_demo and test_small
make test     # runs the 4x4 tests that can be verified by hand
./build/seq_demo images/portrait_512.png results/portrait_512
```
Requires `gcc` and `make`. To read/write PNG/JPG, `stb_image.h` and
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
_(pending: file, scheduling choices, how rows are split, how to run, issues found)_

## Pthreads Implementation (Jorge)
_(pending: file, row-range decomposition, join/barrier usage, how to run, issues found)_

## Benchmark Methodology
- 2 image classes (portrait, landscape) × 2 resolutions (512×512, 1024×1024).
- 1 untimed warm-up run + 5 timed runs per configuration; report median and range.
- Disk I/O is excluded from timing.
- Threads p ∈ {1, 2, 4, 8}; OpenMP compares `static` vs. `dynamic` scheduling.

## Results and Analysis

### Sequential baseline (Thelma)
_(pending: timing tables, median and range per image and operation)_

### OpenMP (Cristiana)
_(pending: tables, static vs. dynamic comparison, speedup plots and discussion)_

### Pthreads (Jorge)
_(pending: tables, speedup plots and discussion)_

### Comparison
_(pending: OpenMP vs. Pthreads vs. sequential, conclusions)_