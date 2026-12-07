#!/usr/bin/python
"""Compare release binaries on an isolated 1280x800 Xvfb display (Pillow, psutil, libXtst)."""
import argparse
import json
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

from PIL import Image
import psutil

from bench_desktop import display_image, keys
from bench_x11 import Screen as InputScreen


class Screen(InputScreen):
    def preview(self):
        # Start at the 1100px window's midpoint to catch the image in both split layouts.
        return display_image().crop((550, 85, 1040, 625)).convert("RGB")


def wait_frame(capture, proc, predicate, label):
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError(f"application exited during {label}, status {proc.returncode}")
        frame = capture()
        if predicate(frame):
            return time.perf_counter()
        time.sleep(0.002)
    raise RuntimeError(f"timed out during {label}")


def tree_memory(pid):
    root = psutil.Process(pid)
    family = [root, *root.children(recursive=True)]
    # smaps_rollup PSS apportions shared mappings between their users.
    pss = 0
    for process in family:
        with open(f"/proc/{process.pid}/smaps_rollup") as stats:
            pss += next(int(line.split()[1]) for line in stats if line.startswith("Pss:"))
    return pss / 1024, len(family)


def sample(screen, binary, fixture, log):
    start = time.perf_counter()
    with open(log, "ab") as errors:
        proc = subprocess.Popen([binary, str(fixture)], stdout=errors, stderr=errors)
    try:
        marker = bytes((239, 13, 173)) * 6
        def has_marker(image):
            return marker in image.convert("RGB").tobytes()

        observed = wait_frame(display_image, proc, has_marker, "first image")
        time.sleep(1.2)
        pss, processes = tree_memory(proc.pid)
        # Edit the heading in view. Observe pixels in the preview only.
        screen.focus_window_at(150, 120)
        keys(screen, "Control_L", "2")
        wait_frame(screen.preview, proc, has_marker, "split preview")
        screen.click(150, 120)
        screen.press("Control_L", 1)
        screen.press("Home", 1)
        screen.press("Home", 0)
        screen.press("Control_L", 0)
        screen.press("End", 1)
        screen.press("End", 0)
        time.sleep(0.25)
        before = screen.preview().tobytes()
        started = time.perf_counter()
        screen.press("w", 1)
        screen.press("w", 0)
        edit = wait_frame(screen.preview, proc, lambda im: im.tobytes() != before, "visible edit") - started
        time.sleep(0.25)
        scroll = []
        for _ in range(8):
            before = screen.preview().tobytes()
            started = time.perf_counter()
            screen.click(890, 420, 5)
            scroll.append(1000*(wait_frame(screen.preview, proc, lambda im: im.tobytes() != before, "wheel") - started))
            time.sleep(0.2)
        return dict(start_ms=round(1000*(observed-start),1), edit_ms=round(1000*edit,1),
                    wheel_ms=round(statistics.median(scroll),1), pss_mib=round(pss,1), processes=processes)
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
        time.sleep(0.4)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("--runs", type=int, default=5)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    if args.runs < 1:
        parser.error("--runs must be positive")
    samples = args.output / "samples.jsonl"
    try:
        samples.touch(exist_ok=False)
    except FileExistsError:
        parser.error("choose a new output directory for this comparison")
    screen = Screen()
    source = Path(__file__).resolve().parents[2] / "docs/examples/长文综合测试.md"
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        Image.new("RGB", (36, 18), (239, 13, 173)).save(root / "probe.png")
        marker = "# Marker\n\n![probe](probe.png)\n\n"
        formula = "".join(f"第 {i} 段，积分 $\\int_0^{{{i}}} x^2\\,dx$。\n\n" for i in range(1000))
        for name, content in [("math", "$x^2$\n\n"+formula), ("long", source.read_text())]:
            fixture = root / f"{name}.md"
            fixture.write_text(marker + content)
            binaries = [("web", args.baseline.resolve()), ("native", args.candidate.resolve())]
            for run in range(args.runs):
                for engine, binary in (binaries if run % 2 == 0 else reversed(binaries)):
                    metrics = sample(screen, binary, fixture, args.output / f"{engine}.log")
                    row = dict(fixture=name, run=run+1, engine=engine, **metrics)
                    print(json.dumps(row), flush=True)
                    with samples.open("a") as f:
                        print(json.dumps(row), file=f)


if __name__ == "__main__":
    main()
