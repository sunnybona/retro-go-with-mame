"""Dump the ESP32 serial console to serial.log (and stdout) until Ctrl+C."""
import io
import sys
import time

import serial


def main() -> int:
    port = sys.argv[1] if len(sys.argv) > 1 else "COM3"
    baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
    p = serial.Serial(port, baud, timeout=0.2)
    f = io.open("serial.log", "w", encoding="utf-8", errors="replace")
    print(f"[serial_log] {port} @ {baud} -> serial.log, Ctrl+C to stop")
    try:
        while True:
            data = p.readline()
            if not data:
                continue
            line = data.decode("utf-8", "replace").rstrip()
            if line.strip():
                print(line)
                f.write(line + "\n")
                f.flush()
    except KeyboardInterrupt:
        pass
    finally:
        p.close()
        f.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
