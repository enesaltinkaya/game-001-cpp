#!/usr/bin/env python3
"""Qt GUI for the ai-bench harness.

Wraps ./ai-bench/bench.sh and the measurement run so the parameters do not
have to be remembered: create a bench branch, reset, park, diff, run the
15 s benchmark and capture a screenshot. PySide6, dark warm palette.
"""

from __future__ import annotations

import json
import re
import sqlite3
import struct
import subprocess
import sys
from pathlib import Path

from PySide6.QtCore import QProcess, QProcessEnvironment, Qt
from PySide6.QtGui import QFont, QPixmap
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QDialog,
    QFrame,
    QGridLayout,
    QHBoxLayout,
    QHeaderView,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QMainWindow,
    QPlainTextEdit,
    QPushButton,
    QTableWidget,
    QTableWidgetItem,
    QVBoxLayout,
    QWidget,
)

ROOT = Path(__file__).resolve().parent.parent
BENCH = ROOT / "ai-bench" / "bench.sh"
RUN = ROOT / "scripts" / "run.sh"
PARKED_DB = ROOT / "build" / "ai-bench" / "parked" / "db.db"
PARKED_SETTINGS = ROOT / "build" / "ai-bench" / "parked" / "settings.json"
GAME_LOG = ROOT / "build" / "c-game" / "data" / "game.log"

BASELINE_FPS = 70.0
BASELINE_MS = 14.3

ANSI_RE = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]|\x1b[()][A-Za-z0-9]|\r")
FRAME_RE = re.compile(
    r"FRAME_TIMES\s+(\w+):\s+n=(\d+)\s+mean=([\d.]+)\s+ms\s+stdev=([\d.]+)\s+ms"
    r"\s+p50=([\d.]+)\s+ms\s+p95=([\d.]+)\s+ms\s+p99=([\d.]+)\s+ms"
    r"\s+max=([\d.]+)\s+ms"
)
NAME_RE = re.compile(r"^[A-Za-z0-9._-]+$")

STYLE = """
QWidget { color: #e7ded1; font-size: 13px; }
QMainWindow, QDialog { background: #191613; }

QLabel#section {
    color: #b3a493;
    font-size: 11px;
    font-weight: 600;
    padding: 2px 0 2px 2px;
}
QLabel#fieldLabel { color: #cdbfa9; }
QLabel#info { color: #9c8e7d; font-size: 11px; }

QFrame#card {
    background: #241f1c;
    border: 1px solid #3a332c;
    border-radius: 6px;
}
QLabel#cardLabel { color: #b3a493; font-size: 11px; font-weight: 600; }
QLabel#cardValue { color: #e0a970; font-size: 21px; font-weight: 600; }
QLabel#cardSub { color: #9c8e7d; font-size: 11px; }

QLineEdit {
    background: #2a2522;
    border: 1px solid #3a332c;
    border-radius: 6px;
    padding: 6px 10px;
    color: #e7ded1;
    selection-background-color: #d98f5a;
    selection-color: #201c19;
}
QLineEdit:focus { border-color: #d98f5a; }

QPushButton {
    background: #2b2521;
    border: 1px solid #3a332c;
    border-radius: 6px;
    padding: 7px 14px;
    color: #cfc2b1;
}
QPushButton:hover { background: #35302a; color: #e7ded1; }
QPushButton:pressed { background: #40382f; }
QPushButton:disabled { color: #6b6257; border-color: #322b25; }
QPushButton#primary {
    background: #33291f;
    border: 1px solid #d98f5a;
    color: #e8c39b;
    font-weight: 600;
}
QPushButton#primary:hover { background: #3f3125; color: #f3dcc0; }
QPushButton#primary:disabled { color: #6b6257; border-color: #322b25; background: #2b2521; }

QListWidget {
    background: #221e1b;
    border: 1px solid #3a332c;
    border-radius: 6px;
    padding: 4px;
    outline: 0;
}
QListWidget::item { padding: 7px 10px; border-radius: 4px; color: #d9cdbd; }
QListWidget::item:hover { background: #2c2622; }
QListWidget::item:selected { background: #d98f5a; color: #f5ebdd; }

QCheckBox { color: #cdbfa9; spacing: 8px; }
QCheckBox::indicator {
    width: 14px;
    height: 14px;
    border: 1px solid #4a4239;
    border-radius: 3px;
    background: #2a2522;
}
QCheckBox::indicator:checked { background: #d98f5a; border-color: #d98f5a; }

QTableWidget {
    background: #221e1b;
    border: 1px solid #3a332c;
    border-radius: 6px;
    gridline-color: #322b25;
    outline: 0;
}
QHeaderView::section {
    background: #221e1b;
    color: #a29482;
    border: none;
    border-bottom: 1px solid #322b25;
    padding: 6px 8px;
    font-size: 11px;
    font-weight: 600;
}
QTableWidget::item { padding: 4px 8px; color: #d9cdbd; }

QPlainTextEdit {
    background: #201c19;
    border: 1px solid #3a332c;
    border-radius: 6px;
    padding: 8px;
    color: #cdbfa9;
    font-family: "JetBrains Mono", "DejaVu Sans Mono", "Liberation Mono", monospace;
    font-size: 12px;
}

QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: #3d3630; border-radius: 4px; min-height: 30px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: #3d3630; border-radius: 4px; min-width: 30px; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
"""


