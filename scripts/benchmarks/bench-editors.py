#!/usr/bin/env python3
"""Benchmark Linux Markdown editors on a private Xvfb display."""

import argparse
import hashlib
import json
import math
import os
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from contextlib import nullcontext
from datetime import datetime, timezone
from pathlib import Path

import bench_render as render
import numpy as np
import PIL
import psutil
from bench_desktop import (
    display_image,
    isolated_env,
    keys,
    snapshot,
    stop_group,
    wait,
    write_json,
)
from bench_x11 import Screen

ROOT = Path(__file__).resolve().parents[2]
APPS = {
    "fastmark": [str(ROOT / "target/release/fastmark"), "{file}"],
    "ghostwriter": ["ghostwriter", "{file}"],
    "apostrophe": ["apostrophe", "{file}"],
    "typora": ["typora", "{file}"],
    "marktext": ["marktext", "{file}"],
    "obsidian": ["obsidian", "obsidian://open?vault=bench-vault&file=sample"],
    "zettlr": ["zettlr", "{file}"],
    "code": [
        "code",
        "--wait",
        "--skip-welcome",
        "--skip-release-notes",
        "--disable-extensions",
        "--user-data-dir",
        "{profile}",
        "{file}",
    ],
    "retext": ["retext", "{file}"],
    "kate": ["kate", "--new", "{file}"],
    "marker": ["marker", "{file}"],
}
NAMES = {
    "fastmark": "Fastmark",
    "ghostwriter": "ghostwriter",
    "apostrophe": "Apostrophe",
    "typora": "Typora",
    "marktext": "MarkText",
    "obsidian": "Obsidian",
    "zettlr": "Zettlr",
    "code": "VS Code",
    "retext": "ReText",
    "kate": "Kate",
    "marker": "Marker",
}
CASES = {
    "short": "短文 / Short document",
    "math": "1,000 个公式 / 1,000 formulas",
    "long": "6.6 万行长文 / 66k lines",
}
# A unique sequence of printable blocks. The first line is ordinary editable text.
WIDTHS = [2, 4, 1, 3, 2, 5]
MARK = " ".join("█" * n for n in WIDTHS)
FIXTURES = {
    "short": (ROOT / "examples/示例.md").read_text() * 4,
    "math": "".join(f"第 {i} 段，积分 $\\int_0^{{{i}}} x^2\\,dx$。\n\n" for i in range(1, 1001)),
    "long": (ROOT / "examples/长文综合测试.md").read_text(),
}
FIELDS = {
    "open_ms": "启动 ms / Open (ms)",
    "edit_ms": "按键 ms / Edit (ms)",
    "scroll_ms": "滚动 ms / Scroll (ms)",
    "save_ms": "保存 ms / Save (ms)",
    "open_cpu_ms": "启动 CPU ms / Startup CPU (ms)",
    "idle_cpu_pct": "首屏后 CPU % / CPU after first paint (%)",
    "pss_mib": "PSS MiB",
    "rss_mib": "RSS MiB",
    "processes": "进程数 / Processes",
}


def fixture(name):
    return (MARK + "\n\n" + FIXTURES[name]).encode()


def find_marker(image):
    # Compare run lengths relative to a single block, allowing font rasterization rounding.
    binary = np.asarray(image.convert("L"))[::4] > 128
    for i, line in enumerate(binary):
        edges = np.flatnonzero(line[1:] != line[:-1]) + 1
        if len(edges) < 12:
            continue
        spans = np.diff(edges)
        for j in np.flatnonzero((spans >= 6) & (spans <= 28)):
            if j < 4 or j + 6 >= len(spans):
                continue
            widths = spans[j - 4 : j + 7 : 2]
            unit = sum(widths) / sum(WIDTHS)
            if max(abs(widths - np.multiply(WIDTHS, unit))) > max(2, unit * 0.22):
                continue
            gaps = spans[j - 3 : j + 6 : 2]
            if min(gaps) < 2 or max(gaps) > unit * 2 or max(gaps) - min(gaps) > 3:
                continue
            return int(edges[j - 4]), i * 4, int(edges[j + 7]), round(unit)
    return None


