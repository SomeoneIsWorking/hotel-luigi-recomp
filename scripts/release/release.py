#!/usr/bin/env python3
"""Builds the release packages: the Linux AppImage with its .zsync, or the Windows zip. Nothing of the game goes in them.

Both are built inside the shared Ubuntu 22.04 image, which needs podman and a checkout of
github.com/SomeoneIsWorking/ubuntu-build-image. A version (v1.0.0) is built from the last commit and refused while files
are changed; `dev`, the default, is built from the files as they are. The packages end up in <work>/packages.
"""

from __future__ import annotations

import argparse
import fcntl
import os
import re
import signal
import subprocess
import sys
from pathlib import Path

import build
import package

# Where the container sees the work folder: programs keep the paths they were built from, and these name no one.
INSIDE = Path("/release")


def outside(release: build.Release, image_dir: Path) -> None:
    changed = subprocess.run(["git", "-C", build.ROOT, "status", "--porcelain"], check=True, capture_output=True, text=True).stdout
    if release.version != "dev" and changed:
        raise SystemExit(f"[release] {release.version} is built from a commit, and these files are changed:\n{changed}")
    release.source.mkdir(parents=True, exist_ok=True)
    lock = (release.work / "lock").open("w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        raise SystemExit(f"[release] another build is running in {release.work}") from None
    build.export_source(release)
    sys.path.insert(0, str(image_dir))
    import ubuntu_build_image

    tag = ubuntu_build_image.ensure("podman")
    home = release.work / "home"
    home.mkdir(exist_ok=True)
    container = f"hotel-luigi-release-{os.getpid()}"
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(1))
    try:
        build.run(["podman", "run", "--rm", "--name", container, *ubuntu_build_image.run_options("podman"), "-v",
                   f"{release.work}:{INSIDE}", "-w", INSIDE / release.source.relative_to(release.work),
                   "-e", f"HOME={INSIDE / home.name}", tag,
                   "python3", "scripts/release/release.py", release.system, "--version", release.version,
                   "--work", INSIDE, "--jobs", str(release.jobs), "--inside"])
    finally:
        subprocess.run(["podman", "rm", "--force", "--ignore", "--time", "2", container], check=False, capture_output=True)


def inside(release: build.Release) -> None:
    release.environment = build.environment(release)
    build.launcher(release)
    build.runtime(release)
    compiler, window = build.player_compiler(release), build.sdl(release)
    folder = package.folder_for_player(release, release.source / "build", build.hlbuild(release, windows=release.windows), compiler)
    package.licences(release, folder)
    package.check_launcher_file(release, folder)
    output = release.work / "packages"
    output.mkdir(exist_ok=True)
    made = (package.windows(release, folder, window, build.libusb(release), output) if release.windows
            else package.linux(release, folder, window, output))
    for path in made:
        print(f"[release] packages/{path.name} ({path.stat().st_size / 1e6:.1f} MB)")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("system", choices=("linux", "windows"))
    parser.add_argument("--version", default="dev", help="the release's tag, vX.Y.Z (default: dev)")
    parser.add_argument("--work", type=Path, default=build.ROOT / "build" / "release", help="downloads, objects and packages")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--image-dir", type=Path, help="the ubuntu-build-image checkout")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    args = parser.parse_args()
    if args.version != "dev" and not re.fullmatch(r"v\d+\.\d+\.\d+", args.version):
        parser.error("--version is vX.Y.Z or dev")
    release = build.Release(args.system, args.version, args.work.resolve(), args.jobs)
    if args.inside:
        inside(release)
    elif args.image_dir is None:
        parser.error("--image-dir is needed")
    else:
        outside(release, args.image_dir.resolve())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
