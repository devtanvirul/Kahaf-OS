"""The internet device that the panel must find on the machine of the test."""
from pathlib import Path


def internet():
    rows = [line.split() for line in Path("/proc/net/route").read_text().splitlines()[1:]]
    lines = [(int(r[6]), r[0]) for r in rows if r[1] == r[7] == "00000000" and int(r[3], 16) & 0x201 == 1 and not r[0].startswith("zt")]
    return min(lines, key=lambda one: one[0])[1] if lines else ""
