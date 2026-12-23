"""Lays out what the player gets and packs it. Nothing made from the game goes in."""

from __future__ import annotations

import datetime
import os
import re
import shutil
import subprocess
import zipfile
from pathlib import Path

import archives
import build

METAINFO = "io.github.someoneisworking.hotel_luigi_recomp"
# What a player's folder does not need. runtime/ and games/lm3/{runtime,lifter} stay whole: hlbuild uses the prebuilt
# runtime only while they hash as built.
LEFT_OUT = (".github", ".claude", ".mcp.json", ".gitattributes", ".gitignore", "docs", "scripts", "tests", "tools",
            "games/lm3/hlbuild", "launcher/src", "launcher/CMakeLists.txt", "launcher/macos", "launcher/win32",
            "launcher/linux", "launcher/README.md", "lifter/README.md")
NEWEST_RUNTIME = {"GLIBC": (2, 35), "GLIBCXX": (3, 4, 30), "CXXABI": (1, 3, 13)}
ELF_OBJECT = 1  # e_type of a .o
VERSION_NEED = re.compile(r"\((GLIBC|GLIBCXX|CXXABI)_(\d+(?:\.\d+)*)\)")


def folder_for_player(release: build.Release, programs: Path, builder: Path, compiler: Path) -> Path:
    """The tracked files a player needs, with the prebuilt runtime, the launcher, hlbuild and the compiler."""
    folder = release.folder / "package" / release.name
    shutil.rmtree(folder.parent, ignore_errors=True)
    ours = {"build", "deps", "prebuilt"}
    shutil.copytree(release.source, folder, symlinks=True,
                    ignore=lambda path, names: ours & set(names) if Path(path) == release.source else set())
    for name in LEFT_OUT:
        path = folder / name
        if path.is_dir():
            shutil.rmtree(path)
        else:
            path.unlink(missing_ok=True)
    for extra in folder.glob("*.exe"):
        extra.unlink()
    (folder / "build").mkdir()
    shutil.copytree(release.source / "prebuilt", folder / "prebuilt")
    shutil.copytree(compiler, folder / "deps" / "llvm", symlinks=True, ignore=shutil.ignore_patterns("inputs.json"))
    suffix = ".exe" if release.windows else ""
    shutil.copy2(programs / f"hotel-luigi-game{suffix}", folder / "build")
    shutil.copy2(builder, folder / "build")
    build.run([release.tool("strip"), folder / "build" / f"hotel-luigi-game{suffix}"])
    return folder


def licences(release: build.Release, folder: Path) -> None:
    target = folder / "licenses"
    target.mkdir()
    files = {
        "SDL3.txt": release.unpack(archives.SDL3) / "LICENSE.txt",
        "FFmpeg-LGPL-2.1.txt": release.unpack(archives.FFMPEG) / "COPYING.LGPLv2.1",
        "glslang.txt": release.unpack(archives.GLSLANG) / "LICENSE.txt",
        "FreeType-FTL.txt": release.unpack(archives.FREETYPE) / "docs" / "FTL.TXT",
        "RmlUi.txt": release.unpack(archives.RMLUI) / "LICENSE.txt",
        "RenHDrum-MIT.txt": release.source / "runtime" / "third_party" / "LICENSE-RenHDrum-MIT.txt",
        "LLVM.txt": archives.fetch(archives.LLVM_LICENCE, release.downloads),
    }
    if release.windows:
        files["libusb-LGPL-2.1.txt"] = release.unpack(archives.LIBUSB) / "COPYING"
        files["MinGW-w64-runtime.txt"] = (release.unpack(archives.LLVM_MINGW) / build.MINGW / "share" / "mingw32"
                                          / "COPYING.MinGW-w64-runtime.txt")
    for name, source in files.items():
        shutil.copyfile(source, target / name)


def check_launcher_file(release: build.Release, folder: Path) -> None:
    text = (folder / "recomplauncher.json").read_text(encoding="utf-8")
    for value in (build.product()["NAME"], build.product()["REPO"]):
        if f'"{value}"' not in text:
            raise SystemExit(f"[release] recomplauncher.json does not name {value} (runtime/product.h)")


