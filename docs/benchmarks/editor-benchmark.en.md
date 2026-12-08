# Linux desktop Markdown editor benchmark

[简体中文](editor-benchmark.md) · English

This report measures file operations in default editor views. For rendered first-page latency, navigation to the end and memory across four sizes, see the [Markdown preview benchmark](markdown-preview.en.md).

Eleven editors ran on the same Ryzen 9 9950X. Each editor opened a short document, a document with 1,000 formulas, and a 66k-line document in three fresh processes per workload. Of 99 runs, 87 completed opening, editing, saving, and scrolling. [All metrics and completion counts](editors-linux/report.md) · [Raw samples](editors-linux/samples.jsonl) · [Environment, versions, and input hashes](editors-linux/environment.json)

## Fastmark and ghostwriter

| Workload | Editor | Launch to visible text | Keystroke to visible edit | Wheel to visible change | Process tree PSS |
| --- | --- | ---: | ---: | ---: | ---: |
| Short | Fastmark | 123.8 ms | 8.7 ms | 8.9 ms | 44.5 MiB |
| Short | ghostwriter | 933.7 ms | 8.3 ms | 8.7 ms | 427.2 MiB |
| 66k lines | Fastmark | 501.2 ms | 8.3 ms | 15.6 ms | 99.3 MiB |
| 66k lines | ghostwriter | 2,405.9 ms | 145.3 ms | 8.5 ms | 819.9 MiB |

Moving from the short document to the long one raised median PSS by 54.8 MiB for Fastmark and 392.7 MiB for ghostwriter. On the long document, Fastmark displayed the text and the edit sooner. Ghostwriter showed the scroll movement sooner. On the short document, the keystroke difference fell below one screenshot polling interval.

Kate showed the long document in 204.5 ms at 61.8 MiB PSS, the lowest launch time and memory use among editors that completed all operations for that workload. Fastmark used its default split view. Kate and VS Code used their text editing views, which require different layout work. In all three runs, Typora’s default view reported that the file was too large, and MarkText and Marker failed to display a recognizable start marker within 60 seconds. Apostrophe displayed the text, but the test could not verify deletion within 60 seconds. The results retain measurements for stages that completed.

## Run the benchmark again

From the repository root, this command builds the current Fastmark release binary, runs all three documents, and reports median differences from the recorded baseline.

```sh
python scripts/benchmarks/bench-editors.py --editors fastmark --baseline docs/benchmarks/editors-linux
```

Current Fastmark versions open in full-page preview for the launch and idle measurements. The harness then switches to split view for editing. The published baseline started in split view.

On a machine with all editors installed, the following command reproduces all 99 runs. The recorded run took about 20 minutes including timeouts. Use `--runs 5` for more samples, or narrow the selection with `--fixtures short` or `--editors fastmark ghostwriter`.

```sh
python scripts/benchmarks/bench-editors.py --config docs/benchmarks/editors-linux/launch.json --baseline docs/benchmarks/editors-linux
```

Each run creates a timestamped directory under `dist/benchmarks/editor-bench-*/` containing a Markdown report, per-run JSONL, environment JSON, application logs, and screenshots of failures. You can point `--baseline` at an earlier run. The script compares measurements only when input SHA-256 hashes match. After a timeout, missing program, or unexpected process exit, it continues with the remaining combinations, writes the report, and returns a nonzero exit status.

### Prepare another machine

- **Use installed editors.** Install Python 3, NumPy, Pillow with XCB support, psutil, Xvfb, xauth, libXtst, libX11, D-Bus, and the Fastmark build dependencies in the [README](../README.en.md). Omit `--config` to use programs in your PATH. To specify commands and versions for nonstandard installations or non-Arch packages, see the [example configuration](editors-linux/launch.json).
- **Reuse the recorded Arch x86-64 versions.** Install the tools above, the desktop runtime libraries, ghostwriter, Apostrophe, Pandoc, Electron 44, and Python 3.14. The preparation script below uses curl, bsdtar, sha256sum, and glib-compile-schemas to download eight editors and selected dependencies, verify them, and extract them into `dist/editor-tools/`. The system supplies shared dependencies such as Qt, GTK, WebKit, and fonts. Verified cached packages can be reused offline. [Archive checksums](editors-linux/archives.sha256)

