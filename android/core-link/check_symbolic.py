#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 S2Arm contributors

"""Verify local binding of strong functions and absence of NDK export collisions."""

import argparse
import subprocess
from pathlib import Path


# Every NDK library raynex_android links directly (android/CMakeLists.txt target_link_libraries).
SYSTEM_LIBRARIES = ("libc.so", "libm.so", "libdl.so", "liblog.so", "libvulkan.so",
                    "libandroid.so", "libaaudio.so", "libmediandk.so")


def read_exports(nm, library):
    output = subprocess.check_output(
        [nm, "-D", "--defined-only", "--format=posix", library], text=True)
    # NDK symbols carry ELF version suffixes. Compare the lookup names so an
    # unversioned definition cannot hide a collision with a versioned export.
    return {line.split(maxsplit=1)[0].partition("@")[0] for line in output.splitlines() if line}


def read_plt(readelf, library):
    output = subprocess.check_output(
        [readelf, "--dyn-syms", "--relocations", "--wide", library], text=True)
    strong_functions = {}
    jump_slots = []
    for line in output.splitlines():
        fields = line.split(maxsplit=7)
        if len(fields) < 3:
            continue
        if fields[2] == "R_AARCH64_JUMP_SLOT":
            # ELF64 r_info stores the dynamic symbol index in its high 32 bits.
            jump_slots.append(int(fields[1], 16) >> 32)
        if (len(fields) == 8 and fields[0].endswith(":")
                and fields[3:5] == ["FUNC", "GLOBAL"] and fields[6] != "UND"):
            strong_functions[int(fields[0][:-1])] = fields[7]
    return len(jump_slots), sorted({strong_functions[index] for index in jump_slots
                                    if index in strong_functions})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--nm", required=True)
    parser.add_argument("--readelf", required=True)
    parser.add_argument("--sysroot-libs", type=Path, required=True)
    parser.add_argument("library", type=Path)
    args = parser.parse_args()
    exports = read_exports(args.nm, args.library)
    failed = False
    for name in SYSTEM_LIBRARIES:
        system_exports = read_exports(args.nm, args.sysroot_libs / name)
        collisions = sorted(exports & system_exports)
        print(f"Android symbolic link: {name}: {len(collisions)}/{len(system_exports)} export collisions")
        if collisions:
            failed = True
            print(f"  {name}: {', '.join(collisions)}")
    count, strong_plt = read_plt(args.readelf, args.library)
    print(f"Android symbolic link: {len(exports)} exports, {count} JUMP_SLOT, "
          f"{len(strong_plt)} strong in-library functions through PLT")
    if strong_plt:
        print(f"  Expected local binding: {', '.join(strong_plt[:8])}")
    return int(failed or bool(strong_plt))


if __name__ == "__main__":
    raise SystemExit(main())
