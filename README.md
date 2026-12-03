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
              omp_kernels.h             (Cristiana)
              pthread_kernels.h         (Jorge)
src/          image.c, kernels.c, main.c
              omp_kernels.c             (Cristiana)
              pthread_kernels.c         (Jorge)
              bench.c                   (Cristiana)
tests/        test_small.c              (hand-checkable 4x4 tests)
              test_pthread.c            (Pthreads correctness & edge-case tests)
third_party/  stb_image.h, stb_image_write.h
images/       test images (portrait/landscape, 512 and 1024)
results/      outputs, one subfolder per image, bench.csv, and plots/
scripts/      plot_results.py, summarize_tables.py
```

## Build and Test
```bash
make                # builds seq_demo, test_small and bench
make test           # runs the 4x4 tests that can be verified by hand
make test-pthread   # builds and runs Pthreads correctness tests (1, 2, 4, 8 threads)
./build/seq_demo images/portrait_512.png results/portrait_512
make bench          # full benchmark: sequential vs OpenMP vs Pthreads -> results/bench.csv
python3 scripts/plot_results.py       # generates PNG plots in results/plots/
python3 scripts/summarize_tables.py   # prints Markdown tables from results/bench.csv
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
**Files:** `include/pthread_kernels.h`, `src/pthread_kernels.c`, `tests/test_pthread.c` — exposes `blur_pthread()` / `scale_pthread()` (returning `0` on success, `-1` on invalid parameters or thread creation failure) and benchmark-compatible wrappers `blur_pth()` / `scale_pth()`.

- **Row-range decomposition:** Output height `total_rows` (`h` for blur, destination height `nh` for scaling) is divided evenly across `active = min(num_threads, total_rows)` threads using `base = total_rows / active` and `rem = total_rows % active`. Thread `t` processes `[y0, y1)` where the first `rem` threads take `base + 1` rows and the remaining threads take `base`, calling `blur_rows` / `scale_rows` directly so pixel arithmetic matches the sequential baseline (`max_diff = 0`).
- **Synchronization & dispatch:** Uses a fork-join model (`pthread_create()` per worker and `pthread_join()` on all spawned workers before returning) rather than a persistent barrier pool, so `512x512` measurements naturally include thread-launch overhead as specified. For `active <= 1`, execution runs directly on the calling thread without spawning an OS thread.
- **Races, aliasing, and false sharing:** Rejects `NULL` pointers, non-positive dimensions, and in-place aliasing (`in == out`). Each worker receives its own read-only `PthreadTask` element and writes exclusively to disjoint output rows `[y0, y1)`. Since benchmark image widths (`256`, `512`, `1024`, `2048` bytes) are multiples of 64 bytes, adjacent worker row strips align to distinct cache lines. Verified with `make test-pthread` and ThreadSanitizer (`-fsanitize=thread`) with zero data races.
- **Integration issue resolved:** `origin/main`'s `src/bench.c` calls `blur_pth` / `scale_pth`, whereas the initial Pthreads module defined `blur_pthread` / `scale_pthread`. Keeping both declarations in `include/pthread_kernels.h` with thin wrappers in `src/pthread_kernels.c` resolved the mismatch without breaking either `tests/test_pthread.c` or `src/bench.c`.
- **How to run:** `make test-pthread` runs defensive argument checks, synthetic boundary tests (`4x4`, `7x5`, `8x1`, `1x8`), wrapper checks, and all 4 dataset PNGs across `p ∈ {1, 2, 4, 8}`.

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

All measurements below were recorded in WSL on an AMD Ryzen 5 7235HS (4 cores / 8 logical threads) from `results/bench.csv` (`1` warm-up + `5` timed repetitions per configuration, `max_diff = 0` and `n_diff = 0` across all 156 configurations). Re-generate tables and plots anytime with `python3 scripts/summarize_tables.py` and `python3 scripts/plot_results.py`.

### Sequential baseline (Thelma)

