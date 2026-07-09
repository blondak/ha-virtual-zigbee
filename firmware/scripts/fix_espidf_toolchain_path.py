from __future__ import annotations

import os
from pathlib import Path

Import("env")  # type: ignore[name-defined]


def log(message: str) -> None:
    print(f"[toolchain] {message}")


def prepend_path(path: Path) -> None:
    if not path.exists():
        log(f"skip missing path: {path}")
        return

    env.PrependENVPath("PATH", str(path))  # type: ignore[name-defined]
    log(f"PATH += {path}")


platform = env.PioPlatform()  # type: ignore[name-defined]
toolchain_dir = platform.get_package_dir("toolchain-riscv32-esp")

if toolchain_dir:
    root = Path(toolchain_dir)
    prepend_path(root / "bin")
    prepend_path(root / "riscv32-esp-elf" / "bin")

    # Some pioarduino ESP-IDF 5.5.x toolchain packages place unprefixed
    # helpers used by GCC, such as `as`, under the target sysroot bin dir.
    prepend_path(root / "riscv32-esp-elf" / "riscv32-esp-elf" / "bin")
else:
    log("toolchain-riscv32-esp package not found")