def setup_app(app, home, vault, version):
    if app == "zettlr":
        release = re.search(r"\d+\.\d+\.\d+", version)
        if release:
            write_json(home / ".config/Zettlr/config.json", {"version": release.group()})
    if app == "obsidian":
        write_json(
            home / ".config/obsidian/obsidian.json",
            {"vaults": {"123456789abcdef0": {"path": str(vault), "ts": 1, "open": True}}},
        )
        write_json(vault / ".obsidian/app.json", {"defaultViewMode": "source"})
    if app == "code":
        write_json(
            home / "profile/User/settings.json",
            {
                "workbench.startupEditor": "none",
                "telemetry.telemetryLevel": "off",
                "workbench.welcome.enabled": False,
                "onboarding.enabled": False,
                "workbench.enableExperiments": False,
                "update.mode": "none",
                "security.workspace.trust.enabled": False,
                "editor.minimap.enabled": False,
            },
        )


def sample(screen, app, config, case, output, timeout, row, preview):
    with tempfile.TemporaryDirectory() as temp:
        home = Path(temp)
        env = isolated_env(home)
        env["DBUS_SESSION_BUS_ADDRESS"] = os.environ["DBUS_SESSION_BUS_ADDRESS"]
        env.update(config.get("env", {}))
        vault = home / "bench-vault"
        vault.mkdir()
        doc = vault / "sample.md"
        doc.write_bytes(render.fixture(case) if preview else fixture(case))
        setup_app(app, home, vault, config["version"])
        command = [s.format(file=doc, vault=vault, profile=home / "profile") for s in config["command"]]
        if preview:
            render.prepare(app, home, vault, command, env)
            # i3 processes the previous client's unmap asynchronously, outside the timed run.
            until = time.monotonic() + 2
            while screen.root_has_items("_NET_CLIENT_LIST"):
                if time.monotonic() >= until:
                    raise RuntimeError("previous application window still mapped")
                time.sleep(0.01)
        with (output / "app.log").open("w") as log:
            start = time.perf_counter()
            proc = subprocess.Popen(
                command,
                cwd=vault if preview else home,
                env=env,
                stdout=log,
                stderr=log,
                start_new_session=True,
            )
            try:
                if preview:
                    return render.observe(screen, proc, start, app, output, timeout, row)
                opening_marker = wait(lambda: find_marker(display_image()), proc, timeout, "document marker")
                row["open_ms"] = (time.perf_counter() - start) * 1000
                row["open_cpu_ms"] = 1000 * sum(snapshot(proc.pid)[0].values())
                time.sleep(1.2)
                cpu0 = snapshot(proc.pid)[0]
                idle_start = time.perf_counter()
                time.sleep(2)
                cpu1, pss, rss = snapshot(proc.pid, memory=True)
                row.update(
                    idle_cpu_pct=100
                    * sum(max(0, t - cpu0.get(pid, 0)) for pid, t in cpu1.items())
                    / (time.perf_counter() - idle_start),
                    pss_mib=pss,
                    rss_mib=rss,
                    processes=len(cpu1),
                )

                if app == "fastmark":
                    screen.focus_window_at(*opening_marker[:2])
                    keys(screen, "Control_L", "2")

                # Target the editable pane for input.
                def editor_marker():
                    frame = display_image()
                    if app == "fastmark":
                        if not find_marker(frame.crop((535, 0, frame.width, frame.height))):
                            return None
                        frame = frame.crop((0, 0, 535, frame.height))
                    return find_marker(frame)

                x, y, _, unit = wait(editor_marker, proc, timeout, "editor marker")
                screen.click(x + unit, y)
                keys(screen, "Control_L", "Home")
                keys(screen, "End")
                time.sleep(0.25)
                match = editor_marker()
                if not match:
                    raise RuntimeError("marker lost after focus")
                x, y, end, unit = match
                # Deleting the last block must flip its interior to background.
                # Use a second pixel inside the preceding block to reject line motion.
                fg_x, target_x = end - unit - unit // 2, end - max(2, unit // 2)

                def pixels():
                    frame = display_image().convert("L")
                    return frame.getpixel((fg_x, y)), frame.getpixel((target_x, y))

                fg, target = pixels()
                if abs(fg - target) > 40:
                    raise RuntimeError("unstable marker before edit")
                start = time.perf_counter()
                keys(screen, "BackSpace")

                def changed():
                    first, last = pixels()
                    return abs(first - fg) < 40 and abs(last - target) > 90

                wait(changed, proc, timeout, "visible deletion")
                edit_ms = (time.perf_counter() - start) * 1000
                expected = (MARK[:-1] + "\n").encode()

                def saved():
                    with doc.open("rb") as f:
                        return f.readline() == expected

                already_saved = saved()
                start = time.perf_counter()
                keys(screen, "Control_L", "s")
                wait(saved, proc, timeout, "saved first line")
                row["edit_ms"] = edit_ms
                if not already_saved:
                    row["save_ms"] = (time.perf_counter() - start) * 1000
                else:
                    row["autosaved"] = True
                time.sleep(0.25)
                # Wheel over the first line and wait until its solid prefix leaves this row.
                base = np.asarray(display_image().convert("L"))[y, x : end - unit].astype(int)
                start = time.perf_counter()
                screen.click(x + unit, y, 5)

                def moved():
                    line = np.asarray(display_image().convert("L"))[y, x : end - unit]
                    return np.count_nonzero(abs(line - base) > 70) > unit * 2

                wait(moved, proc, timeout, "wheel movement")
                row["scroll_ms"] = (time.perf_counter() - start) * 1000
            except Exception:
                display_image().save(output / "failure.png")
                raise
            finally:
                stop_group(proc)


