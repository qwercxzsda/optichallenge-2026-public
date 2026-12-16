"""Install the official checker, greedy baseline and public OGC 2026 instances."""

from __future__ import annotations

import argparse
import hashlib
import io
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "build" / "official"
BASE = "https://github.com/ogchallenge/ogc/releases/download/ogc-2026-assets/"
STARTER = (
    "https://raw.githubusercontent.com/ogchallenge/ogc/"
    "ab5e576bc1470d29b18807a5c17474620cf25256/2026/baselines/ogc2026_baseline.zip"
)
STARTER_SHA = "c37248b9e7f1b8597450d5346a5b25538a7f16f390697b00474cdbd0921bc6c3"
GREEDY = "ogc2026/baseline/baseline_greedy.py"
CHECKER = "ogc2026/baseline/utils.py"
CHECKER_SHA = "d45aaeafdce8bf80d59d097f655c43313a4951bed43b6628e3b1cf62d4876a94"

# Pinned to the organizer's 2026/release_versions.json. Only extract the expected files.
ARCHIVES = (
    (
        "2026_instances_train_preliminary_train_set1_v1.0.0.zip",
        "b9a5790f3ef04edfeec1631531a65f56687e166e11fc10141a74c5f893790aee",
        "stage1_problems",
        1,
        20,
    ),
    (
        "2026_instances_train_preliminary_train_set2_v1.0.0.zip",
        "dbe2245bb18b2a5df8bff33d24e65ce137fd21e7cc5579921c11c293d8994bf3",
        "stage1_problems",
        21,
        40,
    ),
    (
        "2026_instances_train_final_train_v1.0.0.zip",
        "f7d5353a487d26802d69bf74ccec96a0037ef5ee7fb62354d7332ca50f2b1475",
        "stage2_problems",
        1,
        40,
    ),
    (
        "2026_instances_test_preliminary_test_v1.0.0.zip",
        "103fb42c7c039f498bc7945f1e8c23e567c423275ed977c8e3cf80d75463d60a",
        "stage1_test_problems",
        1,
        6,
    ),
    (
        "2026_instances_test_final_test_v1.0.0.zip",
        "3022068609076c5e6b698e2cd3f038150654546583f47952144fea304912adbc",
        "stage2_test_problems",
        1,
        8,
    ),
)


def install(relative_path: str, contents: bytes) -> None:
    path = ROOT / relative_path
    if path.exists():
        if path.is_file() and path.read_bytes() == contents:
            return
        raise ValueError(f"{path} differs from the release. Move it aside before retrying.")
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as out:
        out.write(contents)


def checked_archive(url: str, expected: str) -> zipfile.ZipFile:
    path = CACHE / url.rsplit("/", 1)[1]
    if path.exists():
        contents = path.read_bytes()
    else:
        print(f"Downloading {path.name}", flush=True)
        with urllib.request.urlopen(url, timeout=90) as response:
            contents = response.read()
    if hashlib.sha256(contents).hexdigest() != expected:
        raise ValueError(f"SHA-256 mismatch for {path.name}. Check the official release.")
    if not path.exists():
        install(str(path.relative_to(ROOT)), contents)
    return zipfile.ZipFile(io.BytesIO(contents))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--starter-only", action="store_true", help="Skip problem downloads")
    args = parser.parse_args()
    with checked_archive(STARTER, STARTER_SHA) as starter:
        checker = starter.read(CHECKER)
        if hashlib.sha256(checker).hexdigest() != CHECKER_SHA:
            raise ValueError("Checker hash mismatch")
        install(CHECKER, checker)
        install(GREEDY, starter.read(GREEDY))
    print(f"Verified {CHECKER} and {GREEDY}")
    if args.starter_only:
        return
    for filename, digest, directory, first, last in ARCHIVES:
        with checked_archive(BASE + filename, digest) as archive:
            prefix = "train/" if directory == "stage1_problems" else ""
            for index in range(first, last + 1):
                name = f"prob_{index}.json"
                data = archive.read(prefix + name)
                install(f"{directory}/{name}", data)
                if directory == "stage1_problems" and index <= 20:
                    install(f"stage1_exercise_problems/{name}", data)
        print(f"Verified {directory}/prob_{first}.json through prob_{last}.json")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, zipfile.BadZipFile) as error:
        sys.exit(f"Data setup failed: {error}")
