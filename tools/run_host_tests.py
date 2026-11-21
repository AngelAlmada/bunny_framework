#!/usr/bin/env python3
"""
Bunny Framework - Host Test Runner Helper
Configures, builds, and executes host unit tests using CMake and CTest.
"""

import os
import subprocess
import sys
from pathlib import Path


def main():
    repo_root = Path(__file__).resolve().parent.parent
    test_src_dir = repo_root / "components" / "bunny" / "test" / "host"
    build_dir = repo_root / "build-host"

    print("========================================")
    print("🐇 Bunny Framework - Running Host Tests")
    print(f"Source: {test_src_dir}")
    print(f"Build:  {build_dir}")
    print("========================================")

    # 1. Configure
    cfg_cmd = ["cmake", "-S", str(test_src_dir), "-B", str(build_dir)]
    print("\n[1/3] Configuring CMake...")
    res = subprocess.run(cfg_cmd, cwd=str(repo_root))
    if res.returncode != 0:
        print("❌ CMake configuration failed.")
        sys.exit(res.returncode)

    # 2. Build
    build_cmd = ["cmake", "--build", str(build_dir)]
    print("\n[2/3] Building test executable...")
    res = subprocess.run(build_cmd, cwd=str(repo_root))
    if res.returncode != 0:
        print("❌ Build failed.")
        sys.exit(res.returncode)

    # 3. Test
    test_cmd = ["ctest", "--test-dir", str(build_dir), "--output-on-failure"]
    print("\n[3/3] Running tests with CTest...")
    res = subprocess.run(test_cmd, cwd=str(repo_root))
    if res.returncode != 0:
        print("❌ Tests failed.")
        sys.exit(res.returncode)

    print("\n✅ All host tests passed successfully!")


if __name__ == "__main__":
    main()