def version(app):
    if app == "fastmark":
        cmd = ["git", "-C", str(ROOT), "rev-parse", "--short=12", "HEAD"]
    elif shutil.which("pacman"):
        cmd = ["pacman", "-Q", app]
    else:
        return "unknown"
    p = subprocess.run(cmd, capture_output=True, text=True, check=False)
    return p.stdout.strip() or "unknown"


def machine_details():
    governor = Path("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor")
    return {
        "cpu_affinity": sorted(os.sched_getaffinity(0)),
        "cpu0_governor": governor.read_text().strip() if governor.exists() else None,
        "pillow": PIL.__version__,
        "numpy": np.__version__,
        "psutil": psutil.__version__,
        "display": "Xvfb 1280x800x24",
        "idle_delay_s": 1.2,
        "cpu_interval_s": 2,
    }


def metadata(configs, args):
    make_fixture = render.fixture if args.mode == "preview" else fixture
    cpu = next(
        (
            line.split(":", 1)[1].strip()
            for line in Path("/proc/cpuinfo").read_text().splitlines()
            if line.startswith("model name")
        ),
        platform.machine(),
    )
    return dict(
        **machine_details(),
        mode=args.mode,
        utc=datetime.now(timezone.utc).isoformat(),
        kernel=platform.release(),
        cpu=cpu,
        os=platform.freedesktop_os_release().get("PRETTY_NAME"),
        ram_gib=round(psutil.virtual_memory().total / 2**30, 2),
        python=platform.python_version(),
        runs=args.runs,
        timeout=args.timeout,
        editors=configs,
        fixtures={
            k: {"bytes": len(make_fixture(k)), "sha256": hashlib.sha256(make_fixture(k)).hexdigest()}
            for k in args.fixtures
        },
    )