def spaced_font(widget: QWidget, spacing: float = 1.2) -> None:
    font = widget.font()
    font.setLetterSpacing(QFont.AbsoluteSpacing, spacing)
    widget.setFont(font)


def section_label(text: str) -> QLabel:
    label = QLabel(text.upper())
    label.setObjectName("section")
    spaced_font(label, 1.4)
    return label


class Card(QFrame):
    """Status card: small uppercase label, big accent value, muted sub line."""

    def __init__(self, title: str) -> None:
        super().__init__()
        self.setObjectName("card")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(16, 12, 16, 12)
        layout.setSpacing(6)
        self.title = QLabel(title.upper())
        self.title.setObjectName("cardLabel")
        spaced_font(self.title, 1.2)
        self.value = QLabel("—")
        self.value.setObjectName("cardValue")
        self.sub = QLabel("")
        self.sub.setObjectName("cardSub")
        layout.addWidget(self.title)
        layout.addWidget(self.value)
        layout.addWidget(self.sub)

    def set(self, value: str, sub: str = "") -> None:
        self.value.setText(value)
        self.sub.setText(sub)


class ScreenshotDialog(QDialog):
    def __init__(self, parent: QWidget, path: Path) -> None:
        super().__init__(parent)
        self.setWindowTitle(f"Screenshot — {path.name}")
        layout = QVBoxLayout(self)
        layout.setContentsMargins(16, 16, 16, 16)
        layout.setSpacing(10)
        pixmap = QPixmap(str(path))
        image = QLabel()
        if pixmap.isNull():
            image.setText(f"cannot load {path}")
        else:
            image.setPixmap(pixmap.scaled(1280, 760, Qt.KeepAspectRatio, Qt.SmoothTransformation))
        layout.addWidget(image)
        caption = QLabel(str(path))
        caption.setObjectName("info")
        layout.addWidget(caption)


