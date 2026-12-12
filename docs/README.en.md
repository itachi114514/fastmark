# Fastmark

[简体中文](../README.md) · **English**

Fastmark is a lightweight, high-performance Markdown editor and viewer for Linux, macOS and Windows, written in Rust. Compared with the 11 other mainstream applications tested, Fastmark starts up significantly faster, loads content faster as you scroll, uses less memory and handles large documents better.

Fastmark supports complex inline and display equations, including nested fractions, matrices and aligned multiline equations. It also supports common Markdown extensions such as tables, task lists, footnotes and strikethrough.

## Editing and preview

- **Synchronized scrolling.** Scroll either pane to bring the corresponding paragraph into view in the other. Switch to the editor alone for writing or a full-window preview for proofreading.
- **Markdown.** Fastmark supports CommonMark, tables, task lists, strikethrough, footnotes, and fenced code blocks. Image paths are relative to the document directory. HTTP(S) links open in the default browser. Raw HTML appears as text.
- **Math.** Use `$x^2$` for inline math and `$$…$$` for display math. The [formula layout examples](../examples/formula-layout.md) cover common notation.
- **Saving.** Fastmark replaces files atomically and preserves the UTF-8 BOM, LF or CRLF line endings, and the presence or absence of a final newline. If another program changes the file on disk, Fastmark prompts you to save your edits under a different name.

## Plugins

Open **Plugins → Manage Plugins…**. Install a plugin from the **Official Plugins** tab, choose **Install from Folder…**, or drop a plugin folder onto the window. In **Installed**, select a plugin to enable, disable, or uninstall it. The [official catalog](../plugins/) includes Paper and Midnight.

A JSON manifest can supply colors, fonts, translations and split orientation. Independent native Qt plugins can add rendering syntax, panels and commands that exchange data with other apps. Plugins start disabled. See the [v1 SDK](../native/fastmarkplugin.h), [buildable native example](../examples/plugins/markdown-tools) and [plugin guide in Chinese](plugins.md).

## Install on Arch Linux

