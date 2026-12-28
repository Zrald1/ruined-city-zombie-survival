#!/usr/bin/env python3
import argparse
import ctypes
import datetime as _dt
import json
import sys
import time
from ctypes import wintypes
from pathlib import Path

import numpy as np
import pyautogui
from PIL import ImageGrab

user32 = ctypes.windll.user32
EnumWindowsProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.EnumWindows.argtypes = [EnumWindowsProc, wintypes.LPARAM]
user32.EnumWindows.restype = wintypes.BOOL
user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
user32.GetWindowTextW.restype = ctypes.c_int
user32.GetWindowTextLengthW.argtypes = [wintypes.HWND]
user32.GetWindowTextLengthW.restype = ctypes.c_int
user32.IsWindowVisible.argtypes = [wintypes.HWND]
user32.IsWindowVisible.restype = wintypes.BOOL
user32.GetWindowRect.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.RECT)]
user32.GetWindowRect.restype = wintypes.BOOL
user32.ShowWindow.argtypes = [wintypes.HWND, ctypes.c_int]
user32.ShowWindow.restype = wintypes.BOOL
user32.SetForegroundWindow.argtypes = [wintypes.HWND]
user32.SetForegroundWindow.restype = wintypes.BOOL
user32.BringWindowToTop.argtypes = [wintypes.HWND]
user32.BringWindowToTop.restype = wintypes.BOOL


def script_project_root() -> Path:
    return Path(__file__).resolve().parents[1]


def window_title(hwnd: int) -> str:
    length = user32.GetWindowTextLengthW(hwnd)
    buf = ctypes.create_unicode_buffer(length + 1)
    user32.GetWindowTextW(hwnd, buf, length + 1)
    return buf.value


def find_devin_window(title_suffix: str):
    matches = []
    wanted = title_suffix.strip().lower()

    @EnumWindowsProc
    def callback(hwnd, _lparam):
        if not user32.IsWindowVisible(hwnd):
            return True
        title = window_title(hwnd).strip()
        if title.lower().endswith(wanted):
            rect = wintypes.RECT()
            if user32.GetWindowRect(hwnd, ctypes.byref(rect)):
                matches.append({
                    "hwnd": int(hwnd),
                    "title": title,
                    "rect": [int(rect.left), int(rect.top), int(rect.right), int(rect.bottom)],
                })
        return True

    user32.EnumWindows(callback, 0)
    if not matches:
        return None
    matches.sort(key=lambda item: (item["rect"][2] - item["rect"][0]) * (item["rect"][3] - item["rect"][1]), reverse=True)
    return matches[0]


def capture_rect(rect):
    left, top, right, bottom = rect
    try:
        return ImageGrab.grab(bbox=(left, top, right, bottom), all_screens=True).convert("RGB")
    except TypeError:
        return ImageGrab.grab(bbox=(left, top, right, bottom)).convert("RGB")


def stop_icon_density(image) -> int:
    arr = np.asarray(image)
    height = arr.shape[0]
    if height < 24 or arr.shape[1] < 24:
        return 0
    crop = arr[max(0, height - 200):, :, :]
    mask = np.all(crop > 235, axis=2).astype(np.int32)
    if mask.shape[0] < 24 or mask.shape[1] < 24:
        return 0
    integral = mask.cumsum(axis=0).cumsum(axis=1)
    padded = np.pad(integral, ((1, 0), (1, 0)), mode="constant")
    windows = padded[24:, 24:] - padded[:-24, 24:] - padded[24:, :-24] + padded[:-24, :-24]
    return int(windows.max())


def load_taskloop(queue_path: Path):
    try:
        data = json.loads(queue_path.read_text(encoding="utf-8"))
    except Exception:
        return {"exists": False, "enabled": False, "mtime": 0.0}
    return {
        "exists": True,
        "enabled": bool(data.get("enabled")),
        "mtime": queue_path.stat().st_mtime if queue_path.exists() else 0.0,
    }


def write_log(log_path: Path, message: str):
    stamp = _dt.datetime.now().isoformat(timespec="seconds")
    line = f"{stamp} {message}"
    print(line, flush=True)
    try:
        log_path.parent.mkdir(parents=True, exist_ok=True)
        with log_path.open("a", encoding="utf-8") as handle:
            handle.write(line + "\n")
    except Exception:
        pass