```sh
scripts/benchmarks/prepare-editor-bench.sh
```

## Measurement protocol

| Metric | What the test measures |
| --- | --- |
| Startup | Process creation to the first Xvfb screenshot showing the distinctive sequence of solid glyphs at the start of the document. Indexing and layout can continue in the background. |
| Keystroke latency | Focus the first line, send Backspace at its end, and wait for the final glyph to disappear while the preceding glyph stays in place. Read the saved file to verify the deletion. |
| Save | Send Ctrl+S and wait for a separate file handle to read the expected first line. If autosave has already written the change, record autosave. This measures when another process can see the edit. |
| Scroll latency | Send one downward wheel event over the text and wait for more than two glyph widths of pixels to change on the marker’s scan line. |
| Startup CPU | When the marker appears, sum user and kernel CPU time for the editor and its live descendants. Short-lived helper processes may have exited before sampling. |
| CPU after first paint | Start 1.2 seconds after the marker appears. Over about two idle seconds, divide process tree CPU time consumed by wall time. 100% corresponds to one logical core and can include ongoing startup work. |
| PSS, RSS, process count | At the end of that interval, sample the process tree using Linux `smaps_rollup`. PSS apportions shared pages. Summed RSS counts shared pages in each process. |

Each sample uses a fresh document copy, HOME, and XDG configuration. A private D-Bus session and 1280 × 800, 24-bit Xvfb display run at scale 1 with software OpenGL. The system file cache stays enabled. The first editor rotates each round. Obsidian uses a temporary vault in editing mode, VS Code disables extensions and skips its welcome page, and Zettlr skips onboarding. The other editors start with their defaults. CPU and memory cover the application process tree. The display server and separate session services are outside that boundary.

The short document repeats the original Chinese example four times to allow scrolling. The math workload generates 1,000 paragraphs with different upper integration limits. The long workload uses the [original long fixture](../../examples/长文综合测试.md). All three begin with the same editable marker. Pixel timings include input injection, screenshots, and recognition, with at least 5 ms between checks. Three samples per combination are suitable for same-machine regressions and order-of-magnitude comparisons. For separate preview repaint measurements, see the [native preview benchmark](native-preview.en.md).

## Disk usage

Arch figures use recorded package installation sizes. Standalone archives use the logical sizes of regular files. Fastmark uses the measured release executable. Bundled runtimes count toward archive size. System dependencies such as Electron are listed separately.

| Distribution | MiB | Scope |
| --- | ---: | --- |
| Fastmark | 1.25 | Release executable, requires system Qt, KDE, and JKQTMathText |
| ghostwriter | 2.82 | Arch application package, requires system Qt and Qt WebEngine among others |
| Apostrophe | 2.17 | Arch application package |
| ReText | 1.42 | Arch application package |
| Marker | 5.50 | Arch application package |
| Obsidian | 23.81 | Arch application package, uses Electron 43 (337.98 MiB) |
| Kate | 36.12 | Arch application package |
| Zettlr | 73.43 | Arch application package, uses Electron 44 (304.53 MiB) |
| Typora | 386.47 | Official Linux x64 archive |
| MarkText | 446.22 | Official Linux x64 archive |
| VS Code | 1,057.14 | Microsoft Linux x64 archive |

Use `stat -c %s target/release/fastmark` to check binary bytes. For Arch archives, read `size` in `.PKGINFO` or `%SIZE%` in pacman’s local database for installed packages. For standalone tar archives, use Python’s `tarfile` to sum `size` over members where `isfile()` is true. One MiB is 1,048,576 bytes.

## Selection

The benchmark covers Linux GUI editors that can open the same local Markdown file, including writing tools, knowledge bases, and code editors. Joplin imports Markdown into a notebook. Ulysses runs on Apple platforms, Bear has Apple and web clients, and StackEdit runs in a browser. These products and terminal editors were outside this local-file test. [Joplin import guide](https://joplinapp.org/help/apps/import_export/) · [Ulysses](https://ulysses.app/) · [Bear](https://bear.app/) · [StackEdit](https://stackedit.io/)