On x86_64 Arch Linux, install the [fastmark AUR package](https://aur.archlinux.org/packages/fastmark) with yay.

```sh
yay -S fastmark
```

Launch **Fastmark** from the application menu, or select it under **Open With** in Dolphin.

## Build from source on Windows

On 64-bit Windows, install [MSYS2](https://www.msys2.org/), open the **MSYS2 UCRT64** terminal, and update with `pacman -Syu`. If prompted to restart the terminal, reopen UCRT64 and repeat the update. From the repository root, run the following commands.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{rust,gcc,cmake,ninja,qt6-tools,qt6-svg,qt6-translations,kxmlgui,syntax-highlighting,jkqtplotter}
cargo build --release --locked
./target/release/fastmark.exe "examples/example.md"
```

Run `cargo test --release --locked -- --include-ignored` for the unit and graphical editor tests. To launch from Explorer, run `install -m755 target/release/fastmark.exe /ucrt64/bin/fastmark.exe` and create a shortcut to that executable. It uses the DLLs and Qt plugins from the same UCRT64 installation.

## Install from source on macOS

Install the Xcode Command Line Tools and Homebrew, then run these commands from the repository root.

```sh
brew install cmake ninja rust qtbase qtsvg qttools qttranslations extra-cmake-modules gettext xz
make
make install
open -a /Applications/Fastmark.app
```

If you already have stable Rust 1.89 or later, you can omit `rust` from the Homebrew command. The first `make` downloads and builds the required KDE Frameworks 6 libraries and JKQTMathText, then creates `dist/macos/Fastmark.app`, which you can launch from Finder. By default, `make install` installs the app in `/Applications`. To install it for your account only, run `make install APP_DIR="$HOME/Applications"`. After upgrading Qt with Homebrew, run `make clean` to clear the previous build before reinstalling.

Run `make test` for the unit tests. To run the editor regression test on macOS using Qt’s offscreen backend, use the following command.

```sh
QT_QPA_PLATFORM=offscreen make test TEST_ARGS='edit_scroll_and_preview -- --ignored --nocapture'
```

## Usage

The interface follows your system language preferences by default and falls back to English. Open **Settings → Configure Fastmark…** (**Fastmark → Settings…** on macOS). Under **General**, choose **Follow system**, **English**, or **简体中文**. Click **OK** to apply the language immediately. Fastmark remembers it for future launches, including `--help`. With **Follow system** selected, use `LANGUAGE=en fastmark` or `LANGUAGE=zh_CN fastmark` to override the language for one invocation.

Run `fastmark` to start a blank document or `fastmark file.md` to open a file. You can also drag a local file into the window. Existing files open in full-page preview. Press `Ctrl+2` to edit in split view. To try the sample from the repository root, run `fastmark examples/example.md`.

| Shortcut | Action |
| --- | --- |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | Switch to editor / split view / preview |
| `Ctrl+N` / `Ctrl+O` | New / Open |
| `Ctrl+S` / `Ctrl+Shift+S` | Save / Save As |

Synchronized scrolling is on by default. Toggle it in the **View** menu.

## Build and test from source on Linux

You need stable Rust 1.89 or later, Cargo, CMake 3.20 or later, a C++20 compiler, and development files for Qt 6.5 or later (Widgets, Concurrent, Network, LinguistTools), KDE Frameworks 6 (XmlGui, SyntaxHighlighting), and JKQTMathText 6. On Arch, `qt6-tools` provides the translation tools and `qt6-translations` supplies translations for standard Qt widgets. From the repository root, run the following commands. Cargo invokes CMake to build the native interface.

```sh
cargo build --release --locked
cargo test --release --locked
./target/release/fastmark examples/example.md
```

The graphical regression test requires a Linux display session. It opens a test window and checks formula layout, scrolling, view switching, and saving.

```sh
cargo test --release --locked edit_scroll_and_preview -- --ignored --nocapture
```

The Rust file I/O and Markdown parser are in [src/](../src/). The Qt/KDE editor and preview are in [native/](../native/). For the test environment, data, and reproduction steps comparing the native preview with the earlier WebEngine version, see the [preview benchmark](benchmarks/native-preview.en.md).

## Performance

For 4 KiB, 64 KiB, 512 KiB and 2 MiB files, Fastmark’s median time to first preview was 67.1%, 71.2%, 68.2% and 44.3% shorter, respectively, than the next fastest editor shown at each size.

### 4 KiB

| 编辑器 / Editor | 完整次数 / Completed | 首个窗口 ms / Window (ms) | 启动至预览 ms / Preview (ms) | 跳至文末 ms / Jump (ms) | 首屏 PSS MiB / Initial PSS (MiB) | 文末 PSS MiB / End PSS (MiB) | 首屏 RSS MiB / Initial RSS (MiB) | 启动 CPU ms / Startup CPU (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Fastmark** | **3/3** | **91.8** | **156.5** | **9.9** | **42.6** | **42.6** | **99.8** | **120.0** |
| ghostwriter | 3/3 | 946.5 | 1236.6 | 23.3 | 477.9 | 478.8 | 750.9 | 1280.0 |
| Apostrophe | 3/3 | 650.7 | 1719.7 | 59.0 | 601.1 | 598.7 | 937.7 | 1820.0 |
| Typora | 3/3 | 305.4 | 800.4 | 367.7 | 596.1 | 618.8 | 1002.4 | 1200.0 |
| MarkText | 3/3 | 576.0 | 816.1 | 19.2 | 425.6 | 429.1 | 800.5 | 1030.0 |
| Obsidian | 3/3 | 260.0 | 689.6 | 43.8 | 462.8 | 463.8 | 820.1 | 1250.0 |
| Zettlr | 3/3 | 1429.9 | 1866.7 | 48.1 | 616.2 | 624.7 | 1114.2 | 2270.0 |
| VS Code | 3/3 | 183.8 | 1812.0 | 180.5 | 1483.8 | 1625.9 | 2432.6 | 4700.0 |
| ReText | 3/3 | 193.6 | 810.8 | 9.9 | 142.6 | 142.6 | 241.9 | 420.0 |
| Marker | 3/3 | 203.8 | 475.7 | 26.6 | 373.1 | 372.8 | 593.6 | 550.0 |

### 64 KiB

| 编辑器 / Editor | 完整次数 / Completed | 首个窗口 ms / Window (ms) | 启动至预览 ms / Preview (ms) | 跳至文末 ms / Jump (ms) | 首屏 PSS MiB / Initial PSS (MiB) | 文末 PSS MiB / End PSS (MiB) | 首屏 RSS MiB / Initial RSS (MiB) | 启动 CPU ms / Startup CPU (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Fastmark** | **3/3** | **91.8** | **174.5** | **9.9** | **46.0** | **46.0** | **103.1** | **140.0** |
| ghostwriter | 3/3 | 671.4 | 1079.7 | 18.8 | 547.9 | 550.5 | 816.9 | 1420.0 |
| Apostrophe | 3/3 | 473.2 | 1894.8 | 66.0 | 619.0 | 618.8 | 957.6 | 2330.0 |
| Typora | 3/3 | 214.0 | 802.7 | 419.1 | 667.7 | 737.2 | 1075.0 | 1370.0 |
| MarkText | 3/3 | 481.0 | 1791.4 | 50.1 | 685.3 | 689.0 | 1066.8 | 2740.0 |
| Obsidian | 3/3 | 270.0 | 769.7 | 37.2 | 531.8 | 533.1 | 889.6 | 1470.0 |
| Zettlr | 3/3 | 1226.5 | 1748.7 | 58.5 | 731.2 | 737.0 | 1232.0 | 2580.0 |
| VS Code | 3/3 | 183.5 | 2028.4 | 172.8 | 1506.0 | 1670.2 | 2463.4 | 5440.0 |
| ReText | 3/3 | 193.4 | 978.0 | 10.0 | 157.4 | 157.4 | 256.7 | 600.0 |
| Marker | 3/3 | 300.1 | 606.5 | 26.0 | 386.4 | 386.4 | 607.9 | 700.0 |

### 512 KiB

| 编辑器 / Editor | 完整次数 / Completed | 首个窗口 ms / Window (ms) | 启动至预览 ms / Preview (ms) | 跳至文末 ms / Jump (ms) | 首屏 PSS MiB / Initial PSS (MiB) | 文末 PSS MiB / End PSS (MiB) | 首屏 RSS MiB / Initial RSS (MiB) | 启动 CPU ms / Startup CPU (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Fastmark** | **3/3** | **91.7** | **292.6** | **9.9** | **69.7** | **69.7** | **127.0** | **260.0** |
| ghostwriter | 3/3 | 652.2 | 4284.2 | 26.4 | 961.9 | 965.5 | 1233.2 | 5180.0 |
| Apostrophe | 1/3 | 514.5 | 4656.2 (1) | 74.1 (1) | 787.3 (1) | 785.7 (1) | 1130.2 (1) | 7370.0 (1) |
| Typora | 3/3 | 224.0 | 1776.2 | 439.5 | 1082.1 | 1104.3 | 1490.7 | 2490.0 |
| MarkText | 3/3 | 480.4 | 9455.3 | 302.7 | 1941.3 | 1949.2 | 2324.8 | 12790.0 |
| Obsidian | 1/3 | 270.0 | 920.7 | 3232.7 (1) | 731.9 | 775.3 (1) | 1091.0 | 1970.0 |
| Zettlr | 3/3 | 1739.7 | 2956.8 | 1464.9 | 935.8 | 976.3 | 1427.5 | 4350.0 |
| VS Code | 3/3 | 183.5 | 2564.2 | 218.1 | 2075.2 | 2141.3 | 3037.3 | 6550.0 |
| ReText | 3/3 | 193.4 | 2255.3 | 9.8 | 275.7 | 275.7 | 375.2 | 1970.0 |
| Marker | 3/3 | 4660.0 | 5459.3 | 26.5 | 489.9 | 490.0 | 710.1 | 5740.0 |

### 2 MiB

| 编辑器 / Editor | 完整次数 / Completed | 首个窗口 ms / Window (ms) | 启动至预览 ms / Preview (ms) | 跳至文末 ms / Jump (ms) | 首屏 PSS MiB / Initial PSS (MiB) | 文末 PSS MiB / End PSS (MiB) | 首屏 RSS MiB / Initial RSS (MiB) | 启动 CPU ms / Startup CPU (ms) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Fastmark** | **3/3** | **91.7** | **737.2** | **10.2** | **141.6** | **141.6** | **198.6** | **710.0** |
| ghostwriter | 3/3 | 687.3 | 20656.7 | 50.6 | 1785.2 | 1788.7 | 2053.1 | 21920.0 |
| Apostrophe | 0/3 | 483.6 | — | — | — | — | — | — |
| Typora | 0/3 | 255.1 | — | — | — | — | — | — |
| MarkText | 0/3 | 670.0 | — | — | — | — | — | — |
| Obsidian | 0/3 | 270.2 | 1323.5 | — | 982.7 | — | 1334.1 | 3120.0 |
| Zettlr | 2/3 | 1775.0 (2) | 4927.7 (2) | 15689.8 (2) | 1348.9 (2) | 1992.3 (2) | 1846.7 (2) | 6690.0 (2) |
| VS Code | 3/3 | 183.6 | 4792.1 | 514.9 | 3426.3 | 3420.7 | 4388.9 | 10550.0 |
| ReText | 3/3 | 188.1 | 7186.0 | 9.8 | 669.3 | 669.3 | 768.7 | 7210.0 |
| Marker | 0/3 | — | — | — | — | — | — | — |

[Full preview results](benchmarks/render-linux/report.md) · [Preview samples](benchmarks/render-linux/samples.jsonl) · [Full editing results](benchmarks/editors-linux/report.md) · [Editing samples](benchmarks/editors-linux/samples.jsonl)

## Contributing

Report issues on GitHub. For preview discrepancies, include a minimal Markdown example, the Fastmark version (`fastmark --version`), and the expected output. Run the unit tests before opening a pull request. For interface changes, also run the graphical regression test.

## Acknowledgments

Thank you to [@MuBai-He](https://github.com/MuBai-He) for adding a Make-based build and app installer for macOS and improving the toolbar and split-pane editor layout on macOS and Linux. See [#1](https://github.com/itachi114514/fastmark/pull/1) and [#3](https://github.com/itachi114514/fastmark/pull/3).

## License

Fastmark’s code is distributed under the [MIT License](../LICENSE). The bundled math fonts use the [SIL Open Font License 1.1](../assets/math/OFL.txt).
