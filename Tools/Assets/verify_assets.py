#!/usr/bin/env python3
"""BLACK VEIL asset verification.

Checks, without any network access:
  * manifest entries carry complete license metadata;
  * the resolved cache (resolve_assets.py output) is well-formed;
  * every downloaded file exists in the cache and matches its API md5.

By default, not-yet-downloaded files are reported as PENDING (not a failure):
this tool must report the truth, including "nothing downloaded yet".
Use --require-downloaded to fail when files are missing (CI/orchestrator).

Exit codes: 0 = ok/pending-only, 1 = corruption or metadata problems,
            2 = missing files while --require-downloaded is set.
"""
import argparse
import hashlib
import json
import pathlib
import sys


def file_md5(path):
    digest = hashlib.md5()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 256), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    parser = argparse.ArgumentParser(description="Verify BLACK VEIL downloaded assets.")
    root = pathlib.Path(__file__).resolve().parent
    parser.add_argument("--manifest", default=str(root / "asset_manifest.json"))
    parser.add_argument("--resolved", default=str(root / "cache" / "resolved.json"))
    parser.add_argument("--cache", default="")
    parser.add_argument("--require-downloaded", action="store_true")
    args = parser.parse_args()

    problems = []
    pending = []
    ok_count = 0

    manifest = json.loads(pathlib.Path(args.manifest).read_text(encoding="utf-8"))
    required_fields = ("id", "type", "status")
    for entry in manifest.get("entries", []):
        for field in required_fields:
            if not entry.get(field):
                problems.append("manifest entry %s missing field %s" % (entry.get("id"), field))
        if entry.get("type") == "texture_set":
            lic = entry.get("license") or manifest.get("defaults", {}).get("license")
            lic_url = entry.get("license_url") or manifest.get("defaults", {}).get("license_url")
            if not lic or not lic_url:
                problems.append("texture entry %s missing license metadata" % entry.get("id"))
    for manual in manifest.get("manual_sources", []):
        # Manual sources are allowed to have empty license fields BY DESIGN
        # only while status is manual_only and nothing is downloaded from them.
        if manual.get("status") != "manual_only":
            problems.append("manual source %s has unexpected status %s" % (manual.get("id"), manual.get("status")))

    resolved_path = pathlib.Path(args.resolved)
    if not resolved_path.is_file():
        pending.append("resolved cache missing: %s (run resolve_assets.py)" % resolved_path)
        print("PENDING: no resolved cache yet.")
    else:
        payload = json.loads(resolved_path.read_text(encoding="utf-8"))
        cache_dir = pathlib.Path(args.cache) if args.cache else None
        if cache_dir is None:
            import os
            override = os.environ.get("BV_ASSET_CACHE")
            if override:
                cache_dir = pathlib.Path(override)
            elif os.environ.get("LOCALAPPDATA"):
                cache_dir = pathlib.Path(os.environ["LOCALAPPDATA"]) / "BlackVeilAssetCache"
            else:
                cache_dir = root / "cache" / "downloads"
        for entry in payload.get("entries", []):
            for map_name, info in entry.get("files", {}).items():
                filename = pathlib.PurePosixPath(info.get("filename", "")).name
                candidate = cache_dir / entry["resolved_id"] / filename
                if not candidate.is_file():
                    pending.append("%s/%s (%s) not downloaded" % (entry["resolved_id"], map_name, filename))
                    continue
                if info.get("md5") and file_md5(candidate).lower() != str(info["md5"]).lower():
                    problems.append("md5 mismatch: %s" % candidate)
                else:
                    ok_count += 1
        for failure in payload.get("failures", []):
            problems.append("unresolved entry: %s" % failure.get("id"))

    print("Verified OK: %d files | Pending: %d | Problems: %d" % (ok_count, len(pending), len(problems)))
    for item in pending[:20]:
        print("  PENDING %s" % item)
    for item in problems[:20]:
        print("  PROBLEM %s" % item)
    if problems:
        return 1
    if pending and args.require_downloaded:
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
