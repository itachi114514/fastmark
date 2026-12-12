# Fastmark

**简体中文** · [English](docs/README.en.md)

Fastmark 是适用于 Linux、macOS 和 Windows 的轻量高性能 Markdown 编辑器和阅读器，由 Rust 编写。Fastmark 的启动速度，滚动加载速度，内存占用与对大型文档的支持均大幅领先其它 11 款主流参测应用。

Fastmark 支持各种复杂公式，如行内公式和独立公式，支持嵌套分式、矩阵和多行等式对齐，也支持表格、任务列表、脚注和删除线等常用 Markdown 扩展语法。

## 编辑与预览

- **双栏同步滚动**。在源码区或预览区滚动，另一侧会跟随到对应段落。专注写作时可切换到单栏编辑，校对排版时可切换到整页预览。
- **Markdown 排版**。支持 CommonMark、表格、任务列表、删除线、脚注和围栏代码块。图片路径相对于文档目录解析，HTTP(S) 链接由默认浏览器打开，原始 HTML 按文本显示。
- **数学公式**。用 `$x^2$` 写行内公式，用 `$$…$$` 写独立公式。可用[公式排版对照](examples/公式排版对照.md)检查文档中常用的写法。
- **文件保存**。以原子替换方式保存文档，保留 UTF-8 BOM、LF 或 CRLF 以及文末换行状态。保存前若发现文件已被其他程序修改，会提示另存。

## 插件

打开“插件 → 管理插件…”。在“官方插件”页安装插件，或在“已安装”页点击“从文件夹安装…”，也可以直接拖入文件夹。选中已安装的插件即可启用、停用或卸载。可以先试用 [Paper 或 Midnight](plugins/)。

主题、字体、语言包和分栏方向可以用 JSON 配置。需要新语法、自定义面板或与第三方应用交换数据时，可以独立构建原生插件。插件默认关闭，示例独立于主程序分发。详见[插件开发与安装指南](docs/plugins.md)。

## 在 Arch Linux 上安装

