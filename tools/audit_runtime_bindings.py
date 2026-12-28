"""Check a previous bindings.ini against Mandy defaults before copying it.

Read-only. This checks keyboard ownership, not pad layout, controller chords,
the title's own context switching or user-chosen trainer remaps.
"""
from __future__ import annotations
import argparse
from pathlib import Path


OWNERS = {
    "F2": "equip", "F3": "performance alias", "F4": "trainer", "F5": "on foot",
    "F6": "cursor", "F7": "first person", "F8": "auto-center", "F9": "performance",
    "F10": "settings", "F11": "teleport", "F12": "charge", "O": "grab",
    "U": "throw", "N": "pull", "PAGEUP": "farther", "PAGEDOWN": "closer",
    "Y": "details and dash", "SEMICOLON": "slam", "QUOTE": "push",
}
ALIASES = {"PGUP": "PAGEUP", "PGDN": "PAGEDOWN", "PGDOWN": "PAGEDOWN", "APOSTROPHE": "QUOTE"}


def audit(text: str) -> tuple[int, list[str]]:
    conflicts = []
    rows = 0
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.partition("#")[0].partition(";")[0].strip()
        if not line or (line.startswith("[") and line.endswith("]")):
            continue
        name, sep, value = line.partition("=")
        action = name.strip()
        if not sep or not action:
            conflicts.append(f"Line {number} needs review because it is not an assignment")
            continue
        rows += 1
        for part in value.split(","):
            key = part.strip().upper()
            key = ALIASES.get(key, key)
            if key in OWNERS and not (key == "N" and action.casefold() == "horn"):
                conflicts.append(f"Line {number} assigns {key} to {action}, overlapping {OWNERS[key]}")
    if not rows:
        conflicts.append("No settings found")
    return rows, conflicts


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("bindings", type=Path)
    args = parser.parse_args()
    if args.bindings.stat().st_size > 1024 * 1024:
        parser.error("Use a bindings.ini under 1 MiB")
    rows, conflicts = audit(args.bindings.read_text(encoding="utf-8-sig"))
    print(f"Checked {rows} rows against default keyboard shortcuts. {len(conflicts)} require review.")
    for issue in conflicts:
        print(issue)
    return int(bool(conflicts))


if __name__ == "__main__":
    raise SystemExit(main())
