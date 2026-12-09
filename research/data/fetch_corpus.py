#!/usr/bin/env python3
"""Re-download the reference corpus listed in research/data/manifest.yaml.

Idempotent: files that already exist with the right sha256 are skipped.
Downloads go to a ``.part`` file first and are verified before being moved
into place. MP3 entries with a ``decoded`` path are decoded to WAV with
ffmpeg (needed only because some libsndfile builds lack MP3 support).

The audio is for ANALYSIS ONLY (see licences in the manifest's ``sources``
section). research/data/audio/ is gitignored - never commit or ship it.

Usage (from the repo root)::

    python research/data/fetch_corpus.py              # fetch everything
    python research/data/fetch_corpus.py --source vsco2ce --jobs 8
    python research/data/fetch_corpus.py --verify     # check hashes only
"""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import urllib.request
from concurrent.futures import ThreadPoolExecutor

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))


def sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        for chunk in iter(lambda: fh.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def download(url: str, dest: str, timeout: float = 120.0) -> None:
    """urllib honours HTTPS_PROXY and the system CA store; fall back to curl
    (which reads the same proxy / CA environment) if urllib fails."""
    part = dest + ".part"
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "standup-n-slap-corpus/1.0"})
        with urllib.request.urlopen(req, timeout=timeout) as r, open(part, "wb") as fh:
            shutil.copyfileobj(r, fh)
    except Exception as exc:  # noqa: BLE001
        if shutil.which("curl") is None:
            raise
        sys.stderr.write(f"  urllib failed ({exc}); retrying with curl\n")
        subprocess.run(["curl", "-sS", "-f", "-L", "-m", str(int(timeout)), "-o", part, url], check=True)
    os.replace(part, dest)


def decode_mp3(src: str, dst: str) -> None:
    if shutil.which("ffmpeg") is None:
        raise RuntimeError("ffmpeg not found: cannot decode MP3 (analysis scripts can also read "
                           "MP3 directly via ffmpeg, so install ffmpeg)")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".part.wav"
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", src, "-acodec", "pcm_s16le", tmp], check=True)
    os.replace(tmp, dst)


def process(entry: dict, verify_only: bool) -> str:
    dest = os.path.join(ROOT, entry["path"])
    if os.path.exists(dest) and sha256(dest) == entry["sha256"]:
        status = "ok"
    elif verify_only:
        return f"MISSING/BAD {entry['path']}"
    else:
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        download(entry["url"], dest)
        got = sha256(dest)
        if got != entry["sha256"]:
            os.replace(dest, dest + ".badhash")
            return f"HASH MISMATCH {entry['path']} (got {got})"
        status = "downloaded"
    if entry.get("decoded"):
        dec = os.path.join(ROOT, entry["decoded"])
        if not os.path.exists(dec):
            if verify_only:
                return f"NOT DECODED {entry['decoded']}"
            decode_mp3(dest, dec)
            status += "+decoded"
    return status


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--manifest", default=os.path.join(HERE, "manifest.yaml"))
    ap.add_argument("--source", action="append", help="only these sources (repeatable)")
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--verify", action="store_true", help="check files and hashes, download nothing")
    a = ap.parse_args(argv)
    with open(a.manifest) as fh:
        man = yaml.safe_load(fh)
    files = [e for e in man["files"] if not a.source or e["source"] in a.source]
    total = sum(e.get("bytes", 0) for e in files)
    print(f"{len(files)} files, {total / 1e6:.1f} MB in manifest selection")
    with ThreadPoolExecutor(max(1, a.jobs)) as ex:
        results = list(ex.map(lambda e: process(e, a.verify), files))
    counts: dict[str, int] = {}
    bad = []
    for e, r in zip(files, results):
        key = r.split(" ")[0]
        counts[key] = counts.get(key, 0) + 1
        if r not in ("ok", "downloaded", "ok+decoded", "downloaded+decoded"):
            bad.append(r)
    print(", ".join(f"{k}: {v}" for k, v in sorted(counts.items())))
    for b in bad:
        print(b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
