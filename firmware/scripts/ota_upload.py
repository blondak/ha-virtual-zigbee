#!/usr/bin/env python3
import argparse
import getpass
import json
import os
import ssl
import sys
import urllib.error
import urllib.parse
import urllib.request
from http.cookiejar import CookieJar
from pathlib import Path


class OtaUploadError(RuntimeError):
    pass


class HttpRequestError(OtaUploadError):
    def __init__(self, message: str, status_code: int, detail: str) -> None:
        super().__init__(message)
        self.status_code = status_code
        self.detail = detail


def decode_body(body: bytes) -> str:
    try:
        return body.decode("utf-8", errors="replace")
    except Exception:
        return repr(body)


def api_url(base_url: str, path: str) -> str:
    return urllib.parse.urljoin(base_url.rstrip("/") + "/", path.lstrip("/"))


def make_opener(insecure_tls: bool) -> urllib.request.OpenerDirector:
    handlers = [urllib.request.HTTPCookieProcessor(CookieJar())]
    if insecure_tls:
        context = ssl._create_unverified_context()
        handlers.append(urllib.request.HTTPSHandler(context=context))
    return urllib.request.build_opener(*handlers)


def request(
    opener: urllib.request.OpenerDirector,
    url: str,
    *,
    method: str = "GET",
    headers: dict[str, str] | None = None,
    data: bytes | None = None,
    timeout: float = 600.0,
) -> bytes:
    req = urllib.request.Request(url, data=data, headers=headers or {}, method=method)
    try:
        with opener.open(req, timeout=timeout) as response:
            return response.read()
    except urllib.error.HTTPError as err:
        detail = decode_body(err.read()).strip()
        message = f"{method} {url} failed ({err.code})"
        if detail:
            message += f": {detail}"
        raise HttpRequestError(message, err.code, detail) from err
    except urllib.error.URLError as err:
        raise OtaUploadError(f"{method} {url} failed: {err.reason}") from err


def json_request(
    opener: urllib.request.OpenerDirector,
    url: str,
    *,
    method: str = "GET",
    headers: dict[str, str] | None = None,
    data: bytes | None = None,
    timeout: float = 600.0,
) -> dict:
    body = request(opener, url, method=method, headers=headers, data=data, timeout=timeout)
    try:
        payload = json.loads(decode_body(body))
    except json.JSONDecodeError as err:
        raise OtaUploadError(f"{method} {url} returned invalid JSON: {decode_body(body)}") from err
    if not isinstance(payload, dict):
        raise OtaUploadError(f"{method} {url} returned non-object JSON")
    return payload


def prompt_password(prompt: str = "P4 UI password: ") -> str:
    password = getpass.getpass(prompt)
    if not password:
        raise OtaUploadError("P4 UI password is required")
    return password


def resolve_password(cli_password: str | None) -> tuple[str, bool]:
    password = cli_password or os.environ.get("OTA_PASSWORD") or os.environ.get("PASSWORD") or ""
    if not password:
        return prompt_password(), sys.stdin.isatty()
    return password, False


def login(opener: urllib.request.OpenerDirector, base_url: str, password: str, timeout: float) -> str:
    status_url = api_url(base_url, "/api/auth/status")
    status = json_request(opener, status_url, timeout=timeout)
    if not status.get("configured"):
        raise OtaUploadError("P4 auth is not configured yet; set the admin password in the web UI first")

    login_url = api_url(base_url, "/api/auth/login")
    body = json.dumps({"password": password}).encode("utf-8")
    payload = json_request(
        opener,
        login_url,
        method="POST",
        headers={"Content-Type": "application/json"},
        data=body,
        timeout=timeout,
    )
    csrf_token = payload.get("csrfToken")
    if not payload.get("authenticated") or not isinstance(csrf_token, str) or not csrf_token:
        raise OtaUploadError("login succeeded but did not return an authenticated CSRF token")
    return csrf_token


def login_with_retry(
    opener: urllib.request.OpenerDirector,
    base_url: str,
    password: str,
    can_prompt_retry: bool,
    timeout: float,
) -> str:
    max_attempts = 3 if can_prompt_retry else 1
    for attempt in range(1, max_attempts + 1):
        try:
            return login(opener, base_url, password, timeout)
        except HttpRequestError as err:
            if err.status_code != 401 or attempt >= max_attempts:
                raise
            print("Login failed: invalid password", file=sys.stderr)
            password = prompt_password("P4 UI password (retry): ")
    raise OtaUploadError("login failed")


def upload_image(
    opener: urllib.request.OpenerDirector,
    base_url: str,
    *,
    endpoint: str,
    image_path: str,
    firmware_name: str,
    csrf_token: str,
    timeout: float,
) -> None:
    path = Path(image_path)
    if not path.is_file():
        raise OtaUploadError(f"firmware image not found: {path}")

    data = path.read_bytes()
    url = api_url(base_url, endpoint)
    print(f"Uploading {firmware_name} to {url} ({len(data)} bytes)")
    response = request(
        opener,
        url,
        method="POST",
        headers={
            "Content-Type": "application/octet-stream",
            "X-Firmware-Name": firmware_name,
            "X-CSRF-Token": csrf_token,
        },
        data=data,
        timeout=timeout,
    )
    response_text = decode_body(response).strip()
    if response_text:
        print(response_text)
    print(f"Uploaded {firmware_name}")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description="Upload P4/H2 OTA firmware through the authenticated P4 API.")
    parser.add_argument("--base-url", required=True, help="P4 base URL, for example http://192.168.1.50")
    parser.add_argument("--password", help="P4 UI password. If omitted, OTA_PASSWORD/PASSWORD is used or a prompt is shown.")
    parser.add_argument("--h2-image", help="H2 firmware image to upload through /api/firmware/h2")
    parser.add_argument("--p4-image", help="P4 firmware image to upload through /api/ota/p4")
    parser.add_argument("--timeout", type=float, default=float(os.environ.get("OTA_TIMEOUT", "600")), help="socket timeout in seconds")
    parser.add_argument("--insecure", action="store_true", help="disable TLS certificate verification for HTTPS P4 URLs")
    return parser.parse_args()


def main() -> int:
    args = parse_args()
    if not args.h2_image and not args.p4_image:
        raise OtaUploadError("at least one of --h2-image or --p4-image is required")

    opener = make_opener(args.insecure)
    password, can_prompt_retry = resolve_password(args.password)
    csrf_token = login_with_retry(opener, args.base_url, password, can_prompt_retry, args.timeout)

    if args.h2_image:
        upload_image(
            opener,
            args.base_url,
            endpoint="/api/firmware/h2",
            image_path=args.h2_image,
            firmware_name="firmware.h2.bin",
            csrf_token=csrf_token,
            timeout=args.timeout,
        )
    if args.p4_image:
        upload_image(
            opener,
            args.base_url,
            endpoint="/api/ota/p4",
            image_path=args.p4_image,
            firmware_name="firmware.p4.bin",
            csrf_token=csrf_token,
            timeout=args.timeout,
        )
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except OtaUploadError as err:
        print(f"ota-upload: {err}", file=sys.stderr)
        raise SystemExit(1)
