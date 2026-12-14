"""Flash used per source file, from the linker map (only what the linker kept, after --gc-sections):

    python3 matchet/tools/flash_by_file.py build/H.map build/H.bin

Counts .text, .rodata and .data (whose starting values are stored in flash) by object file, and checks
the total against the .bin's size so a misread map shows up as a mismatch, not as a wrong number.
"""
import re
import sys
from collections import Counter
from pathlib import Path

SECTION = re.compile(r"^ (\.(?:text|rodata|data)\S*)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S+)$", re.M)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: flash_by_file.py <file.map> <file.bin>", file=sys.stderr)
        return 2
    text = Path(sys.argv[1]).read_text(errors="replace")
    kept = text.split("Linker script and memory map", 1)[1]  # before it: the discarded sections
    sizes = Counter()
    for name, address, size, source in SECTION.findall(kept):
        if int(address, 16) == 0 and name.startswith(".data"):
            continue
        sizes[Path(source.split("(")[0]).name] += int(size, 16)
    total, binary = sum(sizes.values()), Path(sys.argv[2]).stat().st_size
    for source, size in sizes.most_common(30):
        print(f"{size:7d}  {source}")
    print(f"{total:7d}  counted; {binary} in {sys.argv[2]} ({binary - total:+d} not counted: padding, vectors)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