| Image | Operation | Output | Median (ms) | Min (ms) | Max (ms) | Range (ms) |
|---|---|---|---:|---:|---:|---:|
| `portrait_512` | `blur` | 512x512 | 2.874 | 2.724 | 3.708 | 0.984 |
| `portrait_512` | `down_0.5x` | 256x256 | 0.850 | 0.793 | 0.877 | 0.084 |
| `portrait_512` | `up_2.0x` | 1024x1024 | 13.525 | 13.274 | 13.784 | 0.510 |
| `portrait_1024` | `blur` | 1024x1024 | 11.485 | 11.047 | 11.983 | 0.936 |
| `portrait_1024` | `down_0.5x` | 512x512 | 3.358 | 3.262 | 3.917 | 0.655 |
| `portrait_1024` | `up_2.0x` | 2048x2048 | 54.361 | 52.734 | 62.051 | 9.318 |
| `landscape_512` | `blur` | 512x512 | 2.802 | 2.695 | 3.449 | 0.754 |
| `landscape_512` | `down_0.5x` | 256x256 | 0.815 | 0.802 | 0.893 | 0.091 |
| `landscape_512` | `up_2.0x` | 1024x1024 | 13.698 | 13.162 | 14.773 | 1.611 |
| `landscape_1024` | `blur` | 1024x1024 | 13.423 | 11.783 | 18.158 | 6.375 |
| `landscape_1024` | `down_0.5x` | 512x512 | 4.009 | 3.226 | 5.589 | 2.363 |
| `landscape_1024` | `up_2.0x` | 2048x2048 | 54.151 | 53.594 | 55.502 | 1.908 |

- Because both kernels execute fixed operations per pixel independent of image content, `portrait` and `landscape` exhibit nearly identical sequential runtimes at each resolution.
- Scaling from `512x512` to `1024x1024` increases pixel count by 4× and scales sequential runtime proportionally (~4.0× for `blur` and `up_2.0x`).

### OpenMP (Cristiana)

| Image | Operation | Schedule | p=1 (ms / S) | p=2 (ms / S) | p=4 (ms / S) | p=8 (ms / S) |
|---|---|---|---:|---:|---:|---:|
| `portrait_512` | `blur` | `static` | 2.754 (1.04x) | 2.342 (1.23x) | 1.484 (1.94x) | 1.828 (1.57x) |
| `portrait_512` | `blur` | `dynamic` | 2.712 (1.06x) | 1.501 (1.91x) | 1.406 (2.04x) | 1.199 (2.40x) |
| `portrait_512` | `down_0.5x` | `static` | 0.840 (1.01x) | 0.440 (1.93x) | 0.345 (2.46x) | 0.194 (4.39x) |
| `portrait_512` | `down_0.5x` | `dynamic` | 0.845 (1.01x) | 0.456 (1.87x) | 0.265 (3.21x) | 0.173 (4.93x) |
| `portrait_512` | `up_2.0x` | `static` | 13.846 (0.98x) | 10.623 (1.27x) | 5.263 (2.57x) | 3.399 (3.98x) |
| `portrait_512` | `up_2.0x` | `dynamic` | 13.163 (1.03x) | 7.192 (1.88x) | 4.137 (3.27x) | 3.014 (4.49x) |
| `portrait_1024` | `blur` | `static` | 11.388 (1.01x) | 7.493 (1.53x) | 5.765 (1.99x) | 5.873 (1.96x) |
| `portrait_1024` | `blur` | `dynamic` | 11.415 (1.01x) | 6.181 (1.86x) | 5.577 (2.06x) | 3.194 (3.60x) |
| `portrait_1024` | `down_0.5x` | `static` | 3.384 (0.99x) | 2.756 (1.22x) | 1.411 (2.38x) | 7.895 (0.43x) |
| `portrait_1024` | `down_0.5x` | `dynamic` | 3.352 (1.00x) | 1.683 (2.00x) | 1.361 (2.47x) | 2.383 (1.41x) |
| `portrait_1024` | `up_2.0x` | `static` | 55.637 (0.98x) | 31.336 (1.73x) | 21.082 (2.58x) | 12.256 (4.44x) |
| `portrait_1024` | `up_2.0x` | `dynamic` | 63.411 (0.86x) | 30.204 (1.80x) | 17.467 (3.11x) | 11.274 (4.82x) |
| `landscape_512` | `blur` | `static` | 2.753 (1.02x) | 1.495 (1.87x) | 1.466 (1.91x) | 1.798 (1.56x) |
| `landscape_512` | `blur` | `dynamic` | 2.693 (1.04x) | 1.581 (1.77x) | 0.935 (3.00x) | 1.039 (2.70x) |
| `landscape_512` | `down_0.5x` | `static` | 0.819 (1.00x) | 0.612 (1.33x) | 0.333 (2.45x) | 8.003 (0.10x) |
| `landscape_512` | `down_0.5x` | `dynamic` | 0.830 (0.98x) | 0.534 (1.53x) | 0.294 (2.77x) | 7.998 (0.10x) |
| `landscape_512` | `up_2.0x` | `static` | 13.361 (1.03x) | 7.238 (1.89x) | 5.272 (2.60x) | 3.100 (4.42x) |
| `landscape_512` | `up_2.0x` | `dynamic` | 13.458 (1.02x) | 8.722 (1.57x) | 5.122 (2.67x) | 3.827 (3.58x) |
| `landscape_1024` | `blur` | `static` | 11.515 (1.17x) | 6.339 (2.12x) | 6.180 (2.17x) | 6.153 (2.18x) |
| `landscape_1024` | `blur` | `dynamic` | 11.099 (1.21x) | 11.420 (1.18x) | 4.771 (2.81x) | 3.092 (4.34x) |
| `landscape_1024` | `down_0.5x` | `static` | 3.365 (1.19x) | 2.012 (1.99x) | 1.464 (2.74x) | 7.815 (0.51x) |
| `landscape_1024` | `down_0.5x` | `dynamic` | 3.336 (1.20x) | 1.685 (2.38x) | 1.116 (3.59x) | 7.986 (0.50x) |
| `landscape_1024` | `up_2.0x` | `static` | 54.761 (0.99x) | 35.604 (1.52x) | 21.001 (2.58x) | 15.487 (3.50x) |
| `landscape_1024` | `up_2.0x` | `dynamic` | 61.814 (0.88x) | 28.805 (1.88x) | 17.470 (3.10x) | 11.339 (4.78x) |