def comparison(meta, rows, baseline, fields, cases):
    old_meta = json.loads((baseline / "environment.json").read_text())
    old_markers = old_meta.get("marker_sha256")
    if old_markers and meta.get("marker_sha256") != old_markers:
        return [
            "",
            "文首或文末标记图片有变，已跳过基线比较。 / Preview marker images differ between runs.",
        ]
    old_rows = [json.loads(line) for line in (baseline / "samples.jsonl").read_text().splitlines()]
    lines = [
        "",
        "## 相对历史基线的变化 / Changes from baseline",
        "",
        (
            f"基线日期为 {old_meta['utc'][:10]}。每格为本次中位数减去基线中位数，单位见列头。"
            "仅对输入 SHA-256 一致且双方都取得数据的指标计算差值。"
        ),
        "",
        (
            f"Baseline dated {old_meta['utc'][:10]}. Each cell shows the current median minus the baseline median "
            "in the units shown. Both runs must have data and matching input hashes."
        ),
        "",
        "| 编辑器 / Editor | 文档 / Document | " + " | ".join(fields.values()) + " |",
        "|---|---|" + "---:|" * len(fields),
    ]
    for case, info in meta["fixtures"].items():
        if old_meta["fixtures"].get(case, {}).get("sha256") != info["sha256"]:
            continue
        for app in meta["editors"]:
            if app not in old_meta["editors"]:
                continue
            cells = []
            for key in fields:
                groups = [
                    [
                        r[key]
                        for r in sample_rows
                        if r["editor"] == app and r["fixture"] == case and key in r
                    ]
                    for sample_rows in (rows, old_rows)
                ]
                if all(groups):
                    now, old = map(statistics.median, groups)
                    cells.append(f"{now - old:+.1f}")
                else:
                    cells.append("—")
            lines.append(f"| {NAMES[app]} | {cases[case]} | " + " | ".join(cells) + " |")
    return lines


