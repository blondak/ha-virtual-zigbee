#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import os
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path


DEFAULT_EXCLUDED_DIRS = {
    ".build-cache",
    ".generated",
    ".git",
    ".pio",
    "dist",
    "managed_components",
    "node_modules",
}

DEFAULT_EXCLUDED_FILES = {
    "version.txt",
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Run a build command only when selected input files changed."
    )
    parser.add_argument("--name", required=True, help="short build name used in log output")
    parser.add_argument("--stamp", required=True, help="path to the fingerprint stamp file")
    parser.add_argument("--root", default=".", help="repository root for relative paths")
    parser.add_argument("--input", action="append", default=[], help="input file or directory")
    parser.add_argument("--output", action="append", default=[], help="required output file")
    parser.add_argument("--force", action="store_true", help="always run the build command")
    parser.add_argument("command", nargs=argparse.REMAINDER, help="build command after --")
    args = parser.parse_args()
    if args.command and args.command[0] == "--":
        args.command = args.command[1:]
    if not args.command:
        parser.error("missing build command after --")
    return args


def is_excluded(path: Path) -> bool:
    if path.name in DEFAULT_EXCLUDED_FILES:
        return True
    return any(part in DEFAULT_EXCLUDED_DIRS for part in path.parts)


def iter_input_files(root: Path, inputs: list[str]) -> list[Path]:
    files: list[Path] = []
    for raw_input in inputs:
        input_path = (root / raw_input).resolve()
        if not input_path.exists():
            continue
        if input_path.is_file():
            if not is_excluded(input_path.relative_to(root)):
                files.append(input_path)
            continue
        for path in input_path.rglob("*"):
            if not path.is_file():
                continue
            rel_path = path.relative_to(root)
            if is_excluded(rel_path):
                continue
            files.append(path)
    return sorted(set(files))


def file_digest(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def fingerprint(root: Path, inputs: list[str], command: list[str]) -> dict[str, object]:
    files = iter_input_files(root, inputs)
    entries = []
    for path in files:
        rel_path = path.relative_to(root).as_posix()
        entries.append(
            {
                "path": rel_path,
                "sha256": file_digest(path),
            }
        )

    payload: dict[str, object] = {
        "version": 1,
        "command": command,
        "inputs": sorted(inputs),
        "files": entries,
    }
    payload_json = json.dumps(payload, sort_keys=True, separators=(",", ":"))
    return {
        "fingerprint": hashlib.sha256(payload_json.encode("utf-8")).hexdigest(),
        "fileCount": len(entries),
    }


def load_stamp(path: Path) -> dict[str, object] | None:
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except (FileNotFoundError, json.JSONDecodeError):
        return None


def outputs_exist(root: Path, outputs: list[str]) -> bool:
    if not outputs:
        return True
    return all((root / output).exists() for output in outputs)


def write_stamp(path: Path, state: dict[str, object]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    state = {
        **state,
        "updatedAt": datetime.now(timezone.utc).isoformat(timespec="seconds"),
    }
    path.write_text(json.dumps(state, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def main() -> int:
    args = parse_args()
    root = Path(args.root).resolve()
    stamp_path = (root / args.stamp).resolve()
    state = fingerprint(root, args.input, args.command)
    previous = load_stamp(stamp_path)

    changed = previous is None or previous.get("fingerprint") != state["fingerprint"]
    missing_outputs = not outputs_exist(root, args.output)
    if not args.force and not changed and not missing_outputs:
        print(
            f"[build-cache] {args.name}: unchanged; "
            f"skipping build ({state['fileCount']} input files)"
        )
        return 0

    reasons: list[str] = []
    if args.force:
        reasons.append("forced")
    if changed:
        reasons.append("inputs changed")
    if missing_outputs:
        reasons.append("outputs missing")
    print(
        f"[build-cache] {args.name}: running build "
        f"({', '.join(reasons)}; {state['fileCount']} input files)"
    )

    completed = subprocess.run(args.command, cwd=str(root), env=os.environ.copy())
    if completed.returncode != 0:
        return completed.returncode

    write_stamp(stamp_path, state)
    return 0


if __name__ == "__main__":
    sys.exit(main())
