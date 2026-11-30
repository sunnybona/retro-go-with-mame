#!/usr/bin/env python3
"""
add_mamerom.py -- add the 4 MB "mamerom" data partition mame-go needs for
big CPS1 tile sets (dino, sf2, ...) without touching any app partition.

It reads the partition table currently on the device (0x8000, 0xC00 bytes),
appends one entry after the last partition, rebuilds the table with its MD5,
backs the old table up to partitions_backup_<time>.bin and writes the new
table to 0x8000, then reads it back to verify.

Usage (inside an ESP-IDF python env, or point --python at one):
    python add_mamerom.py --port COM22
    python add_mamerom.py --port COM22 --size 4M --dry-run
"""
import argparse
import datetime
import hashlib
import os
import struct
import subprocess
import sys
import tempfile

MAGIC = b"\xAA\x50"
MD5_MAGIC = b"\xEB\xEB" + b"\xFF" * 14
TABLE_OFFSET = 0x8000
TABLE_LEN = 0xC00
LABEL = "mamerom"
PART_TYPE_DATA = 1
PART_SUBTYPE_MAMEROM = 0x40


def parse_size(text):
    t = text.strip().upper().replace("MB", "M").replace("KB", "K")
    mul = 1
    if t.endswith("M"):
        mul, t = 1024 * 1024, t[:-1]
    elif t.endswith("K"):
        mul, t = 1024, t[:-1]
    return int(t, 0) * mul


def decode_table(blob):
    parts = []
    i = 0
    while i + 32 <= len(blob):
        magic = blob[i:i + 2]
        if magic == MD5_MAGIC[:2]:
            break
        if magic != MAGIC:
            break
        ptype, subtype = blob[i + 2], blob[i + 3]
        offset, size = struct.unpack("<LL", blob[i + 4:i + 12])
        label = blob[i + 12:i + 28].split(b"\x00")[0].decode("ascii", "replace")
        parts.append(dict(type=ptype, subtype=subtype, offset=offset, size=size, label=label))
        i += 32
    return parts


def build_table(parts):
    body = b""
    for p in parts:
        body += struct.pack("<2sBBLL16sL", MAGIC, p["type"], p["subtype"],
                            p["offset"], p["size"], p["label"].encode(), 0)
    body += MD5_MAGIC + hashlib.md5(body).digest()
    if len(body) > TABLE_LEN:
        raise SystemExit("ERROR: %d partitions do not fit in the table" % len(parts))
    return body + b"\xFF" * (TABLE_LEN - len(body))


def run(cmd):
    print("> " + " ".join(cmd))
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if proc.returncode != 0:
        print(proc.stdout)
        raise SystemExit("ERROR: command failed (%d)" % proc.returncode)
    return proc.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True, help="serial port, e.g. COM22")
    ap.add_argument("--baud", type=int, default=921600)
    ap.add_argument("--size", default="4M", help="size of the new partition (default 4M)")
    ap.add_argument("--python", default=sys.executable)
    ap.add_argument("--esptool", default=os.getenv("ESPTOOL_PY", "esptool"))
    ap.add_argument("--dry-run", action="store_true")
    args = ap.parse_args()

    size = parse_size(args.size)
    if size % 0x1000:
        raise SystemExit("ERROR: size must be a multiple of 4 KB")

    def esptool(*a):
        # ESPTOOL_PY may be a standalone script; a bare "esptool" is the IDF
        # module and must be launched as "python -m esptool".
        tool = args.esptool
        if tool.endswith(".py") or os.sep in tool or "/" in tool:
            base = [args.python, tool]
        else:
            base = [args.python, "-m", tool]
        return run([*base, "--port", args.port, "--baud", str(args.baud), *a])

    out = esptool("flash_id")
    flash_mb = None
    for line in out.splitlines():
        if "Detected flash size" in line:
            flash_mb = int(line.split(":")[1].strip().replace("MB", ""))
    if not flash_mb:
        raise SystemExit("ERROR: could not read the flash size")
    flash_bytes = flash_mb * 1024 * 1024
    print("flash: %d MB" % flash_mb)

    tmp = os.path.join(tempfile.gettempdir(), "rg_part_read.bin")
    esptool("read_flash", hex(TABLE_OFFSET), hex(TABLE_LEN), tmp)
    old = open(tmp, "rb").read()
    parts = decode_table(old)
    if not parts:
        raise SystemExit("ERROR: no partition table found at 0x8000")
    print("\ncurrent table:")
    for p in parts:
        print("  %-14s type=%d subtype=0x%02x offset=0x%06x size=%d (0x%x) end=0x%06x"
              % (p["label"], p["type"], p["subtype"], p["offset"], p["size"], p["size"],
                 p["offset"] + p["size"]))

    for p in parts:
        if p["label"] == LABEL:
            print("\n'%s' already present (offset 0x%06x, size 0x%x) -- nothing to do."
                  % (LABEL, p["offset"], p["size"]))
            return

    last_end = max(p["offset"] + p["size"] for p in parts)
    offset = (last_end + 0xFFF) // 0x1000 * 0x1000
    if offset + size > flash_bytes:
        raise SystemExit("ERROR: no room for %d bytes at 0x%06x (flash ends at 0x%06x)"
                         % (size, offset, flash_bytes))

    print("\nadding: %s data 0x40 offset=0x%06x size=0x%x (%d MB)"
          % (LABEL, offset, size, size // (1024 * 1024)))
    parts.append(dict(type=PART_TYPE_DATA, subtype=PART_SUBTYPE_MAMEROM,
                      offset=offset, size=size, label=LABEL))
    new = build_table(parts)

    backup = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                          "partitions_backup_%s.bin" % datetime.datetime.now().strftime("%Y%m%d_%H%M%S"))
    open(backup, "wb").write(old)
    print("old table backed up to %s" % backup)
    new_path = os.path.join(os.path.dirname(backup), "partitions_new.bin")
    open(new_path, "wb").write(new)

    if args.dry_run:
        print("\ndry run: %s written, not flashed" % new_path)
        return

    esptool("write_flash", hex(TABLE_OFFSET), new_path)
    esptool("read_flash", hex(TABLE_OFFSET), hex(TABLE_LEN), tmp)
    if open(tmp, "rb").read() != new:
        raise SystemExit("ERROR: read-back does not match, reflash %s at 0x8000" % backup)
    print("\nOK: partition table written and verified. mamerom at 0x%06x, %d MB."
          % (offset, size // (1024 * 1024)))
    print("First launch of dino/sf2 writes the tiles to flash (slow once), then it is fast.")


if __name__ == "__main__":
    main()