def click_and_send(window, dry_run: bool) -> bool:
    left, top, right, bottom = window["rect"]
    x = int((left + right) / 2)
    y = int(bottom - 130)
    if dry_run:
        return True
    user32.ShowWindow(window["hwnd"], 9)
    user32.BringWindowToTop(window["hwnd"])
    user32.SetForegroundWindow(window["hwnd"])
    time.sleep(0.45)
    pyautogui.click(x, y)
    time.sleep(0.2)
    pyautogui.write("continue", interval=0.025)
    time.sleep(0.1)
    pyautogui.press("enter")
    return True


def scan_once(args, idle_started=None, last_sent=0.0):
    queue_path = Path(args.queue).resolve() if args.queue else script_project_root() / ".devin" / "task-loop.json"
    window = find_devin_window(args.title)
    now = time.time()
    result = {
        "time": _dt.datetime.now().isoformat(timespec="seconds"),
        "window": window,
        "taskloop": load_taskloop(queue_path),
        "queue_path": str(queue_path),
        "busy_score": 0,
        "busy": False,
        "idle_seconds": 0.0,
        "queue_stale_seconds": None,
        "would_send": False,
        "reason": "",
    }
    if not result["taskloop"]["exists"]:
        result["reason"] = "taskloop file missing"
        return result, None, last_sent
    if not result["taskloop"]["enabled"]:
        result["reason"] = "taskloop disabled"
        return result, None, last_sent
    if not window:
        result["reason"] = "target Devin window not found"
        return result, None, last_sent

    image = capture_rect(window["rect"])
    score = stop_icon_density(image)
    result["busy_score"] = score
    result["busy"] = score >= args.busy_threshold
    stale = now - float(result["taskloop"]["mtime"] or 0.0)
    result["queue_stale_seconds"] = round(stale, 2)

    if result["busy"]:
        result["reason"] = "Devin is visibly busy; built-in loop/input path is active"
        return result, None, last_sent

    if idle_started is None:
        idle_started = now
    idle_for = now - idle_started
    result["idle_seconds"] = round(idle_for, 2)

    if stale < args.idle_seconds:
        result["reason"] = "taskloop file changed recently; built-in loop still fresh"
    elif idle_for < args.idle_seconds:
        result["reason"] = "idle grace period has not elapsed"
    elif now - last_sent < args.cooldown:
        result["reason"] = "autosend cooldown active"
    else:
        result["would_send"] = True
        result["reason"] = "idle, stale queue, and no visible busy indicator"
    return result, idle_started, last_sent


def run(args):
    project_root = script_project_root()
    log_path = Path(args.log).resolve() if args.log else project_root / "Intermediate" / "devin_autosend.log"
    idle_started = None
    last_sent = 0.0

    while True:
        result, idle_started, last_sent = scan_once(args, idle_started, last_sent)
        result["mode"] = "dry-run" if args.dry_run else "live"
        write_log(log_path, json.dumps(result, sort_keys=True))
        if result.get("would_send"):
            window = result.get("window")
            if args.dry_run:
                write_log(log_path, "SIMULATION: would type 'continue' and press Enter; no input sent")
            elif window:
                click_and_send(window, dry_run=False)
                last_sent = time.time()
                idle_started = None
                write_log(log_path, "AUTOSEND_SENT continue")
        if args.dry_run or args.once:
            return 0 if result.get("window") else 2
        time.sleep(args.interval)


def main():
    parser = argparse.ArgumentParser(description="Fallback watchdog that sends 'continue' only when the Devin taskloop appears stalled.")
    parser.add_argument("--title", default="Unreal Projects - Devin", help="suffix of the Devin window title")
    parser.add_argument("--queue", default="", help="optional path to task-loop.json")
    parser.add_argument("--log", default="", help="optional log path")
    parser.add_argument("--idle-seconds", type=float, default=35.0)
    parser.add_argument("--cooldown", type=float, default=90.0)
    parser.add_argument("--interval", type=float, default=10.0)
    parser.add_argument("--busy-threshold", type=int, default=140)
    parser.add_argument("--dry-run", action="store_true", help="scan and report without sending input")
    parser.add_argument("--once", action="store_true", help="perform one live scan and exit")
    args = parser.parse_args()
    pyautogui.FAILSAFE = False
    return run(args)


if __name__ == "__main__":
    raise SystemExit(main())
