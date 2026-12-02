# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Build real application regressions in a disposable source copy; require oracle failures."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def copy_source(source, destination):
    source = source.resolve()

    def ignored(directory, names):
        skip = {name for name in names if name in {".git", "__pycache__"}}
        if Path(directory) == source:
            skip.update(name for name in names
                        if name.startswith("build") and (source / name).is_dir())
        return skip

    shutil.copytree(source, destination, ignore=ignored)


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("adapter")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    adapter = str(Path(args.adapter).resolve())
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    mutations = (
        ("noop-border", "src/core/app.cpp",
         "model.layers.borders = !model.layers.borders;", "/* deliberate no-op */", "after"),
        ("blank-globe", "src/platform/x11/main.cpp",
         "t_.pack_ms.push_back(ms_since(t));",
         "std::memset(image_->data, 0, static_cast<std::size_t>(image_->bytes_per_line) * "
         "static_cast<std::size_t>(fb.height()));\n        t_.pack_ms.push_back(ms_since(t));",
         "before"),
    )
    commit = subprocess.run(["git", "show", "-s", "--format=%H %ct", "HEAD"],
                            cwd=source, capture_output=True, text=True, check=True, timeout=3)
    revision, epoch = commit.stdout.strip().split()
    working_tree = subprocess.run(
        ["git", "status", "--porcelain", "--untracked-files=no"], cwd=source,
        capture_output=True, text=True, check=True, timeout=3).stdout
    build_env = os.environ.copy()
    build_env.pop("GLOBE_BUILD_COMMIT", None)
    receipts = []
    with tempfile.TemporaryDirectory(prefix="poodle-acceptance-mutations-") as temp:
        copy = Path(temp) / "source"
        copy_source(source, copy)
        # The copy has no .git. Make its embedded revision explicit, without changing the checkout.
        marker = copy / "tools/build-commit.txt"
        marker_before = sha256(marker)
        marker.write_text(f"{revision} {epoch}\n")
        build_metadata = {"file": "tools/build-commit.txt", "base_revision": revision,
                          "commit_epoch": epoch, "before_sha256": marker_before,
                          "after_sha256": sha256(marker),
                          "GLOBE_BUILD_COMMIT": "unset"}
        build = Path(temp) / "build"
        with (output / "build.log").open("w") as log:
            subprocess.run(["cmake", "-S", str(copy), "-B", str(build), "-G", "Ninja",
                            "-DCMAKE_BUILD_TYPE=Release", "-DGLOBE_BUILD_TESTS=OFF"],
                           stdout=log, stderr=subprocess.STDOUT, check=True, timeout=30, env=build_env)
            for name, file, old, new, phase in mutations:
                target = copy / file
                original = target.read_text()
                if original.count(old) != 1:
                    raise RuntimeError(f"mutation anchor is not unique: {name}")
                before_sha = sha256(target)
                target.write_text(original.replace(old, new))
                after_sha = sha256(target)
                evidence = output / name
                evidence.mkdir()
                record = {"mutation": name, "file": file, "old": old, "new": new,
                          "expected_failure_phase": phase, "base_revision": revision,
                          "base_working_tree": working_tree, "source_before_sha256": before_sha,
                          "source_after_sha256": after_sha, "build_metadata_override": build_metadata,
                          "mutated_binary_sha256": None}
                record_path = evidence / "mutation.json"
                record_path.write_text(json.dumps(record, indent=2) + "\n")
                try:
                    subprocess.run(["cmake", "--build", str(build), "--target", "poodle-earth-x11", "-j2"],
                                   stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180, env=build_env)
                    record["mutated_binary_sha256"] = sha256(build / "poodle-earth")
                    version = subprocess.run([str(build / "poodle-earth"), "--version"],
                                             capture_output=True, text=True, check=True, timeout=3)
                    record["embedded_build_version"] = version.stdout.strip()
                    if f"build {revision}" not in record["embedded_build_version"]:
                        raise RuntimeError("mutated binary does not embed the recorded base revision")
                    record_path.write_text(json.dumps(record, indent=2) + "\n")
                    run = subprocess.run([sys.executable, str(source / "tests/test_x11_acceptance.py"),
                                          str(build / "poodle-earth"), adapter, str(evidence),
                                          "--timeout", "4", "--mutation-record", str(record_path)],
                                         stdout=log, stderr=subprocess.STDOUT, timeout=30, cwd=source)
                    result = json.loads((evidence / "result.json").read_text())
                    error = json.loads(result.get("error", "{}"))
                    killed = (run.returncode == 1 and result["status"] == "assertion_failure"
                              and error.get("phase") == phase and (evidence / "last-window.ppm").is_file())
                    receipts.append({"mutation": name, "killed": killed,
                                     "exit": run.returncode, "failure_phase": error.get("phase"),
                                     "base_revision": revision, "source_before_sha256": before_sha,
                                     "source_after_sha256": after_sha,
                                     "mutated_binary_sha256": record["mutated_binary_sha256"]})
                    if not killed:
                        raise RuntimeError(f"mutation survived or failed setup: {name}: {result}")
                finally:
                    target.write_text(original)
    (output / "mutations.json").write_text(json.dumps(receipts, indent=2) + "\n")
    print(json.dumps(receipts, indent=2))


if __name__ == "__main__":
    main()
