# Fastmark native preview benchmark

[简体中文](native-preview.md) · English

This historical benchmark compares the WebEngine version at `9c23878` (now on `compatibility/webengine`) with the early native preview at `0186f77`. Both versions were built with the repository’s Arch recipe. Timings use the executables from those packages.

## Results

| Document | Metric | WebEngine | Native | Reduction |
| --- | --- | ---: | ---: | ---: |
| 1,001 formulas | Launch to first preview marker | 768.7 ms | 186.2 ms | 75.8% |
| 1,001 formulas | Keystroke to preview update | 44.0 ms | 34.8 ms | 20.9% |
| 1,001 formulas | Wheel input to preview change | 14.0 ms | 5.4 ms | 61.4% |
| 1,001 formulas | Process tree PSS | 412.1 MiB | 42.3 MiB | 89.7% |
| 1,001 formulas | Process count | 5 | 1 | 80.0% |
| 66k lines | Launch to first preview marker | 3,032.1 ms | 582.7 ms | 80.8% |
| 66k lines | Keystroke to preview update | 120.7 ms | 47.0 ms | 61.1% |
| 66k lines | Wheel input to preview change | 13.8 ms | 5.6 ms | 59.4% |
| 66k lines | Process tree PSS | 1,123.6 MiB | 100.4 MiB | 91.1% |
| 66k lines | Process count | 5 | 1 | 80.0% |

Each value is the median of five fresh launches. The versions alternated launch order each round. The first document contains 1,001 formulas. The [long fixture](../../examples/长文综合测试.md) contains 34,100 inline or display formulas in 2,003,245 bytes. Both inputs start with the same heading and local PNG marker. [Raw samples](native-preview.jsonl)

- **Startup** runs from process creation until the PNG marker first appears in the preview. It includes window creation, file loading, parsing, and the first visible render. The system file cache stays enabled.
- **Editing** runs from typing a character at the end of the first heading in split view until a screenshot detects a changed preview pixel. Both versions use a 28 ms debounce timer.
- **Scrolling** runs from one downward wheel event in the preview until a screenshot detects a change in that pane. Each run uses the median of eight events. This latency includes screenshot sampling. Sustained scroll frame rates and compositor behavior require measurements on the target desktop.
- **Memory** is a snapshot taken 1.2 seconds after the first preview marker appears. The test sums proportional set size (PSS) across the process tree using Linux `smaps_rollup`, which apportions shared mappings across processes.

## Size and dependencies

| Scope | WebEngine | Native | Reduction |
| --- | ---: | ---: | ---: |
| Packaged executable | 1,334,720 B | 1,005,184 B | 24.7% |
| Compressed Arch package | 781,136 B | 452,751 B | 42.0% |
| All installed Fastmark files | 1,475,289 B | 1,139,126 B | 22.8% |

Pacman manages shared dependencies separately. Replacing the direct dependency `qt6-webengine` (283.84 MiB installed) with `jkqtplotter` (10.01 MiB) gives a 273.84 MiB difference between those packages. Qt/KDE components, optional plugins, and transitive dependencies are accounted for separately. Other applications on the test machine still needed Qt WebEngine. The experimental package declared `jkqtplotter` and the test loaded its math library from a temporary directory.

## Document representation and math

Rust encodes parse events in a binary stream grouped by top-level block. Tags occupy one byte. Strings use UTF-8 and lengths use variable-length integers. The preview lays out Qt rich text documents for the current viewport and locates scroll positions using block heights. Edits trigger a new parse, with layout reused for matching blocks at the beginning and end. A single long paragraph, list, or table still needs layout for the entire block.

Both Rust parsers produced 21,519 blocks for the original long document. The combined block payload fell from 4,214,747 bytes of HTML to 2,007,061 bytes of binary data, a **52.4%** reduction. Process memory also includes containers, line indexes, fonts, and layout caches.

The document’s 34,100 formulas contained 21,857 distinct expressions. Each passed the native formula parser. Separate graphical tests checked the rendered output for inline math, nested fractions and radicals, and unbraced TeX arguments. JKQTMathText determines command coverage. On parse failure the preview shows the source. The experiment did not verify the full KaTeX command set or visual equivalence for every expression.

## Reproduce the measurements

The test ran on x86-64 Arch Linux with an AMD Ryzen 9 9950X, Qt 6.12.1, Qt WebEngine 6.140.0, and JKQtPlotter 5.0.0git20251013. A private 1280 × 800 Xvfb display used the default 1100 × 730 split-view window, scaling factor 1, and software OpenGL. Wayland sessions, GPUs, fonts, and other desktop processes can affect results.

Run `scripts/package-arch.sh` in each checkout and extract `usr/bin/fastmark` from each binary package. The benchmark needs Pillow, psutil, libXtst, Xvfb, and D-Bus.

```sh
QT_QPA_PLATFORM=xcb QT_SCALE_FACTOR=1 LIBGL_ALWAYS_SOFTWARE=1 \
  dbus-run-session -- xvfb-run -a -s '-screen 0 1280x800x24' \
  /usr/bin/python scripts/benchmarks/bench-preview.py /path/to/web/fastmark /path/to/native/fastmark \
  --runs 5 --output dist/benchmarks/preview-comparison
```

The SHA-256 checksum of the baseline package was `2d7822f4ce3363d0c0815bad2eab67ac07a277de36044042c6feb1bb5832b150`. The experimental package checksum was `134c911c89f423688bd5df719b62a3cf25e5d0805b011f3ab45963721bc85173`.
