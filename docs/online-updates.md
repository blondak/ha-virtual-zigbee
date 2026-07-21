# Signed Online Firmware Updates

The P4 can check and install two release channels without a GitHub API token:

- `stable` is published only for Git tags matching `v*`.
- `beta` is published for every commit pushed to `main`.

GitHub Releases stores versioned firmware assets. GitHub Pages exposes the
fixed channel manifests:

```text
https://blondak.github.io/ha-virtual-zigbee/updates/stable.json
https://blondak.github.io/ha-virtual-zigbee/updates/beta.json
```

The workflow is defined in
`.github/workflows/firmware-releases.yml`. Beta releases are named
`beta-<short-sha>` and the newest 15 are retained. Stable releases keep the
source tag name, for example `v0.2.1`.

## One-time repository setup

1. Add the locally generated private key as the Actions secret
   `UPDATE_MANIFEST_SIGNING_KEY_PEM`:

   ```sh
   gh secret set UPDATE_MANIFEST_SIGNING_KEY_PEM \
     < .secrets/update-manifest-private-key.pem
   ```

2. In GitHub repository Settings, enable Pages with **GitHub Actions** as the
   source.
3. Allow GitHub Actions to create Releases and deploy Pages. The workflow
   requests `contents: write`, `pages: write`, and `id-token: write`.
4. Keep `.secrets/update-manifest-private-key.pem` offline and backed up. It is
   ignored by Git and must never be committed.
5. Enable immutable releases in repository settings for stable release assets
   when the repository plan supports it.

The public key compiled into P4 is
`firmware/p4/keys/update-manifest-public-key.pem`. The private key in
`.secrets/` and the GitHub Actions secret must match this public key.

## Publishing

Push to `main` to publish a beta build. The beta base version comes from the
root `VERSION` file and should be moved to the next planned release before beta
testing starts. Local builds use `<VERSION>-0.local+YYYYMMDD.HHMMSS`, which has
lower SemVer precedence than alpha, beta, release-candidate and stable builds
of the same base version. After publishing a stable tag, bump `VERSION` before
the next push to `main`; otherwise that beta would correctly be treated as a
downgrade from the stable release.

Publish stable firmware with an annotated or signed tag:

```sh
git tag -s v0.2.1 -m "Zigbee Mirror 0.2.1"
git push origin v0.2.1
```

The stable tag is authoritative for the stable firmware version. The workflow
runs native tests and the complete desktop/mobile Playwright suite before it
builds both firmware images. It creates the Release first and deploys the
channel manifest only after all assets and their signed hashes are available.

## Manifest and verification

The published JSON is an envelope containing:

- `manifestVersion: 1`
- `algorithm: ECDSA-P256-SHA256`
- a base64-encoded canonical JSON payload
- a base64-encoded DER ECDSA signature

The signed payload contains the channel, bundle version, commit, publication
time, protocol version, release notes, and P4/H2 URL, size and SHA-256. P4
rejects an invalid signature, a channel mismatch, non-HTTPS URLs, unsupported
schema/protocol versions, mismatched component versions and downgrade attempts.
Every image is SHA-256 checked while it is streamed to its OTA target.

Advanced/Debug UI mode exposes an explicit forced installation for recovery
and testing. It may reinstall or downgrade both components to the selected
signed manifest, but all signature, channel, transport, size, SHA-256 and
post-boot health checks remain mandatory.

Release tooling can be tested locally without building firmware:

```sh
python3 firmware/scripts/generate_update_manifest.py --help
python3 firmware/scripts/verify_update_manifest.py --help
```

## Installation transaction

1. P4 downloads and verifies the selected channel manifest over HTTPS.
2. If needed, it streams H2 firmware over the resident UART OTA agent.
3. H2 validates the image/hash, restarts and must report the target version.
4. Only after H2 succeeds does P4 stream its own image to the inactive OTA
   partition, validate it, select it for boot and restart.
5. P4 marks the new image valid after its core runtime, Ethernet initialization
   and HTTP supervisor have started.

Automatic checks run once per day and never install firmware automatically.
Installation always requires an authenticated Web UI confirmation. Local P4
and H2 file uploads remain available for recovery.

Rollback support is enabled in the new P4 and H2 bootloader configuration.
Each board with an older bootloader must receive a full factory flash once;
an application-only OTA cannot replace a bootloader.

## Security boundary

The signed manifest authorizes online artifacts and protects their hashes even
if the hosting path is changed. HTTPS also protects transport. This does not
enable hardware Secure Boot or flash encryption. An attacker with physical
flash access, the Web UI admin password, or the manifest private key remains
inside the trust boundary. ESP Secure Boot should be treated as a separate
deployment mode because it changes recovery and local upload procedures.

Key rotation requires a staged release: first deploy P4 firmware that trusts
the replacement public key, then switch the CI signing secret. Do not replace
the signing key and embedded public key in the same online-only release.
