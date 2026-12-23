#!/usr/bin/env python3
"""Explain every changed file of an image by the package that it belongs to.

OpenWrt keeps repairing the packages of a release, and its image builder takes
the present ones, whose signatures it checks. So a program may differ from the
official image, with a later version of its package or, printed here, as another
build of the same version. Drivers and start files may not differ at all.
Usage: image_files.py OUR_DATABASE OFFICIAL_DATABASE CHANGED_FILES
"""
import sys
from pathlib import Path

# Written while an image is put together. They belong to no package version.
GENERATED = {"etc/apk/world", "etc/group", "etc/passwd", "etc/shadow"}
# Start, upgrade and drivers must stay the official ones.
FIXED = ("lib/modules/", "lib/firmware/", "lib/preinit/", "lib/upgrade/", "etc/board.d/")


def read(path):
    versions, owners = {}, {}
    name = folder = ""
    for line in Path(path).read_text().splitlines():
        kind, value = line[:2], line[2:]
        if kind == "P:":
            name = value
        elif kind == "V:":
            versions[name] = value
        elif kind == "F:":
            folder = value
        elif kind == "R:":
            owners[f"{folder}/{value}".lstrip("/")] = name
    return versions, owners


ours, owners = read(sys.argv[1])
theirs, _ = read(sys.argv[2])
assert len(theirs) > 100 and len(owners) > 500
print("Packages with a later version than in the official image:")
for one in sorted(ours.keys() & theirs.keys()):
    if ours[one] != theirs[one]:
        print(f"  {one} {theirs[one]} -> {ours[one]}")
print("Packages that only this image has:", " ".join(sorted(ours.keys() - theirs.keys())))
gone = sorted(theirs.keys() - ours.keys())
print("Packages that only the official image has:", " ".join(gone) or "none")
bad = [f"package {one} is missing" for one in gone]
for one in Path(sys.argv[3]).read_text().splitlines():
    if one in GENERATED or one.startswith("lib/apk/"):
        continue
    owner = owners.get(one)
    if one.startswith(FIXED):
        bad.append(f"{one} must stay the official file")
    elif owner is None:
        bad.append(f"{one} belongs to no package")
    elif ours[owner] == theirs.get(owner):
        print(f"Same version, built again: {one} of {owner} {ours[owner]}")
print("\n".join(bad) or "PASS every changed file comes from a package of OpenWrt, drivers and start files are the official ones")
sys.exit(bool(bad))