def check_runtime(folder: Path) -> None:
    """Refuses a program or library that needs a newer C or C++ runtime than Ubuntu 22.04's."""
    problems = []
    for path in sorted(folder.rglob("*")):
        if path.is_symlink() or not path.is_file():
            continue
        with path.open("rb") as file:
            start = file.read(18)
        if start[:4] != b"\x7fELF" or start[16] == ELF_OBJECT:
            continue
        listed = subprocess.run(["objdump", "-T", path], check=True, capture_output=True, text=True).stdout
        for name, version in sorted(set(VERSION_NEED.findall(listed))):
            if tuple(map(int, version.split("."))) > NEWEST_RUNTIME[name]:
                problems.append(f"{path.relative_to(folder)} needs {name}_{version}")
    if problems:
        raise SystemExit("[release] " + "\n[release] ".join(problems))


def metainfo(release: build.Release) -> str:
    product = build.product()
    text = (release.source / "launcher" / "linux" / "metainfo.xml.in").read_text(encoding="utf-8")
    values = {"ID": METAINFO, "NAME": product["NAME"], "DESKTOP": product["ID"], "REPO": product["REPO"],
              "VERSION": release.version, "DATE": datetime.datetime.now(datetime.timezone.utc).date().isoformat()}
    for name, value in values.items():
        text = text.replace(f"@{name}@", value)
    return text


def linux(release: build.Release, folder: Path, window: Path, output: Path) -> list[Path]:
    product = build.product()
    build.set_origin(release, folder / "build" / "hotel-luigi-game")
    shutil.copyfile((window / "lib" / "libSDL3.so.0").resolve(), folder / "build" / "libSDL3.so.0")
    build.run(["strip", folder / "build" / "libSDL3.so.0"])
    shutil.copyfile(folder / "prebuilt" / "librenhdrum.so", folder / "build" / "librenhdrum.so")
    entry = release.source / "launcher" / "linux"
    shutil.copy2(entry / "AppRun", folder)
    shutil.copyfile(entry / f"{product['ID']}.desktop", folder / f"{product['ID']}.desktop")
    shutil.copyfile(folder / "launcher" / "ui" / "img" / "icon.png", folder / f"{product['ID']}.png")
    described = folder / "usr" / "share" / "metainfo" / f"{METAINFO}.appdata.xml"
    described.parent.mkdir(parents=True)
    described.write_text(metainfo(release), encoding="utf-8")
    check_runtime(folder)

    tool = archives.fetch(archives.APPIMAGETOOL, release.downloads)
    tool.chmod(0o755)
    owner, repository = product["REPO"].split("/")
    updates = f"gh-releases-zsync|{owner}|{repository}|latest|{product['FILE']}-*-linux-x86_64.AppImage.zsync"
    image = output / f"{release.name}.AppImage"
    build.run([tool, "--comp", "zstd", "--runtime-file", archives.fetch(archives.APPIMAGE_RUNTIME, release.downloads),
               "--updateinformation", updates, folder, image], cwd=output,
              env={**os.environ, "APPIMAGE_EXTRACT_AND_RUN": "1", "ARCH": "x86_64"})
    zsync = output / f"{image.name}.zsync"
    if not zsync.is_file():
        raise SystemExit("[release] appimagetool made no .zsync: is zsyncmake installed?")
    return [image, zsync]


def windows(release: build.Release, folder: Path, window: Path, usb: Path, output: Path) -> list[Path]:
    shutil.copy2(release.source / "hotel-luigi-game.exe", folder)
    for library in (window / "bin" / "SDL3.dll", usb / "bin" / "libusb-1.0.dll", folder / "prebuilt" / "renhdrum.dll"):
        shutil.copy2(library, folder / "build")
    build.run([release.tool("strip"), folder / "hotel-luigi-game.exe", folder / "build" / "SDL3.dll", folder / "build" / "libusb-1.0.dll"])
    bundle = output / f"{release.name}.zip"
    with zipfile.ZipFile(bundle, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                archive.write(path, Path(folder.name) / path.relative_to(folder))
    return [bundle]
