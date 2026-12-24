"""Stand-in for OpenWrt uci with the commands of the root helper. It keeps
staged changes apart from the files, as the real one does. The guest test in
openwrt/lab uses the real program."""
import json
import re
import sys
import zlib
from pathlib import Path

ROOT = Path(sys.argv[1])


def quote(value):
    return "'" + value.replace("'", "'\\''") + "'"


def load(name):
    sections = []
    for line in (ROOT / "config" / name).read_text().splitlines():
        word = line.split(None, 2)
        if word and word[0] == "config":
            sections.append([word[1], line.split("'")[1] if "'" in line else "", {}])
        elif word and word[0] in ("option", "list"):
            value = re.sub(r"'\\''", "'", word[2])[1:-1]
            if word[0] == "option":
                sections[-1][2][word[1]] = value
            else:
                sections[-1][2].setdefault(word[1], []).append(value)
    # As in libuci, the name of an anonymous section depends on its options.
    for i, one in enumerate(sections):
        one[1] = one[1] or f"cfg{i:02x}{zlib.crc32(repr(one[2]).encode()) & 0xffff:04x}"
    staged = ROOT / "staged" / name
    for section, option, value in json.loads(staged.read_text()) if staged.exists() else []:
        if option is None:  # A new section, or the same type for one that exists.
            old = next((s for s in sections if s[1] == section), None)
            if old:
                old[0] = value
            else:
                sections.append([value, section, {}])
            continue
        if option == "":  # The whole section goes.
            sections = [s for s in sections if s[1] != section]
            continue
        options = next(s for s in sections if s[1] == section)[2]
        if value is None:
            del options[option]
        elif isinstance(value, list):
            options.setdefault(option, []).extend(value)
        else:
            options[option] = value
    return sections


def stage(name, change):
    path = ROOT / "staged" / name
    path.write_text(json.dumps((json.loads(path.read_text()) if path.exists() else []) + [change]))


def commit(name):
    out = ""
    for kind, section, options in load(name):
        out += f"config {kind}" + ("" if section.startswith("cfg") else f" '{section}'") + "\n"
        for key, value in options.items():
            for one in value if isinstance(value, list) else [value]:
                out += f"\t{'list' if isinstance(value, list) else 'option'} {key} {quote(one)}\n"
        out += "\n"
    if not (ROOT / "broken").exists():
        (ROOT / "config" / name).write_text(out)
        (ROOT / "staged" / name).unlink(missing_ok=True)


def main():
    flags = [a for a in sys.argv[2:] if a in ("-q", "-X")]
    command, *rest = [a for a in sys.argv[2:] if a not in flags]
    if command == "batch":
        for line in sys.stdin.read().splitlines():
            action, target = line.split(" ", 1)
            if action == "commit":
                commit(target)
                continue
            key, _, value = target.partition("=")
            if key.count(".") == 1:
                stage(key.split(".")[0], [key.split(".")[1], "" if action == "delete" else None, value])
                continue
            value = None if action == "delete" else re.fullmatch("'([^']*)'", value)[1]
            stage(key.split(".")[0], [*key.split(".")[1:], [value] if action == "add_list" else value])
    elif command == "changes":
        if (ROOT / "staged" / rest[0]).exists():
            print(rest[0] + ".x.y='z'")
    elif command == "revert":
        (ROOT / "staged" / rest[0]).unlink(missing_ok=True)
    elif command == "get":
        name, section, *option = rest[0].split(".")
        option = option[0] if option else ""
        for one in load(name):
            if one[1] == section and not option:
                return print(one[0])
            if one[1] == section and isinstance(one[2].get(option), str):
                return print(one[2][option])
        return 1
    elif command == "show" and "." not in rest[0]:
        for kind, section, options in load(rest[0]):
            print(f"{rest[0]}.{section}={kind}")
            for key, value in options.items():
                print(f"{rest[0]}.{section}.{key}=" + " ".join(map(quote, value if isinstance(value, list) else [value])))
    elif command == "show":
        name, kind, index, wanted = re.fullmatch(r"(\w+)\.(?:@([\w-]+)\[(\d+)\]|(\w+))", rest[0]).groups()
        found = [s for s in load(name) if s[0] == kind or (wanted and s[1] == wanted)]
        if int(index or 0) >= len(found):
            return 1
        kind, section, options = found[int(index or 0)]
        print(f"{name}.{section}={kind}")
        for key, value in options.items():
            print(f"{name}.{section}.{key}=" + " ".join(map(quote, value if isinstance(value, list) else [value])))
    else:
        return 1


sys.exit(main())
