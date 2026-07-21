#!/usr/bin/env python3
from __future__ import annotations

import argparse
import base64
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Verify a signed Zigbee Mirror update manifest")
    parser.add_argument("manifest", type=Path)
    parser.add_argument("--public-key", type=Path, required=True)
    parser.add_argument("--p4-image", type=Path)
    parser.add_argument("--h2-image", type=Path)
    return parser.parse_args()


def verify_artifact(payload: dict[str, object], name: str, image: Path | None) -> None:
    if image is None:
        return
    metadata = payload[name]
    if not isinstance(metadata, dict):
        raise ValueError(f"missing {name} artifact metadata")
    content = image.read_bytes()
    if metadata.get("size") != len(content):
        raise ValueError(f"{name} artifact size does not match the manifest")
    if metadata.get("sha256") != hashlib.sha256(content).hexdigest():
        raise ValueError(f"{name} artifact SHA-256 does not match the manifest")


def main() -> int:
    args = parse_args()
    envelope = json.loads(args.manifest.read_text(encoding="utf-8"))
    if envelope.get("manifestVersion") != 1 or envelope.get("algorithm") != "ECDSA-P256-SHA256":
        raise ValueError("unsupported update manifest envelope")
    payload = base64.b64decode(envelope["payload"], validate=True)
    signature = base64.b64decode(envelope["signature"], validate=True)

    with tempfile.TemporaryDirectory(prefix="zigbee-mirror-verify-") as temp_dir:
        payload_path = Path(temp_dir) / "payload.json"
        signature_path = Path(temp_dir) / "signature.der"
        payload_path.write_bytes(payload)
        signature_path.write_bytes(signature)
        subprocess.run(
            [
                "openssl",
                "dgst",
                "-sha256",
                "-verify",
                str(args.public_key),
                "-signature",
                str(signature_path),
                str(payload_path),
            ],
            check=True,
        )

    payload_data = json.loads(payload)
    verify_artifact(payload_data, "p4", args.p4_image)
    verify_artifact(payload_data, "h2", args.h2_image)
    print(f"verified {payload_data['channel']} manifest {payload_data['bundleVersion']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