class BenchWindow(QMainWindow):
    def __init__(self) -> None:
        super().__init__()
        self.setWindowTitle("ai-bench")
        self.resize(1440, 900)
        self.proc: QProcess | None = None
        self.done_callback = None
        self.stopped = False
        self._build_ui()
        self.refresh_branches()
        self.refresh_parked()
        self.update_branch_status()

    # ---------------------------------------------------------------- layout
    def _build_ui(self) -> None:
        root = QWidget()
        self.setCentralWidget(root)
        outer = QHBoxLayout(root)
        outer.setContentsMargins(20, 18, 20, 18)
        outer.setSpacing(18)

        # ---- left column: branches, parameters, actions
        left = QWidget()
        left.setFixedWidth(430)
        lbox = QVBoxLayout(left)
        lbox.setContentsMargins(0, 0, 0, 0)
        lbox.setSpacing(10)

        lbox.addWidget(section_label("bench branches"))

        top = QHBoxLayout()
        top.setSpacing(8)
        self.name_edit = QLineEdit()
        self.name_edit.setPlaceholderText("model name")
        self.new_button = QPushButton("New")
        self.new_button.setToolTip("./ai-bench/bench.sh new <model-name>")
        self.new_button.clicked.connect(self.on_new)
        top.addWidget(self.name_edit, 1)
        top.addWidget(self.new_button)
        lbox.addLayout(top)

        self.branch_list = QListWidget()
        self.branch_list.itemSelectionChanged.connect(self.update_branch_status)
        lbox.addWidget(self.branch_list, 1)

        row = QHBoxLayout()
        row.setSpacing(8)
        self.diff_button = QPushButton("Diff")
        self.diff_button.setToolTip("./ai-bench/bench.sh diff <model-name>")
        self.diff_button.clicked.connect(self.on_diff)
        self.reset_button = QPushButton("Reset")
        self.reset_button.setToolTip("./ai-bench/bench.sh reset")
        self.reset_button.clicked.connect(self.on_reset)
        self.park_button = QPushButton("Park")
        self.park_button.setToolTip("./ai-bench/bench.sh park")
        self.park_button.clicked.connect(self.on_park)
        for button in (self.diff_button, self.reset_button, self.park_button):
            row.addWidget(button)
        lbox.addLayout(row)

        lbox.addWidget(section_label("run parameters"))
        grid = QGridLayout()
        grid.setHorizontalSpacing(10)
        grid.setVerticalSpacing(8)
        self.duration_edit = QLineEdit("15000")
        self.frame_log_edit = QLineEdit("/tmp2/frame_times.txt")
        self.screenshot_edit = QLineEdit("/tmp2/shot.jpg")
        for row_index, (label, widget) in enumerate(
            [
                ("Duration (ms)", self.duration_edit),
                ("Frame log", self.frame_log_edit),
                ("Screenshot", self.screenshot_edit),
            ]
        ):
            caption = QLabel(label)
            caption.setObjectName("fieldLabel")
            grid.addWidget(caption, row_index, 0)
            grid.addWidget(widget, row_index, 1)
        grid.setColumnStretch(1, 1)
        lbox.addLayout(grid)

        self.hide_gui_check = QCheckBox("Hide GUI overlays")
        self.hide_gui_check.setToolTip("ENGINE_HIDE_GUI=1")
        self.hidden_check = QCheckBox("Hidden window, silent audio")
        self.hidden_check.setChecked(True)
        self.hidden_check.setToolTip("the hidden token of run.sh")
        lbox.addWidget(self.hide_gui_check)
        lbox.addWidget(self.hidden_check)

        actions = QHBoxLayout()
        actions.setSpacing(8)
        self.bench_button = QPushButton("Benchmark")
        self.bench_button.setObjectName("primary")
        self.bench_button.setToolTip("./scripts/run.sh play hidden log <duration>")
        self.bench_button.clicked.connect(self.on_benchmark)
        self.shot_button = QPushButton("Screenshot")
        self.shot_button.setToolTip("./scripts/run.sh play hidden screenshot <path>")
        self.shot_button.clicked.connect(self.on_screenshot)
        self.stop_button = QPushButton("Stop")
        self.stop_button.setEnabled(False)
        self.stop_button.clicked.connect(self.on_stop)
        for button in (self.bench_button, self.shot_button, self.stop_button):
            actions.addWidget(button)
        lbox.addLayout(actions)

        self.parked_label = QLabel("parked: no snapshot")
        self.parked_label.setObjectName("info")
        self.parked_label.setWordWrap(True)
        lbox.addWidget(self.parked_label)

        # ---- right column: status cards, frame table, log
        right = QWidget()
        rbox = QVBoxLayout(right)
        rbox.setContentsMargins(0, 0, 0, 0)
        rbox.setSpacing(10)

        rbox.addWidget(section_label("run status"))

        cards = QHBoxLayout()
        cards.setSpacing(12)
        self.status_card = Card("status")
        self.frame_card = Card("frame time")
        self.fps_card = Card("fps")
        for card in (self.status_card, self.frame_card, self.fps_card):
            cards.addWidget(card, 1)
        rbox.addLayout(cards)

        rbox.addWidget(section_label("frame times"))
        self.table = QTableWidget(0, 8)
        self.table.setHorizontalHeaderLabels(
            ["METRIC", "N", "MEAN", "STDEV", "P50", "P95", "P99", "MAX"]
        )
        self.table.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.table.verticalHeader().setVisible(False)
        self.table.setEditTriggers(QTableWidget.NoEditTriggers)
        self.table.setSelectionMode(QTableWidget.NoSelection)
        self.table.setMinimumHeight(150)
        self.table.setMaximumHeight(170)
        self.table.setShowGrid(False)
        rbox.addWidget(self.table)

        rbox.addWidget(section_label("engine log"))
        self.log = QPlainTextEdit()
        self.log.setReadOnly(True)
        self.log.setMaximumBlockCount(4000)
        self.log.setPlaceholderText("output of the last command appears here")
        rbox.addWidget(self.log, 1)

        outer.addWidget(left)
        outer.addWidget(right, 1)

    # ---------------------------------------------------------------- helpers
    def git(self, *args: str) -> str:
        result = subprocess.run(
            ["git", *args], cwd=ROOT, capture_output=True, text=True
        )
        return result.stdout.strip()

    def log_line(self, text: str) -> None:
        self.log.appendPlainText(text)
        bar = self.log.verticalScrollBar()
        bar.setValue(bar.maximum())

    def set_busy(self, busy: bool, label: str = "") -> None:
        for button in (
            self.new_button,
            self.diff_button,
            self.reset_button,
            self.park_button,
            self.bench_button,
            self.shot_button,
        ):
            button.setEnabled(not busy)
        self.stop_button.setEnabled(busy)
        if busy:
            self.status_card.set("Running", label)
        else:
            self.update_branch_status()

    def update_branch_status(self) -> None:
        if self.proc is not None:
            return
        branch = self.git("branch", "--show-current")
        item = self.branch_list.currentItem()
        selected = item.text().lstrip("● ") if item else ""
        sub = f"branch: {branch}" if branch else "detached HEAD"
        if selected and not selected.startswith("branch:"):
            sub = f"{sub} · selected: {selected}"
        self.status_card.set("Idle", sub)

    def refresh_branches(self) -> None:
        current = self.git("branch", "--show-current")
        refs = [
            ref
            for ref in self.git(
                "branch", "--format=%(refname:short)", "--list", "perf/baseline", "bench/*"
            ).splitlines()
            if ref
        ]
        refs.sort(key=lambda ref: (ref != "perf/baseline", ref))
        self.branch_list.clear()
        for ref in refs:
            label = "baseline" if ref == "perf/baseline" else ref.removeprefix("bench/")
            marker = "● " if ref == current else ""
            item = QListWidgetItem(f"{marker}{label}")
            item.setData(Qt.UserRole, ref)
            self.branch_list.addItem(item)
        if self.branch_list.currentRow() < 0 and self.branch_list.count():
            self.branch_list.setCurrentRow(0)

    def selected_ref(self) -> str | None:
        item = self.branch_list.currentItem()
        return item.data(Qt.UserRole) if item else None

    def refresh_parked(self) -> None:
        parts = []
        transforms = read_parked_transforms()
        if transforms:
            for name in ("player", "camera"):
                position = transforms.get(name)
                if position:
                    parts.append(f"{name} {position[0]:.2f} {position[1]:.2f} {position[2]:.2f}")
        settings = read_parked_settings()
        if settings:
            limit = settings.get("fpsLimit", 0)
            limited = "on" if settings.get("fpsLimitChecked") else "off"
            parts.append(f"fpsLimit {limit:.0f} ({limited})")
            parts.append(f"shadows q{settings.get('shadowQuality', '?')}")
        if not parts:
            self.parked_label.setText("parked: no snapshot — press Park")
        else:
            self.parked_label.setText("parked: " + "\n        ".join(parts))
            self.parked_label.setToolTip(
                f"{PARKED_DB}\n{PARKED_SETTINGS}\n(restored by New / Reset)"
            )

    # ---------------------------------------------------------------- commands
    def run_command(self, args: list[str], env: dict[str, str], label: str, done) -> None:
        if self.proc is not None:
            self.log_line("a command is still running — press Stop first")
            return
        self.log.clear()
        self.log_line("$ " + " ".join(args))
        process = QProcess(self)
        process.setWorkingDirectory(str(ROOT))
        process.setProcessChannelMode(QProcess.MergedChannels)
        environment = QProcessEnvironment.systemEnvironment()
        environment.insert("TERM", "xterm")  # run.sh calls clear under set -e
        for key, value in env.items():
            environment.insert(key, value)
        process.setProcessEnvironment(environment)
        process.readyReadStandardOutput.connect(self.on_output)
        process.finished.connect(self.on_finished)
        self.proc = process
        self.done_callback = done
        self.stopped = False
        self.set_busy(True, label)
        process.start(args[0], args[1:])

    def on_output(self) -> None:
        if self.proc is None:
            return
        text = bytes(self.proc.readAllStandardOutput()).decode(errors="replace")
        text = ANSI_RE.sub("", text)
        for line in text.splitlines():
            if line.strip():
                self.log_line(line.rstrip())

    def on_finished(self, code: int, status) -> None:
        process = self.proc
        self.proc = None
        if process is not None:
            process.deleteLater()
        callback = self.done_callback
        self.done_callback = None
        if self.stopped:
            self.log_line("— stopped")
        else:
            self.log_line(f"— finished with exit code {code}")
        self.set_busy(False)
        if callback is not None and not self.stopped:
            callback(code)

    def on_stop(self) -> None:
        if self.proc is not None:
            self.stopped = True
            self.proc.kill()

    def bench_cmd(self, *args: str) -> list[str]:
        return [str(BENCH), *args]

    def on_new(self) -> None:
        name = self.name_edit.text().strip()
        if not NAME_RE.match(name):
            self.log_line("model name must be letters, digits, '.', '_' or '-'")
            return
        self.run_command(
            self.bench_cmd("new", name),
            {},
            f"new {name}",
            lambda code: self.after_branch_change(f"bench/{name}"),
        )

    def on_reset(self) -> None:
        self.run_command(self.bench_cmd("reset"), {}, "reset", lambda code: self.after_branch_change(None))

    def on_park(self) -> None:
        self.run_command(self.bench_cmd("park"), {}, "park", lambda code: self.refresh_parked())

    def on_diff(self) -> None:
        ref = self.selected_ref()
        if ref is None:
            self.log_line("select a bench branch first")
            return
        if ref == "perf/baseline":
            self.log_line("baseline has no diff — select a bench/* branch")
            return
        name = ref.removeprefix("bench/")
        self.run_command(self.bench_cmd("diff", name), {}, f"diff {name}", lambda code: None)

    def after_branch_change(self, select_ref: str | None) -> None:
        self.refresh_branches()
        if select_ref:
            for row in range(self.branch_list.count()):
                item = self.branch_list.item(row)
                if item.data(Qt.UserRole) == select_ref:
                    self.branch_list.setCurrentRow(row)
                    break
        self.refresh_parked()
        self.update_branch_status()

    def run_env(self) -> dict[str, str]:
        env: dict[str, str] = {}
        if self.hide_gui_check.isChecked():
            env["ENGINE_HIDE_GUI"] = "1"
        return env

    def run_args(self, *sub: str) -> list[str]:
        args = [str(RUN), "play"]
        if self.hidden_check.isChecked():
            args.append("hidden")
        args.extend(sub)
        return args

    def on_benchmark(self) -> None:
        duration = self.duration_edit.text().strip()
        if not duration.isdigit() or int(duration) <= 0:
            self.log_line("duration must be a positive number of milliseconds")
            return
        frame_log = Path(self.frame_log_edit.text().strip())
        if not frame_log.is_absolute():
            frame_log = ROOT / frame_log
        frame_log.parent.mkdir(parents=True, exist_ok=True)
        env = self.run_env()
        env["ENGINE_FRAME_TIMES_LOG"] = str(frame_log)
        self.clear_results()
        self.run_command(
            self.run_args("log", duration),
            env,
            f"benchmark {int(duration) / 1000:.0f} s",
            self.after_benchmark,
        )

    def clear_results(self) -> None:
        self.table.setRowCount(0)
        self.frame_card.set("—", "")
        self.fps_card.set("—", "")

    def after_benchmark(self, code: int) -> None:
        if code != 0:
            self.log_line(f"benchmark failed (exit code {code}) — no results")
            return
        metrics = parse_frame_times(GAME_LOG)
        if not metrics:
            self.log_line(f"no FRAME_TIMES lines in {GAME_LOG}")
            return
        rows = [
            ("frameTime", metrics.get("frameTime")),
            ("cpuWork", metrics.get("cpuWork")),
            ("gpuWork", metrics.get("gpuWork")),
        ]
        self.table.setRowCount(0)
        for row_index, (name, values) in enumerate(rows):
            if values is None:
                continue
            self.table.insertRow(row_index)
            self.table.setItem(row_index, 0, QTableWidgetItem(name))
            for column, value in enumerate(values, start=1):
                if column == 1:
                    text = str(int(value))
                else:
                    text = f"{value:.3f} ms"
                item = QTableWidgetItem(text)
                item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
                self.table.setItem(row_index, column, item)

        frame = metrics.get("frameTime")
        if frame is not None:
            n, mean, stdev, p50, p95, p99, vmax = frame
            # Headline the median: it is what the in-game display shows and it
            # ignores the one-time warm-up hitches right after loading.
            fps = 1000.0 / p50 if p50 > 0 else 0.0
            delta = (fps - BASELINE_FPS) / BASELINE_FPS * 100.0
            self.frame_card.set(
                f"{p50:.2f} ms",
                f"median · mean {mean:.2f} · p95 {p95:.2f} · max {vmax:.2f}",
            )
            self.fps_card.set(
                f"{fps:.1f} fps",
                f"from median · baseline {BASELINE_FPS:.0f} fps · {delta:+.1f}%",
            )

    def on_screenshot(self) -> None:
        path = Path(self.screenshot_edit.text().strip())
        if not path.is_absolute():
            path = ROOT / path
        path.parent.mkdir(parents=True, exist_ok=True)
        self.run_command(
            self.run_args("screenshot", str(path)),
            self.run_env(),
            "screenshot",
            lambda code: self.after_screenshot(code, path),
        )

    def after_screenshot(self, code: int, path: Path) -> None:
        if code != 0 or not path.exists():
            self.log_line(f"no screenshot at {path}")
            return
        ScreenshotDialog(self, path).exec()


