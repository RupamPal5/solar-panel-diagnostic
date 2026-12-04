#!/usr/bin/env python3
"""Save ESP32 sweep output straight to a CSV file.

Copy-pasting 150 rows out of the serial monitor is how labels get
attached to the wrong sweep. Let the machine write the file instead.

One-time setup:
    py -3.12 -m pip install pyserial

Find your port:
    Windows : Device Manager -> Ports (COM & LPT)  -> e.g. COM5
    Linux   : /dev/ttyUSB0        macOS : /dev/cu.usbserial-*

Usage:
    py -3.12 tools/capture.py --port COM5 --out data/solar_data.csv

Type commands and press Enter -- they are sent to the board. Sweep rows
are appended to the CSV; '#' comment lines are echoed but not saved.
"""

import argparse
import sys
import threading
from pathlib import Path


def main() -> int:
    ap = argparse.ArgumentParser(description="Capture ESP32 sweep CSV output")
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--out", default="data/solar_data.csv")
    ap.add_argument("--append", action="store_true",
                    help="add to an existing file instead of replacing it")
    args = ap.parse_args()

    try:
        import serial
    except ImportError:
        print("pyserial is missing. Install it once with:\n")
        print("    py -3.12 -m pip install pyserial\n")
        return 1

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    appending = args.append and out.exists() and out.stat().st_size > 0

    fh = out.open("a" if appending else "w", newline="", encoding="utf-8")
    header_done = appending      # an appended file already has one
    stop = threading.Event()

    ser = serial.Serial(args.port, args.baud, timeout=0.2)
    print(f"open {args.port} @ {args.baud}")
    print(f"writing {out}  ({'append' if appending else 'overwrite'})")
    print("type a command and press Enter; Ctrl+C to stop\n")

    def reader():
        nonlocal header_done
        while not stop.is_set():
            try:
                line = ser.readline().decode("utf-8", errors="replace").strip()
            except Exception as exc:            # port unplugged, etc.
                print(f"\nserial error: {exc}")
                stop.set()
                return
            if not line:
                continue
            if line.startswith("#"):
                print(line)
                continue
            if line.startswith("timestamp_ms"):
                if not header_done:
                    fh.write(line + "\n")
                    fh.flush()
                    header_done = True
                continue
            if line[0].isdigit():
                fh.write(line + "\n")
                fh.flush()
                print(f"  saved: {line[:70]}...")
            else:
                print(line)

    threading.Thread(target=reader, daemon=True).start()

    try:
        while not stop.is_set():
            cmd = sys.stdin.readline()
            if not cmd:
                break
            ser.write((cmd.strip() + "\n").encode())
    except KeyboardInterrupt:
        pass
    finally:
        stop.set()
        ser.close()
        fh.close()
        print(f"\nclosed. rows are in {out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
