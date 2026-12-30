"""Names the functions in a crash record (app/CrashLog.h), from the release's map file.

    python tools/crash_where.py record.txt              a file holding the record, or the issue's whole text
    gh issue view 69 --json body --jq .body | python tools/crash_where.py -
    ... --map <file.map>                                another map (default: dist/symbols/TorchOfBuilding-<version>.map)

package.ps1 keeps each release's map. A map of another build names the wrong functions, so its link time must match.
"""
import argparse
import bisect
import ctypes
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def read_map(path):
    """(link time, [(rva, name)] sorted)"""
    stamp, base, rows = "", 0, []
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        if m := re.match(r"\s*Timestamp is ([0-9a-f]+)", line):
            stamp = m[1]
        elif m := re.match(r"\s*Preferred load address is ([0-9a-f]+)", line):
            base = int(m[1], 16)
        elif m := re.match(r"\s*[0-9a-f]{4}:[0-9a-f]{8}\s+(\S+)\s+([0-9a-f]{16})\s", line):
            if int(m[2], 16) > base:
                rows.append((int(m[2], 16) - base, m[1]))
    return stamp, sorted(rows)


def plain(name):
    """A C++ name as written in the source (Windows); as it is elsewhere."""
    if name.startswith("?") and sys.platform == "win32":
        out = ctypes.create_string_buffer(2000)
        if ctypes.windll.dbghelp.UnDecorateSymbolName(name.encode(), out, 2000, 0x1000):   # the name only
            return out.value.decode(errors="replace")
    return name


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("record")
    p.add_argument("--map", type=Path)
    a = p.parse_args()
    text = sys.stdin.read() if a.record == "-" else Path(a.record).read_text(encoding="utf-8")
    head = re.search(r"^TorchOfBuilding (\S+) ([0-9a-f]{8}|linux)\s*$", text, re.M)
    if not head:
        sys.exit("no crash record in this text")
    if head[2] == "linux":
        sys.exit("a Linux record: use addr2line on that release's program")
    path = a.map or ROOT / "dist" / "symbols" / f"TorchOfBuilding-{head[1]}.map"
    if not path.exists():
        sys.exit(f"no map file {path}")
    stamp, rows = read_map(path)
    if int(stamp or "0", 16) != int(head[2], 16):
        sys.exit(f"{path.name} is of another build (link time {stamp}, the record's {head[2]})")
    starts = [r for r, _ in rows]
    first = True
    for line in text[head.start():].splitlines():
        frame = re.fullmatch(r"\s*(\S+\.exe)\+0x([0-9a-f]+)\s*", line)
        if not frame:
            if line.startswith("```"):
                break
            print(line)
            first = first and not re.search(r"\+0x[0-9a-f]+\s*$", line)
            continue
        rva = int(frame[2], 16)
        # A caller's address is the one after its call, which can be the next function's start.
        i = bisect.bisect_right(starts, rva if first else rva - 1) - 1
        first = False
        print(f"{line.strip():<36} {plain(rows[i][1])} +0x{rva - rows[i][0]:x}" if i >= 0 else line)


if __name__ == "__main__":
    main()
