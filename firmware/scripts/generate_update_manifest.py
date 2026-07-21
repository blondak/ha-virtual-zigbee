#!/usr/bin/env python3
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import subprocess
import tempfile
from datetime import datetime, timezone
from pathlib import Path


def artifact(path: Path, url: str, version: str) -> dict[str, object]:
    content = path.read_bytes()
    return {
        "version": version,
        "url": url,
        "size": len(content),
        "sha256": hashlib.sha256(content).hexdigest(),
    }


def sign_payload(payload: bytes, private_key: Path) -> bytes:
    with tempfile.TemporaryDirectory(prefix="zigbee-mirror-sign-") as temp_dir:
        payload_path = Path(temp_dir) / "payload.json"
        signature_path = Path(temp_dir) / "signature.der"
        payload_path.write_bytes(payload)
        subprocess.run(
            [
                "openssl",
                "dgst",
                "-sha256",
                "-sign",
                str(private_key),
                "-out",
                str(signature_path),
                str(payload_path),
            ],
            check=True,
        )
        return signature_path.read_bytes()


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Create a signed Zigbee Mirror update manifest")
    parser.add_argument("--channel", choices=("stable", "beta"), required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--commit", required=True)
    parser.add_argument("--release-base-url", required=True)
    parser.add_argument("--p4-image", type=Path, required=True)
    parser.add_argument("--h2-image", type=Path, required=True)
    parser.add_argument("--private-key", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--published-at", default="")
    parser.add_argument("--release-notes", default="")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    published_at = args.published_at or datetime.now(timezone.utc).isoformat(timespec="seconds").replace("+00:00", "Z")
    base_url = args.release_base_url.rstrip("/")
    payload_data = {
        "schemaVersion": 1,
        "channel": args.channel,
        "bundleVersion": args.version,
        "commit": args.commit,
        "publishedAt": published_at,
        "protocolVersion": 1,
        "releaseNotes": args.release_notes,
        "p4": artifact(args.p4_image, f"{base_url}/firmware.p4.bin", args.version),
        "h2": artifact(args.h2_image, f"{base_url}/firmware.h2.bin", args.version),
    }
    payload = json.dumps(payload_data, ensure_ascii=True, separators=(",", ":"), sort_keys=True).encode("utf-8")
    signature = sign_payload(payload, args.private_key)
    envelope = {
        "manifestVersion": 1,
        "algorithm": "ECDSA-P256-SHA256",
        "payload": base64.b64encode(payload).decode("ascii"),
        "signature": base64.b64encode(signature).decode("ascii"),
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(envelope, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
