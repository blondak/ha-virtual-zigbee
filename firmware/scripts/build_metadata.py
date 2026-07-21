from __future__ import annotations

from datetime import datetime
import os
from pathlib import Path

Import("env")  # type: ignore[name-defined]


def project_option(name: str, default: str) -> str:
    value = env.GetProjectOption(name, default)  # type: ignore[name-defined]
    return str(value).strip() or default


def stringify(value: str) -> str:
    return env.StringifyMacro(value)  # type: ignore[name-defined]


project_dir = Path(env.subst("$PROJECT_DIR"))  # type: ignore[name-defined]
version_file = project_dir.parents[1] / "VERSION"
version_file_value = version_file.read_text(encoding="utf-8").strip() if version_file.exists() else project_option("custom_firmware_version", "0.1.0")
base_version = os.environ.get("ZM_FIRMWARE_BASE_VERSION", "").strip() or version_file_value
now = datetime.now().astimezone()

build_date = now.strftime("%Y-%m-%d")
build_time = now.strftime("%H:%M:%S")
build_compact = now.strftime("%Y%m%d.%H%M%S")
build_timestamp = now.isoformat(timespec="seconds")
full_version = os.environ.get("ZM_FIRMWARE_VERSION", "").strip() or f"{base_version}-0.local+{build_compact}"

(project_dir / "version.txt").write_text(full_version + "\n", encoding="utf-8")

env.Append(  # type: ignore[name-defined]
    CPPDEFINES=[
        ("ZM_FIRMWARE_BASE_VERSION", stringify(base_version)),
        ("ZM_FIRMWARE_VERSION", stringify(full_version)),
        ("ZM_BUILD_DATE", stringify(build_date)),
        ("ZM_BUILD_TIME", stringify(build_time)),
        ("ZM_BUILD_TIMESTAMP", stringify(build_timestamp)),
        ("ZM_BUILD_COMPACT", stringify(build_compact)),
    ]
)

print(f"[metadata] PROJECT_VER={full_version}")
print(f"[metadata] ZM_BUILD_TIMESTAMP={build_timestamp}")
