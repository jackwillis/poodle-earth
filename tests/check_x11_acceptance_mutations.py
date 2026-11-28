# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
"""Build real application regressions in a disposable source copy; require oracle failures."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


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
    receipts = []
    with tempfile.TemporaryDirectory(prefix="poodle-acceptance-mutations-") as temp:
        copy = Path(temp) / "source"
        shutil.copytree(source, copy, ignore=shutil.ignore_patterns(".git", "build*", "__pycache__"))
        build = Path(temp) / "build"
        with (output / "build.log").open("w") as log:
            subprocess.run(["cmake", "-S", str(copy), "-B", str(build), "-G", "Ninja",
                            "-DCMAKE_BUILD_TYPE=Release", "-DGLOBE_BUILD_TESTS=OFF"],
                           stdout=log, stderr=subprocess.STDOUT, check=True, timeout=30)
            for name, file, old, new, phase in mutations:
                target = copy / file
                original = target.read_text()
                if original.count(old) != 1:
                    raise RuntimeError(f"mutation anchor is not unique: {name}")
                target.write_text(original.replace(old, new))
                evidence = output / name
                evidence.mkdir()
                (evidence / "mutation.json").write_text(json.dumps(
                    {"file": file, "old": old, "new": new, "expected_failure_phase": phase}, indent=2))
                try:
                    subprocess.run(["cmake", "--build", str(build), "--target", "poodle-earth-x11", "-j2"],
                                   stdout=log, stderr=subprocess.STDOUT, check=True, timeout=180)
                    run = subprocess.run([sys.executable, str(source / "tests/test_x11_acceptance.py"),
                                          str(build / "poodle-earth"), adapter, str(evidence),
                                          "--timeout", "4"], stdout=log, stderr=subprocess.STDOUT,
                                         timeout=30, cwd=source)
                    result = json.loads((evidence / "result.json").read_text())
                    error = json.loads(result.get("error", "{}"))
                    killed = (run.returncode == 1 and result["status"] == "assertion_failure"
                              and error.get("phase") == phase and (evidence / "last-window.ppm").is_file())
                    receipts.append({"mutation": name, "killed": killed,
                                     "exit": run.returncode, "failure_phase": error.get("phase")})
                    if not killed:
                        raise RuntimeError(f"mutation survived or failed setup: {name}: {result}")
                finally:
                    target.write_text(original)
    (output / "mutations.json").write_text(json.dumps(receipts, indent=2) + "\n")
    print(json.dumps(receipts, indent=2))


if __name__ == "__main__":
    main()