def parse_frame_times(log_path: Path) -> dict[str, tuple[int, float, float, float, float, float, float]]:
    """Read the FRAME_TIMES summary lines (last occurrence per metric)."""
    if not log_path.exists():
        return {}
    metrics: dict[str, tuple[int, float, float, float, float, float, float]] = {}
    for line in log_path.read_text(errors="replace").splitlines():
        match = FRAME_RE.search(line)
        if not match:
            continue
        name = match.group(1)
        metrics[name] = (
            int(match.group(2)),
            float(match.group(3)),
            float(match.group(4)),
            float(match.group(5)),
            float(match.group(6)),
            float(match.group(7)),
            float(match.group(8)),
        )
    return metrics


def read_parked_transforms() -> dict[str, tuple[float, float, float]]:
    if not PARKED_DB.exists():
        return {}
    try:
        connection = sqlite3.connect(f"file:{PARKED_DB}?mode=ro", uri=True)
        try:
            rows = dict(connection.execute("SELECT name, transform FROM transform"))
        finally:
            connection.close()
    except sqlite3.Error:
        return {}
    out: dict[str, tuple[float, float, float]] = {}
    for name in ("player", "camera"):
        blob = rows.get(name)
        if blob and len(blob) >= 32:
            values = struct.unpack_from("<8f", blob)
            out[name] = (values[4], values[5], values[6])
    return out


def read_parked_settings() -> dict[str, float]:
    if not PARKED_SETTINGS.exists():
        return {}
    try:
        return json.loads(PARKED_SETTINGS.read_text())
    except (OSError, json.JSONDecodeError):
        return {}


def main() -> int:
    app = QApplication(sys.argv)
    app.setStyleSheet(STYLE)
    window = BenchWindow()
    window.show()
    return app.exec()


if __name__ == "__main__":
    sys.exit(main())