- **Static vs. Dynamic:** On `1024x1024` `up_2.0x` and `blur`, `schedule(dynamic, 1)` consistently outperformed `schedule(static)` at `p=4` and `p=8` (reaching **4.82×** on `portrait_1024 up_2.0x` vs. **4.44×** static, and **3.60×–4.34×** on `1024x1024 blur` vs. **1.96×–2.18×** static). Although per-row arithmetic is uniform, dynamic row assignment helps absorb OS background jitter and asymmetric SMT core speeds when running inside WSL2.
- **Barrier/oversubscription cliff on `down_0.5x` at `p=8`:** On `down_0.5x` (a sub-4 ms workload), several `p=8` OpenMP runs spiked to ~`7.9–8.0 ms` (`0.10x–0.51x`) due to team synchronization and hyper-thread scheduling contention dominating such short compute intervals.

### Pthreads (Jorge)

| Image | Operation | p=1 (ms / S) | p=2 (ms / S) | p=4 (ms / S) | p=8 (ms / S) |
|---|---|---:|---:|---:|---:|
| `portrait_512` | `blur` | 3.214 (0.89x) | 2.942 (0.98x) | 2.108 (1.36x) | 2.531 (1.14x) |
| `portrait_512` | `down_0.5x` | 1.204 (0.71x) | 1.388 (0.61x) | 0.721 (1.18x) | 1.555 (0.55x) |
| `portrait_512` | `up_2.0x` | 13.613 (0.99x) | 7.279 (1.86x) | 5.724 (2.36x) | 4.661 (2.90x) |
| `portrait_1024` | `blur` | 10.815 (1.06x) | 6.817 (1.68x) | 5.596 (2.05x) | 5.424 (2.12x) |
| `portrait_1024` | `down_0.5x` | 3.686 (0.91x) | 2.122 (1.58x) | 1.771 (1.90x) | 2.354 (1.43x) |
| `portrait_1024` | `up_2.0x` | 54.308 (1.00x) | 32.035 (1.70x) | 20.774 (2.62x) | 13.319 (4.08x) |
| `landscape_512` | `blur` | 3.160 (0.89x) | 1.865 (1.50x) | 1.912 (1.47x) | 2.579 (1.09x) |
| `landscape_512` | `down_0.5x` | 1.267 (0.64x) | 0.976 (0.83x) | 0.882 (0.92x) | 1.946 (0.42x) |
| `landscape_512` | `up_2.0x` | 13.359 (1.03x) | 7.213 (1.90x) | 5.492 (2.49x) | 4.878 (2.81x) |
| `landscape_1024` | `blur` | 11.073 (1.21x) | 5.920 (2.27x) | 5.456 (2.46x) | 4.479 (3.00x) |
| `landscape_1024` | `down_0.5x` | 3.377 (1.19x) | 2.225 (1.80x) | 1.793 (2.24x) | 1.876 (2.14x) |
| `landscape_1024` | `up_2.0x` | 54.859 (0.99x) | 34.019 (1.59x) | 20.253 (2.67x) | 14.153 (3.83x) |

![Pthreads Scaling by Image Class and Resolution](results/plots/pthreads_scaling.png)

- **Thread-launch overhead vs. problem size:** Because `pthread_create()` and `pthread_join()` are called on every operation invocation, tiny workloads (`512x512 down_0.5x` at `< 1 ms`) are dominated by thread creation cost, yielding slowdowns (`0.42x–1.18x`) and peaking at `p=4`. On `512x512 blur` (~`2.8 ms`), Pthreads reaches `1.36x–1.50x` before degrading at `p=8`.
- **Strong scaling on compute-dense workloads:** When work per thread grows (`1024x1024 up_2.0x`, ~`54 ms` sequential), thread-spawn cost is amortized and Pthreads scales steadily to **3.83x–4.08x** at `p=8` (~`48–51%` efficiency on 4 physical cores / 8 SMT threads).

