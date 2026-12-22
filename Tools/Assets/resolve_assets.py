#!/usr/bin/env python3
"""BLACK VEIL asset resolver (PolyHaven official API).

Reads asset_manifest.json and, for every entry, verifies existence through
the official PolyHaven API:
  1. GET https://api.polyhaven.com/files/{preferred_id}
  2. otherwise scored search over https://api.polyhaven.com/assets?t=textures
It never downloads files and never invents URLs: every URL/md5/size written
to the resolved cache comes verbatim from the API response.

Usage:
  python resolve_assets.py [--manifest PATH] [--out PATH] [--timeout SEC]
Exit codes: 0 = all entries resolved, 2 = at least one entry unresolved.
"""
import argparse
import json
import pathlib
import sys
import time
import urllib.error
import urllib.request

FILES_ENDPOINT = "https://api.polyhaven.com/files/{id}"
ASSETS_ENDPOINT = "https://api.polyhaven.com/assets?t=textures"

MAP_KEYS = {
    "diffuse": ["Diffuse", "diffuse", "diff"],
    "normal": ["nor_dx", "nor_gl", "Normal", "normal"],
    "roughness": ["rough", "Rough", "roughness"],
    "metalness": ["Metalness", "metalness", "metal"],
    "ao": ["AO", "ao", "AmbientOcclusion"],
    "arm": ["arm", "ARM"],
}


def http_get_json(url, timeout):
    request = urllib.request.Request(url, headers={"User-Agent": "BLACK-VEIL-asset-resolver/1.0"})
    with urllib.request.urlopen(request, timeout=timeout) as response:
        if response.status != 200:
            raise urllib.error.HTTPError(url, response.status, "HTTP %s" % response.status, None, None)
        return json.loads(response.read().decode("utf-8"))


def http_get_json_retry(url, timeout, attempts=3):
    last_error = None
    for attempt in range(attempts):
        try:
            return http_get_json(url, timeout)
        except Exception as exc:  # network, HTTP, decode: retry then fail this lookup
            last_error = exc
            if attempt + 1 < attempts:
                time.sleep(1.5 * (attempt + 1))
    raise last_error


def pick_file(files_data, map_name, resolution, fmt):
    """Return {'url','md5','size','filename'} for a map, or None."""
    for key in MAP_KEYS[map_name]:
        node = files_data.get(key)
        if isinstance(node, dict) and isinstance(node.get(resolution), dict):
            by_format = node[resolution]
            candidate = by_format.get(fmt) or by_format.get("jpg") or by_format.get("png")
            if isinstance(candidate, dict) and candidate.get("url"):
                return {
                    "url": candidate["url"],
                    "md5": candidate.get("md5"),
                    "size": candidate.get("size"),
                    "filename": pathlib.PurePosixPath(candidate["url"]).name,
                    "api_key": key,
                    "resolution": resolution,
                    "format": fmt,
                }
    return None


def score_asset(asset_id, info, terms):
    text_id = asset_id.lower()
    name = str(info.get("name", "")).lower()
    tags = " ".join(str(t).lower() for t in info.get("tags", []) if isinstance(t, (str, int)))
    cats = " ".join(str(c).lower() for c in info.get("categories", []))
    score = 0
    for term in terms:
        needle = term.lower()
        if needle == text_id:
            score += 10
        if needle in text_id:
            score += 5
        if needle in name:
            score += 4
        for word in needle.split():
            if word in text_id:
                score += 3
            if word in tags:
                score += 2
            if word in cats:
                score += 2
    return score


def main():
    parser = argparse.ArgumentParser(description="Resolve BLACK VEIL PolyHaven assets via the official API.")
    root = pathlib.Path(__file__).resolve().parent
    parser.add_argument("--manifest", default=str(root / "asset_manifest.json"))
    parser.add_argument("--out", default=str(root / "cache" / "resolved.json"))
    parser.add_argument("--timeout", type=int, default=25)
    args = parser.parse_args()

    manifest_path = pathlib.Path(args.manifest)
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    defaults = manifest.get("defaults", {})

    assets_index = None
    resolved_entries = []
    failures = []

    for entry in manifest.get("entries", []):
        entry_id = entry["id"]
        resolution = entry.get("resolution") or defaults.get("resolution", "2k")
        fmt = defaults.get("format", "jpg")
        wanted_maps = entry.get("maps") or defaults.get("maps", ["diffuse", "normal", "roughness"])

        files_data = None
        resolved_id = None
        method = None
        errors = []

        for preferred in entry.get("preferred_ids", []):
            try:
                files_data = http_get_json_retry(FILES_ENDPOINT.format(id=preferred), args.timeout)
                resolved_id = preferred
                method = "preferred_id"
                break
            except Exception as exc:
                errors.append("preferred %s: %s" % (preferred, exc))

        if files_data is None:
            try:
                if assets_index is None:
                    assets_index = http_get_json_retry(ASSETS_ENDPOINT, args.timeout)
                best_id, best_score, best_info = None, 0, None
                for asset_id, info in assets_index.items():
                    if not isinstance(info, dict):
                        continue
                    value = score_asset(asset_id, info, entry.get("search_terms", []))
                    if value > best_score:
                        best_id, best_score, best_info = asset_id, value, info
                if best_id is None or best_score <= 0:
                    raise RuntimeError("no index match (best score %s)" % best_score)
                files_data = http_get_json_retry(FILES_ENDPOINT.format(id=best_id), args.timeout)
                resolved_id = best_id
                method = "index_search(score=%d)" % best_score
            except Exception as exc:
                errors.append("index search: %s" % exc)

        if files_data is None:
            failures.append({"id": entry_id, "errors": errors})
            print("[FAIL] %s unresolved (%s)" % (entry_id, "; ".join(errors)))
            continue

        files = {}
        for map_name in wanted_maps:
            picked = pick_file(files_data, map_name, resolution, fmt)
            if picked is None and resolution != defaults.get("secondary_resolution", "1k"):
                picked = pick_file(files_data, map_name, defaults.get("secondary_resolution", "1k"), fmt)
            if picked:
                files[map_name] = picked

        total_size = sum(f["size"] or 0 for f in files.values())
        print("[OK] %s -> %s via %s (%d maps, %.1f MB)" % (entry_id, resolved_id, method, len(files), total_size / 1e6))
        resolved_entries.append({
            "id": entry_id,
            "resolved_id": resolved_id,
            "method": method,
            "license": entry.get("license", defaults.get("license")),
            "license_url": entry.get("license_url", defaults.get("license_url")),
            "attribution_required": entry.get("attribution_required", defaults.get("attribution_required")),
            "unreal_destination": entry.get("unreal_destination"),
            "files": files,
        })

    out_path = pathlib.Path(args.out)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    payload = {
        "version": 1,
        "api_files_endpoint": FILES_ENDPOINT,
        "entries": resolved_entries,
        "failures": failures,
    }
    out_path.write_text(json.dumps(payload, indent=2, ensure_ascii=False), encoding="utf-8")
    print("Resolved cache written: %s (%d ok, %d failed)" % (out_path, len(resolved_entries), len(failures)))
    return 2 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
