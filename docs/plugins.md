# Fastmark 插件开发与安装

一个插件占用一个目录。目录名就是插件 ID，使用 1 到 80 个小写英文字母、数字、点、连字符或下划线，以字母或数字开头。每个目录包含一份 UTF-8 编码的 `plugin.json`，上限为 64 KiB。Fastmark 按 ID 保存启用状态，因此升级时请保留目录名。

Linux 默认插件目录为 `~/.local/share/fastmark/plugins/`。设置了 `XDG_DATA_HOME` 时，目录为 `$XDG_DATA_HOME/fastmark/plugins/`。旧版 `Fastmark/fastmark/plugins/` 中的插件仍可使用。两个目录中有相同 ID 时优先使用新目录中的版本。

## 试用 Paper

1. 打开“插件 → 管理插件… → 官方插件…”，选择 **Paper** 并点击“安装”。从仓库的 `target/release` 或 `target/debug` 启动时，列表默认读取当前检出版本；发行版默认读取 GitHub 上 `itachi114514/fastmark` 的 `main` 分支。也可以用“本地仓库…”选择检出的仓库离线安装。
2. 已有插件文件夹时，直接将整个 [paper](../plugins/paper) 文件夹拖入管理窗口。可以一次拖入多个插件，安装结果会逐项显示。安装器复制整个目录，遇到同名安装会保留已有文件。原生插件需要拖入编译后的目录，其中应包含 `plugin.json` 和本平台的动态库。
3. 在管理窗口勾选 **Paper** 并确认。切换到双栏视图可以看到上下排列的编辑区和预览区。安装立即写入磁盘，勾选或取消勾选在确认后生效。
4. 取消勾选并确认可立即停用。要卸载，停用后删除该目录。Qt 可将已加载的原生库保留在内存中直到进程退出。升级原生库时请先退出 Fastmark，替换插件文件，再重新启动。

启动时只读取已启用插件。管理窗口会列出已安装的插件和加载错误。原生插件在应用进程内以当前用户权限执行，可以访问文档、文件和其他程序。如果插件使应用无法正常启动，运行 `fastmark --no-plugins`，在管理窗口取消勾选该插件后正常重启。

## 编写资源包

最小的配色插件只需要以下文件。

```json
{
  "api": 1,
  "name": "Ocean",
  "palette": {
    "Base": "#102531",
    "AlternateBase": "#172e3b",
    "Text": "#e0edf2",
    "Link": "#87d9f6"
  }
}
```

| 字段 | 用途 |
| --- | --- |
| `api`、`name` | 必填。接口版本为数字 `1`，名称用于管理窗口。 |
| `palette` | 将 Qt 的颜色角色映射到颜色值。预览背景使用 `Base`，源码区背景使用 `AlternateBase`。 |
| `fonts` | 随包字体文件名的数组，例如 `["ExampleSerif.ttf"]`。启用时注册，停用时释放。 |
| `sourceFont`、`previewFont` | 源码和预览使用的字体家族名称，可引用系统字体或随包字体。 |
| `split` | `horizontal` 为左右分栏，`vertical` 为上下分栏。 |
| `translation` | Qt Linguist 编译的 `.qm` 文件名。可以参考 [Fastmark 的翻译源文件](../native/fastmark_zh_CN.ts)。勾选语言包便会覆盖对应界面文案，缺少的条目继续使用设置中的语言。命令行帮助和 Rust 文件错误使用内置语言。 |
| `library` | 可选 Qt 原生插件文件名，包含本平台的扩展名。 |

清单引用的文件都放在 `plugin.json` 同级目录。多个插件设置同一个选项时，按 ID 的字典序排列，排在后面的设置优先。停用后会重新应用其余插件的设置。

## 开发原生插件

[Markdown Tools](../examples/plugins/markdown-tools) 是一个完整示例。它增加两个菜单命令，通过剪贴板的 `text/markdown` 与其他应用交换文档，也能将以 `!! ` 开头的段落渲染成提示。可以在仓库根目录独立构建并暂存该插件。

```sh
cmake -S examples/plugins/markdown-tools -B target/examples/markdown-tools-build -DCMAKE_BUILD_TYPE=Release
cmake --build target/examples/markdown-tools-build --config Release
cmake --install target/examples/markdown-tools-build --config Release --prefix target/plugin-packages
```

将生成的 `target/plugin-packages/markdown-tools` 文件夹拖入管理窗口，勾选并确认启用。在文档中输入 `!! 这是一条提示`，即可看到自定义预览。插件菜单里的 **Copy Document as Markdown** 会导出当前文档，**Insert Markdown from Clipboard** 会在光标或选区处插入内容，可以撤销。

插件只依赖[公开头文件 fastmarkplugin.h](../native/fastmarkplugin.h) 和自己使用的 Qt 模块。将示例移出仓库后可通过 `-DFASTMARK_SDK=/path/to/headers` 指定头文件目录。原生模块需匹配宿主平台、CPU 架构和 Qt/C++ 二进制环境，Windows 版本使用与宿主一致的 MSYS2 UCRT64 工具链。请为每个目标平台分别构建和分发。仅含资源的插件可共享同一份目录。

| 扩展点 | 用法 |
| --- | --- |
| 激活和释放 | 工厂实现 `FastmarkPlugin`，声明 `Q_PLUGIN_METADATA(IID FastmarkPlugin_iid)` 和 `Q_INTERFACES(FastmarkPlugin)`。`activate` 接收窗口上下文，返回该窗口专属的 `FastmarkExtension`。宿主在停用或关闭时销毁它。让会话拥有新增的动作和对象，在析构时停止任务、断开连接、撤销对宿主的修改。 |
| 编辑与布局 | 通过 `source` 使用 Qt 编辑器、选区、撤销及文本变化信号。通过 `window` 添加停靠面板、工具栏，或通过 `menu` 添加命令。可通过 `packageDirectory` 找到插件资源。需要读取完整文档时使用 `documentText()`，它保留不换行空格。 |
| 自定义语法 | `rendersBlocks()` 返回 true，然后实现 `acceptsBlock` 和 `renderBlock`。宿主传入一个 CommonMark 顶层块的原始 Markdown，包括围栏标记。第一个接受该块的渲染器用 `QTextCursor` 输出文字、表格或图片，优先级同插件设置。未匹配的块继续由内置渲染器处理。该接口的输入边界由 CommonMark 解析器决定。 |
| 第三方读写 | 通过 `documentPath()` 和 `documentText()` 获取当前文件信息，调用第三方 SDK、Qt 文件接口或进程完成导入导出。通过 `openDocument()` 或 `saveDocument()` 可复用 Fastmark 的文件处理流程。 |

渲染回调在 GUI 线程按需调用，未改变的块可以重用布局。保持 `acceptsBlock` 快速，避免在绘制回调中同步访问外部服务。外部数据发生变化时，可在 GUI 线程调用 `refreshPreview()` 请求重新排版。复制跨块选区时，`textOnly` 可能为 true，此时渲染器应输出相应的可读文本。仅当有插件注册块渲染器时，解析结果才会额外保留原始文档及块范围。