def report(out, meta, rows, baseline=None):
    preview = meta.get("mode") == "preview"
    fields = render.FIELDS if preview else FIELDS
    cases = render.CASES if preview else CASES
    guide_name = "markdown-preview.md" if preview else "editor-benchmark.md"
    guide = os.path.relpath(ROOT / "docs/benchmarks" / guide_name, out)
    english_guide = os.path.relpath(ROOT / "docs/benchmarks" / guide_name.replace(".md", ".en.md"), out)
    lines = [
        "# Markdown 预览性能实测 / Rendered preview benchmark"
        if preview
        else "# 编辑器默认视图性能实测 / Default editor views",
        "",
        f"{meta['utc'][:10]} · {meta['os']} · Linux {meta['kernel']} · {meta['cpu']} · {meta['ram_gib']} GiB RAM。",
        "",
        (
            f"共记录 {len(rows)} 轮，其中 {sum(r['status'] == 'ok' for r in rows)} 次完成全部操作。"
            f"每个组合计划运行 {meta['runs']} 次。表中为各指标有效样本的中位数。完整次数表示从启动到滚动全部通过的轮数，逐项缺测见表后记录。"
        ),
        "",
        (
            f"{sum(r['status'] == 'ok' for r in rows)} of {len(rows)} runs completed all steps. "
            f"Each combination was scheduled for {meta['runs']} runs. Values are medians of available samples. "
            "See missing measurements below the tables."
        ),
        "",
        f"编辑器版本见 [environment.json](environment.json)，每轮结果见 [samples.jsonl](samples.jsonl)。测量定义和复现步骤见[基准说明]({guide})。",
        "",
        (
            f"See [versions](environment.json), [raw samples](samples.jsonl), and the "
            f"[measurement protocol]({english_guide})."
        ),
    ]
    if preview:
        lines += [
            "",
            (
                f"仅当预览显示首尾对应的双色 PNG 时确认相应阶段。单阶段超时 {meta['timeout']:g} 秒。"
                "首屏 PSS 在首屏出现 2 秒后采样，文末 PSS 在文末出现 1 秒后采样。"
            ),
        ]
    else:
        lines += ["", "此组记录应用默认视图中的文件编辑成本。Kate 和 VS Code 的数据来自源码视图。"]
    if preview and "small" in meta["fixtures"]:
        admitted = {
            row["editor"] for row in rows if row["fixture"] == "small" and row["status"] == "ok"
        }
        lines += [
            "",
            (
                f"小档首尾均已验证 / Editors with verified small-file endpoints: "
                f"{len(admitted)}/{len(meta['editors'])}."
            ),
        ]
    for case, info in meta["fixtures"].items():
        lines += [
            "",
            f"## {cases[case]}（{info['bytes']:,} bytes / 字节）",
            "",
        ]
        if preview:
            trials = [r for r in rows if r["fixture"] == case]
            completed = sum(r["status"] == "ok" for r in trials)
            lines += [
                f"已显示首尾的轮数 / Trials showing both endpoints: **{completed}/{len(trials)}**.",
                "",
            ]
        lines += [
            "| 编辑器 / Editor | 完整次数 / Completed | " + " | ".join(fields.values()) + " |",
            "|---|---:|" + "---:|" * len(fields),
        ]
        for app in meta["editors"]:
            group = [r for r in rows if r["editor"] == app and r["fixture"] == case]
            values = []
            for key in fields:
                data = [r[key] for r in group if key in r]
                fmt = "g" if key == "processes" else ".1f"
                value = format(statistics.median(data), fmt) if data else "—"
                if data and len(data) < meta["runs"]:
                    value += f" ({len(data)})"
                values.append(value)
            lines.append(
                f"| {NAMES[app]} | {sum(r['status'] == 'ok' for r in group)}/{meta['runs']} | "
                + " | ".join(values)
                + " |"
            )
    issues = sorted(
        {
            (
                r["editor"],
                r["fixture"],
                r.get("error", "先于保存快捷键自动落盘 / Autosaved before Ctrl+S"),
            )
            for r in rows
            if r["status"] != "ok" or r.get("autosaved")
        }
    )
    if issues:
        lines += ["", "## 缺测记录 / Missing measurements", ""]
        lines += [f"- {app} / {case} — {err}" for app, case, err in issues]
    if baseline:
        lines += comparison(meta, rows, baseline, fields, cases)
    (out / "report.md").write_text("\n".join(lines) + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--mode",
        choices=("preview", "editor"),
        help="defaults to preview, or to the mode of an explicit baseline",
    )
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--timeout", type=float)
    parser.add_argument("--editors", nargs="+", choices=APPS, default=list(APPS))
    parser.add_argument("--fixtures", nargs="+")
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument("--config", type=Path, help="JSON command, env and version overrides by editor")
    parser.add_argument(
        "--baseline", type=Path, help="compare medians with an earlier output directory"
    )
    parser.add_argument("--worker", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    baseline_mode = None
    if args.baseline:
        if not all((args.baseline / name).is_file() for name in ("samples.jsonl", "environment.json")):
            parser.error("--baseline must contain samples.jsonl and environment.json")
        baseline_mode = json.loads((args.baseline / "environment.json").read_text()).get(
            "mode", "editor"
        )
    legacy_selection = args.fixtures and all(case in FIXTURES for case in args.fixtures)
    args.mode = args.mode or baseline_mode or ("editor" if legacy_selection else "preview")
    if baseline_mode and args.mode != baseline_mode:
        parser.error("baseline and current run must use the same --mode")
    preview = args.mode == "preview"
    available = render.SIZES if preview else FIXTURES
    args.fixtures = args.fixtures or list(available)
    if any(case not in available for case in args.fixtures):
        parser.error("available fixtures: " + ", ".join(available))
    if args.timeout is None:
        args.timeout = 30 if preview else 60
    if args.runs < 1 or not math.isfinite(args.timeout) or args.timeout <= 0:
        parser.error("runs and timeout must be positive")
    if len(set(args.editors)) != len(args.editors) or len(set(args.fixtures)) != len(args.fixtures):
        parser.error("each editor and fixture may be selected once")
    if not args.worker:
        if "fastmark" in args.editors and not (
            args.config and "fastmark" in json.loads(args.config.read_text())
        ):
            subprocess.run(["cargo", "build", "--release", "--locked"], cwd=ROOT, check=True)
        # A desktop portal may briefly retain its FUSE mount after D-Bus exits.
        with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as temp:
            env = isolated_env(Path(temp))
            return subprocess.call(
                [
                    "dbus-run-session",
                    "--",
                    "xvfb-run",
                    "-a",
                    "-s",
                    "-screen 0 1280x800x24 -nolisten tcp",
                    sys.executable,
                    __file__,
                    "--worker",
                    *sys.argv[1:],
                ],
                env=env,
            )
    out = args.output or ROOT / "dist/benchmarks" / (
        "editor-bench-" + datetime.now(timezone.utc).strftime("%Y%m%d-%H%M%S")
    )
    out.mkdir(parents=True, exist_ok=False)
    overrides = json.loads(args.config.read_text()) if args.config else {}
    configs = {
        a: {"command": APPS[a], "version": version(a), **overrides.get(a, {})} for a in args.editors
    }
    for config in configs.values():
        config["command"] = [arg.replace("{repo}", str(ROOT)) for arg in config["command"]]
        config["env"] = {k: v.replace("{repo}", str(ROOT)) for k, v in config.get("env", {}).items()}
    fastmark = configs.get("fastmark", {}).get("command", [None])[0]
    if fastmark and Path(fastmark).is_file():
        configs["fastmark"]["binary_bytes"] = Path(fastmark).stat().st_size
        configs["fastmark"]["binary_sha256"] = hashlib.sha256(Path(fastmark).read_bytes()).hexdigest()
    meta = metadata(configs, args)
    if preview:
        fixture_dir = out / "fixtures"
        render.export_fixtures(fixture_dir, args.fixtures)
        meta["marker_sha256"] = {
            name: hashlib.sha256((fixture_dir / name).read_bytes()).hexdigest()
            for name in ("top.png", "bottom.png")
        }
        meta.pop("idle_delay_s")
        meta.pop("cpu_interval_s")
        meta.update(window_manager="i3, borderless", first_page_settle_s=2, last_page_settle_s=1)
    write_json(out / "environment.json", meta)
    rows = []
    screen = Screen()
    with render.tiled_display(ROOT, screen) if preview else nullcontext():
        for run in range(args.runs):
            for case in args.fixtures:
                apps = args.editors[run % len(configs) :] + args.editors[: run % len(configs)]
                for app in apps:
                    row = {"editor": app, "fixture": case, "run": run + 1, "status": "ok"}
                    config = configs[app]
                    if not shutil.which(config["command"][0]):
                        row.update(
                            status="unavailable", error="未找到可执行文件 / Executable not found"
                        )
                    else:
                        folder = out / f"{run + 1}-{case}-{app}"
                        folder.mkdir()
                        try:
                            sample(screen, app, config, case, folder, args.timeout, row, preview)
                        except (OSError, RuntimeError, psutil.Error) as err:
                            row.update(status="failed", error=str(err))
                    row = {k: round(v, 2) if isinstance(v, float) else v for k, v in row.items()}
                    rows.append(row)
                    with (out / "samples.jsonl").open("a") as f:
                        print(json.dumps(row, ensure_ascii=False), file=f)
                    print(json.dumps(row, ensure_ascii=False), flush=True)
    report(out, meta, rows, args.baseline)
    print(out / "report.md")
    return int(any(r["status"] != "ok" for r in rows))


if __name__ == "__main__":
    sys.exit(main())
