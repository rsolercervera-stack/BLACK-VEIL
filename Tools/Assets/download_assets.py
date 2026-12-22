#!/usr/bin/env python3
"""BLACK VEIL asset downloader (verified PolyHaven URLs only).

Downloads exactly the files listed in cache/resolved.json (produced by
resolve_assets.py from live API data). Safety rules:
  * HTTPS only, host allowlist (dl.polyhaven.org / polyhaven.com).
  * Total budget enforced (--max-total-gb, default 5 GB) before downloading.
  * Per-file size must not exceed the API-declared size by more than 20%.
  * MD5 from the API is verified after download; SHA256 is computed and
    recorded in the report. Mismatches delete the file and fail the run.
  * Filenames are sanitized (no path traversal); temp files use .part.
  * Existing files with a matching MD5 are skipped (resume-friendly).

Usage:
  python download_assets.py [--resolved PATH] [--cache DIR] [--dry-run]
                            [--max-total-gb N] [--timeout SEC]
Exit codes: 0 = ok (or dry-run plan ok), 1 = download/verification failure.
"""
import argparse
import hashlib
import json
import os
import pathlib
import re
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

ALLOWED_HOSTS = {"dl.polyhaven.org", "polyhaven.com", "cdn.polyhaven.org"}
SAFE_NAME = re.compile(r"[^A-Za-z0-9._-]+")


def md5_and_sha256(path):
    md5 = hashlib.md5()
    sha = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            md5.update(chunk)
            sha.update(chunk)
    return md5.hexdigest(), sha.hexdigest()


def safe_filename(name):
    cleaned = SAFE_NAME.sub("_", pathlib.PurePosixPath(str(name)).name)
    return cleaned or "asset.bin"


def download_one(url, dest, expected_md5, expected_size, timeout, retries=3):
    parsed = urllib.parse.urlparse(url)
    if parsed.scheme != "https" or parsed.hostname not in ALLOWED_HOSTS:
        raise ValueError("URL not allowed: %s" % url)
    # BLACK VEIL 012C: ensure asset subdirectory exists.
    dest.parent.mkdir(parents=True, exist_ok=True)
    part = dest.with_suffix(dest.suffix + ".part")
    last_error = None
    for attempt in range(retries):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": "BLACK-VEIL-asset-downloader/1.0"})
            with urllib.request.urlopen(request, timeout=timeout) as response:
                if response.status != 200:
                    raise urllib.error.HTTPError(url, response.status, "HTTP %s" % response.status, None, None)
                with open(part, "wb") as out:
                    while True:
                        chunk = response.read(1024 * 256)
                        if not chunk:
                            break
                        out.write(chunk)
            size = part.stat().st_size
            if expected_size and size > int(expected_size) * 1.2:
                part.unlink(missing_ok=True)
                raise ValueError("size %d exceeds API-declared %s by >20%%" % (size, expected_size))
            if expected_md5:
                md5, sha = md5_and_sha256(part)
                if md5.lower() != str(expected_md5).lower():
                    part.unlink(missing_ok=True)
                    raise ValueError("md5 mismatch: got %s expected %s" % (md5, expected_md5))
            else:
                _, sha = md5_and_sha256(part)
            dest.parent.mkdir(parents=True, exist_ok=True)
            part.replace(dest)
            return sha, size
        except Exception as exc:
            last_error = exc
            try:
                if part.exists():
                    part.unlink()
            except OSError:
                pass
            if attempt + 1 < retries:
                time.sleep(1.5 * (attempt + 1))
    raise last_error


def default_cache_dir():
    override = os.environ.get("BV_ASSET_CACHE")
    if override:
        return pathlib.Path(override)
    local = os.environ.get("LOCALAPPDATA")
    if local:
        return pathlib.Path(local) / "BlackVeilAssetCache"
    return pathlib.Path(__file__).resolve().parent / "cache" / "downloads"


def main():
    parser = argparse.ArgumentParser(description="Download verified BLACK VEIL assets.")
    root = pathlib.Path(__file__).resolve().parent
    parser.add_argument("--resolved", default=str(root / "cache" / "resolved.json"))
    parser.add_argument("--cache", default="")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--max-total-gb", type=float, default=5.0)
    parser.add_argument("--timeout", type=int, default=60)
    args = parser.parse_args()

    resolved_path = pathlib.Path(args.resolved)
    if not resolved_path.is_file():
        print("[FAIL] resolved cache not found: %s (run resolve_assets.py first)" % resolved_path)
        return 1
    payload = json.loads(resolved_path.read_text(encoding="utf-8"))
    cache_dir = pathlib.Path(args.cache) if args.cache else default_cache_dir()

    plan = []
    total_bytes = 0
    for entry in payload.get("entries", []):
        for map_name, info in entry.get("files", {}).items():
            filename = safe_filename(info.get("filename") or (entry["resolved_id"] + "_" + map_name))
            dest = cache_dir / entry["resolved_id"] / filename
            plan.append((entry["id"], entry["resolved_id"], map_name, info, dest))
            total_bytes += int(info.get("size") or 0)

    budget = args.max_total_gb * 1e9
    print("Plan: %d files, %.1f MB declared, budget %.1f GB, cache: %s" % (len(plan), total_bytes / 1e6, args.max_total_gb, cache_dir))
    if total_bytes > budget:
        print("[FAIL] declared total exceeds budget; refusing to download.")
        return 1
    if args.dry_run:
        for entry_id, resolved_id, map_name, info, dest in plan:
            print("  DRY %s/%s %s -> %s (%s bytes)" % (resolved_id, map_name, info["url"], dest, info.get("size")))
        print("Dry run OK: nothing downloaded.")
        return 0

    report = []
    failures = 0
    total_plan = len(plan)
    for index, (entry_id, resolved_id, map_name, info, dest) in enumerate(plan, 1):
        if dest.is_file() and info.get("md5"):
            md5, sha = md5_and_sha256(dest)
            if md5.lower() == str(info["md5"]).lower():
                print("[%d/%d][SKIP] %s (md5 ok)" % (index, total_plan, dest.name))
                report.append({"entry": entry_id, "map": map_name, "file": str(dest), "sha256": sha, "size": dest.stat().st_size, "status": "cached"})
                continue
        try:
            sha, size = download_one(info["url"], dest, info.get("md5"), info.get("size"), args.timeout)
            print("[%d/%d][OK] %s (%.2f MB, sha256 %s...)" % (index, total_plan, dest.name, size / 1e6, sha[:12]))
            report.append({"entry": entry_id, "map": map_name, "file": str(dest), "sha256": sha, "size": size, "status": "downloaded"})
        except Exception as exc:
            failures += 1
            print("[%d/%d][FAIL] %s: %s" % (index, total_plan, info["url"], exc))
            report.append({"entry": entry_id, "map": map_name, "file": str(dest), "status": "failed", "error": str(exc)})

    report_path = cache_dir / "download_report.json"
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text(json.dumps({"files": report, "failures": failures}, indent=2), encoding="utf-8")
    print("Report: %s (%d failures)" % (report_path, failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