在 x86_64 Arch Linux 上，可使用 yay 安装 [AUR 软件包 fastmark](https://aur.archlinux.org/packages/fastmark)。

```sh
yay -S fastmark
```

安装后可从应用菜单启动 **Fastmark**，也可在 Dolphin 的“打开方式”中选择它。

## 在 Windows 上从源码构建

在 64 位 Windows 上安装 [MSYS2](https://www.msys2.org/)，打开 **MSYS2 UCRT64** 终端并用 `pacman -Syu` 更新。如果提示重启终端，重新打开 UCRT64 并再次更新。进入仓库根目录后运行：

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{rust,gcc,cmake,ninja,qt6-tools,qt6-svg,qt6-translations,kxmlgui,syntax-highlighting,jkqtplotter}
cargo build --release --locked
./target/release/fastmark.exe "examples/示例.md"
```

运行 `cargo test --release --locked -- --include-ignored` 可执行单元测试和编辑器图形回归测试。若要从资源管理器启动，运行 `install -m755 target/release/fastmark.exe /ucrt64/bin/fastmark.exe`，然后为该文件创建快捷方式。运行时使用同一套 UCRT64 环境中的 DLL 和 Qt 插件。

## 在 macOS 上从源码安装

安装 Xcode 命令行工具和 Homebrew 后，在仓库根目录运行：

```sh
brew install cmake ninja rust qtbase qtsvg qttools qttranslations extra-cmake-modules gettext xz
make
make install
open -a /Applications/Fastmark.app
```

已有 Rust stable（1.89 或更新版本）时，可以省略 Homebrew 命令中的 `rust`。首次 `make` 会下载并编译所需的 KDE Frameworks 6 和 JKQTMathText，在 `dist/macos/Fastmark.app` 生成可从 Finder 启动的应用。`make install` 默认安装到 `/Applications`，也可用 `make install APP_DIR="$HOME/Applications"` 安装给当前用户。更新 Homebrew 的 Qt 后，可用 `make clean` 清除旧构建再重新安装。

运行 `make test` 执行单元测试。在 macOS 上可使用 Qt 的离屏后端运行编辑器回归测试：

```sh
QT_QPA_PLATFORM=offscreen make test TEST_ARGS='edit_scroll_and_preview -- --ignored --nocapture'
```

## 使用

界面语言默认跟随系统，系统语言不受支持时使用英语。打开“设置 → 配置 Fastmark…”（macOS 上为“Fastmark → 设置…”），在“常规”中选择“跟随系统”、English 或简体中文。确认后立即生效，下次启动和 `--help` 也会使用所选语言。在“跟随系统”模式下，可用 `LANGUAGE=en fastmark` 或 `LANGUAGE=zh_CN fastmark` 临时切换。

运行 `fastmark` 新建空白文档，或用 `fastmark 文件.md` 打开已有文件。也可以直接将本地文件拖入窗口。打开已有文件时默认显示整页预览，按 `Ctrl+2` 可切换到双栏编辑。在源码目录运行 `fastmark examples/示例.md` 即可试用示例。

| 快捷键 | 操作 |
| --- | --- |
| `Ctrl+1` / `Ctrl+2` / `Ctrl+3` | 切换到编辑 / 双栏 / 预览 |
| `Ctrl+N` / `Ctrl+O` | 新建 / 打开 |
| `Ctrl+S` / `Ctrl+Shift+S` | 保存 / 另存为 |

双栏同步滚动默认开启，可在“视图”菜单切换。

## 在 Linux 上从源码构建与测试

需要 Rust stable（1.89 或更新版本）、Cargo、CMake 3.20 或更新版本、C++20 编译器，以及 Qt 6.5 或更新版本（Widgets、Concurrent、Network、LinguistTools，Arch 上由 `qt6-tools` 提供翻译工具，`qt6-translations` 提供标准控件译文）、KDE Frameworks 6（XmlGui、SyntaxHighlighting）和 JKQTMathText 6 的开发文件。在仓库根目录运行以下命令，Cargo 会调用 CMake 构建原生界面。

```sh
cargo build --release --locked
cargo test --release --locked
./target/release/fastmark examples/示例.md
```

图形回归测试需要 Linux 图形会话，会打开测试窗口，检查公式排版、滚动、视图切换及文件保存。

```sh
cargo test --release --locked edit_scroll_and_preview -- --ignored --nocapture
```

Rust 的文件读写与 Markdown 解析位于 [src/](src/)，Qt/KDE 编辑器与预览位于 [native/](native/)。原生预览与早期 WebEngine 版本的测试环境、数据和复现步骤见[预览性能报告](docs/benchmarks/native-preview.md)。

## 性能

在 4 KiB、64 KiB、512 KiB 和 2 MiB 四档文档中，Fastmark 启动至首屏预览的中位耗时比表中各档第二名分别缩短了 67.1%、71.2%、68.2%、44.3%。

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

[完整预览横评](docs/benchmarks/render-linux/report.md) · [逐轮预览数据](docs/benchmarks/render-linux/samples.jsonl) · [完整编辑横评](docs/benchmarks/editors-linux/report.md) · [逐轮编辑数据](docs/benchmarks/editors-linux/samples.jsonl)

## 参与贡献

欢迎通过 GitHub Issues 报告问题。涉及预览差异时，请附上能复现问题的最小 Markdown 示例、Fastmark 版本（`fastmark --version`）和预期显示效果。提交 Pull Request 前请运行单元测试，涉及界面交互的修改也请运行图形回归测试。

## 致谢

感谢 [@MuBai-He](https://github.com/MuBai-He) 为 macOS 添加基于 Make 的构建与应用安装支持，并改进 macOS 和 Linux 上的工具栏与双栏编辑布局。相关贡献见 [#1](https://github.com/itachi114514/fastmark/pull/1) 和 [#3](https://github.com/itachi114514/fastmark/pull/3)。

## 许可证

Fastmark 的项目代码采用 [MIT 许可证](LICENSE)。随程序分发的数学字体采用 [SIL Open Font License 1.1](assets/math/OFL.txt)。