### Comparison

| Image | Operation | Seq (ms) | OMP static best | OMP dynamic best | Pthreads best |
|---|---|---:|---|---|---|
| `portrait_512` | `blur` | 2.874 | 1.484 ms (1.94x @ p=4) | 1.199 ms (2.40x @ p=8) | 2.108 ms (1.36x @ p=4) |
| `portrait_512` | `down_0.5x` | 0.850 | 0.194 ms (4.39x @ p=8) | 0.173 ms (4.93x @ p=8) | 0.721 ms (1.18x @ p=4) |
| `portrait_512` | `up_2.0x` | 13.525 | 3.399 ms (3.98x @ p=8) | 3.014 ms (4.49x @ p=8) | 4.661 ms (2.90x @ p=8) |
| `portrait_1024` | `blur` | 11.485 | 5.765 ms (1.99x @ p=4) | 3.194 ms (3.60x @ p=8) | 5.424 ms (2.12x @ p=8) |
| `portrait_1024` | `down_0.5x` | 3.358 | 1.411 ms (2.38x @ p=4) | 1.361 ms (2.47x @ p=4) | 1.771 ms (1.90x @ p=4) |
| `portrait_1024` | `up_2.0x` | 54.361 | 12.256 ms (4.44x @ p=8) | 11.274 ms (4.82x @ p=8) | 13.319 ms (4.08x @ p=8) |
| `landscape_512` | `blur` | 2.802 | 1.466 ms (1.91x @ p=4) | 0.935 ms (3.00x @ p=4) | 1.865 ms (1.50x @ p=2) |
| `landscape_512` | `down_0.5x` | 0.815 | 0.333 ms (2.45x @ p=4) | 0.294 ms (2.77x @ p=4) | 0.882 ms (0.92x @ p=4) |
| `landscape_512` | `up_2.0x` | 13.698 | 3.100 ms (4.42x @ p=8) | 3.827 ms (3.58x @ p=8) | 4.878 ms (2.81x @ p=8) |
| `landscape_1024` | `blur` | 13.423 | 6.153 ms (2.18x @ p=8) | 3.092 ms (4.34x @ p=8) | 4.479 ms (3.00x @ p=8) |
| `landscape_1024` | `down_0.5x` | 4.009 | 1.464 ms (2.74x @ p=4) | 1.116 ms (3.59x @ p=4) | 1.793 ms (2.24x @ p=4) |
| `landscape_1024` | `up_2.0x` | 54.151 | 15.487 ms (3.50x @ p=8) | 11.339 ms (4.78x @ p=8) | 14.153 ms (3.83x @ p=8) |

![Speedup Comparison](results/plots/speedup_comparison.png)
![Runtime Comparison](results/plots/runtime_comparison.png)
![Parallel Efficiency at 1024x1024](results/plots/efficiency_1024.png)

#### Key Conclusions
1. **Correctness:** Reusing Thelma's row-based kernels (`blur_rows` and `scale_rows`) guarantees bit-identical output across Sequential, OpenMP (`static` and `dynamic`), and Pthreads (`max_diff = 0`, `n_diff = 0` for all 156 benchmarked runs).
2. **Thread pool amortization (OpenMP vs. Pthreads):** OpenMP's persistent worker pool outperforms fork-join Pthreads on short kernels (`512x512` `blur` and `down_0.5x`), where repeated `pthread_create`/`pthread_join` syscalls add ~`0.4–1.0 ms` of overhead. On `1024x1024` `up_2.0x` (~`54 ms`), that overhead becomes minor and Pthreads (`3.83x–4.08x`) performs competitively with OpenMP `static` (`3.50x–4.44x`).
3. **Physical cores vs. Hyper-Threading (`p=4` vs. `p=8`):** On this 4-core/8-thread CPU, memory-light/short kernels (`down_0.5x` and `512x512 blur`) typically peak at `p=4` and lose efficiency (or hit scheduling spikes) at `p=8`, whereas compute-dense `up_2.0x` benefits from SMT at `p=8` (`3.83x–4.82x`).
4. **OpenMP scheduling:** `schedule(dynamic, 1)` unexpectedly matched or beat `schedule(static)` on `1024x1024` `blur` and `up_2.0x` because dynamic row pulling reduces straggler delays caused by OS/VM scheduling jitter across hyper-threads.