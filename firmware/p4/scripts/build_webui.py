from __future__ import annotations

import mimetypes
import os
import re
import shutil
import subprocess
from pathlib import Path


try:
    Import("env")  # type: ignore[name-defined]
except NameError:
    env = None


def log(message: str) -> None:
    print(f"[webui] {message}")


def toolchain_log(message: str) -> None:
    print(f"[toolchain] {message}")


def prepend_toolchain_path(path: Path) -> None:
    if not path.exists():
        toolchain_log(f"skip missing path: {path}")
        return

    if env is not None:
        env.PrependENVPath("PATH", str(path))  # type: ignore[attr-defined]

    current_path = os.environ.get("PATH", "")
    path_text = str(path)
    if path_text not in current_path.split(os.pathsep):
        os.environ["PATH"] = path_text + os.pathsep + current_path

    toolchain_log(f"PATH += {path}")


def fix_espidf_toolchain_path() -> None:
    if env is None:
        return

    platform = env.PioPlatform()  # type: ignore[attr-defined]
    toolchain_dir = platform.get_package_dir("toolchain-riscv32-esp")
    if not toolchain_dir:
        toolchain_log("toolchain-riscv32-esp package not found")
        return

    root = Path(toolchain_dir)
    prepend_toolchain_path(root / "bin")
    prepend_toolchain_path(root / "riscv32-esp-elf" / "bin")
    prepend_toolchain_path(root / "riscv32-esp-elf" / "riscv32-esp-elf" / "bin")


def run(command: list[str], cwd: Path) -> None:
    log(" ".join(command))
    subprocess.run(command, cwd=str(cwd), check=True)


def c_identifier(value: str) -> str:
    safe = re.sub(r"[^A-Za-z0-9_]", "_", value)
    if not safe or safe[0].isdigit():
        safe = f"_{safe}"
    return safe


def bytes_literal(data: bytes) -> str:
    if not data:
        return ""

    lines: list[str] = []
    for offset in range(0, len(data), 16):
        chunk = data[offset : offset + 16]
        lines.append("    " + ", ".join(f"0x{byte:02x}" for byte in chunk))
    return ",\n".join(lines)


def content_type(path: Path) -> str:
    guessed, _ = mimetypes.guess_type(path.name)
    if guessed == "text/javascript":
        return "application/javascript"
    return guessed or "application/octet-stream"


def ensure_fallback_dist(dist_dir: Path) -> None:
    dist_dir.mkdir(parents=True, exist_ok=True)
    (dist_dir / "index.html").write_text(
        "<!doctype html><html><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        "<title>Zigbee Mirror</title></head><body>"
        "<main><h1>Zigbee Mirror</h1>"
        "<p>Web UI build was skipped. Build web/p4 before flashing production firmware.</p>"
        "</main></body></html>",
        encoding="utf-8",
    )


def build_webui(web_dir: Path, dist_dir: Path) -> None:
    skip = os.environ.get("ZM_SKIP_WEBUI_BUILD", "").lower() in {"1", "true", "yes"}
    if skip:
        log("ZM_SKIP_WEBUI_BUILD is set; using existing dist or fallback page")
        if not (dist_dir / "index.html").exists():
            ensure_fallback_dist(dist_dir)
        return

    npm = shutil.which("npm")
    if npm is None:
        raise RuntimeError("npm was not found; install Node.js/npm or set ZM_SKIP_WEBUI_BUILD=1 for a fallback page")

    node_modules = web_dir / "node_modules"
    if not node_modules.exists():
        install_command = [npm, "ci", "--no-audit", "--no-fund"] if (web_dir / "package-lock.json").exists() else [npm, "install", "--no-audit", "--no-fund"]
        run(install_command, web_dir)

    run([npm, "run", "build"], web_dir)

    if not (dist_dir / "index.html").exists():
        raise RuntimeError("web UI build did not produce dist/index.html")


def generate_assets(dist_dir: Path, generated_dir: Path) -> None:
    generated_dir.mkdir(parents=True, exist_ok=True)
    header_path = generated_dir / "web_assets.h"
    source_path = generated_dir / "web_assets.cpp"

    files = sorted(path for path in dist_dir.rglob("*") if path.is_file())
    if not files:
        raise RuntimeError(f"no files found in {dist_dir}")

    header_path.write_text(
        """#pragma once

#include <cstddef>
#include <cstdint>

namespace web_assets {

struct Asset {
    const char *path;
    const char *content_type;
    const uint8_t *data;
    size_t size;
};

const Asset *find(const char *path);
const Asset *all();
size_t count();

} // namespace web_assets
""",
        encoding="utf-8",
    )

    arrays: list[str] = []
    table_entries: list[str] = []
    for index, path in enumerate(files):
        route = "/" + path.relative_to(dist_dir).as_posix()
        symbol = c_identifier(f"asset_{index}_{route}")
        data = path.read_bytes()
        arrays.append(
            f"const uint8_t {symbol}[] = {{\n{bytes_literal(data)}\n}};\n"
        )
        table_entries.append(
            f'    {{"{route}", "{content_type(path)}", {symbol}, sizeof({symbol})}},'
        )

    source_path.write_text(
        """#include "web_assets.h"

#include <cstring>

namespace web_assets {
namespace {

"""
        + "\n".join(arrays)
        + "\nconst Asset kAssets[] = {\n"
        + "\n".join(table_entries)
        + "\n};\n\n"
        + """} // namespace

const Asset *find(const char *path)
{
    if (path == nullptr || path[0] == '\\0' || std::strcmp(path, "/") == 0) {
        path = "/index.html";
    }

    for (const auto &asset : kAssets) {
        if (std::strcmp(asset.path, path) == 0) {
            return &asset;
        }
    }

    return nullptr;
}

const Asset *all()
{
    return kAssets;
}

size_t count()
{
    return sizeof(kAssets) / sizeof(kAssets[0]);
}

} // namespace web_assets
""",
        encoding="utf-8",
    )

    log(f"embedded {len(files)} web asset(s) from {dist_dir}")


def main() -> tuple[Path, Path]:
    if env is not None:
        project_dir = Path(env.subst("$PROJECT_DIR")).resolve()  # type: ignore[name-defined]
    else:
        project_dir = Path(__file__).resolve().parents[1]

    fix_espidf_toolchain_path()

    repo_root = project_dir.parents[1]
    web_dir = repo_root / "web" / "p4"
    dist_dir = web_dir / "dist"
    generated_dir = project_dir / ".generated" / "web_assets"

    build_webui(web_dir, dist_dir)
    generate_assets(dist_dir, generated_dir)

    if env is not None:
        env.Append(CPPPATH=[str(generated_dir)])  # type: ignore[attr-defined]
        env.BuildSources("$BUILD_DIR/web_assets", str(generated_dir))  # type: ignore[attr-defined]

    return dist_dir, generated_dir


main()

if __name__ == "__main__":
    pass
