"""Builds the programs of a release for one system, with their libraries from pinned sources."""

from __future__ import annotations

import io
import json
import os
import re
import shutil
import subprocess
import tarfile
from collections.abc import Callable
from dataclasses import dataclass, field
from pathlib import Path

import archives

ROOT = Path(__file__).resolve().parents[2]
MINGW = "x86_64-w64-mingw32"
RUST_WINDOWS_TARGET = "x86_64-pc-windows-gnullvm"
FFMPEG_LIBRARIES = ("avformat", "avcodec", "swscale", "swresample", "avutil")
FFMPEG_OPTIONS = ("--enable-shared", "--disable-static", "--enable-pic", "--disable-autodetect", "--disable-programs",
                  "--disable-doc", "--disable-avdevice", "--disable-avfilter", "--disable-network", "--disable-encoders",
                  "--disable-muxers", "--disable-debug")


def run(command: list[str | Path], **options) -> None:
    print("+", *command, flush=True)
    subprocess.run([str(part) for part in command], check=True, **options)


def product() -> dict[str, str]:
    """The PRODUCT_* names of runtime/product.h, without their prefix."""
    text = (ROOT / "runtime" / "product.h").read_text(encoding="utf-8")
    return dict(re.findall(r'^#define PRODUCT_(\w+) "([^"]*)"', text, re.MULTILINE))


@dataclass
class Release:
    """One system's release: where it is built, for which version, with how many jobs."""

    system: str
    version: str
    work: Path
    jobs: int
    environment: dict[str, str] = field(default_factory=dict)

    @property
    def windows(self) -> bool:
        return self.system == "windows"

    @property
    def downloads(self) -> Path:
        return self.work / "downloads"

    @property
    def folder(self) -> Path:
        return self.work / self.system

    @property
    def source(self) -> Path:
        return self.folder / "source"

    @property
    def name(self) -> str:
        return f"{product()['FILE']}-{self.version}-{self.system}-x86_64"

    def unpack(self, archive: archives.Archive) -> Path:
        return archives.unpack(archive, self.downloads)

    def built(self, name: str, inputs: object, make: Callable[[Path], None]) -> Path:
        """`name`'s folder, made again only when `inputs` changed."""
        prefix = self.folder / "libraries" / name
        stamp = prefix / "inputs.json"
        wanted = json.dumps(inputs)
        if not stamp.is_file() or stamp.read_text(encoding="utf-8") != wanted:
            shutil.rmtree(prefix, ignore_errors=True)
            prefix.mkdir(parents=True)
            make(prefix)
            stamp.write_text(wanted, encoding="utf-8")
        return prefix

    def cmake(self, source: Path, build: Path, options: list[str], targets: tuple[str, ...] = ()) -> None:
        run(["cmake", "-S", source, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release", *self.toolchain(), *options])
        run(["cmake", "--build", build, "--parallel", str(self.jobs), *(("--target", *targets) if targets else ())])

    def toolchain(self) -> list[str]:
        if not self.windows:
            return []
        compiler = self.unpack(archives.LLVM_MINGW)
        path = self.folder / "mingw.cmake"
        lines = ["set(CMAKE_SYSTEM_NAME Windows)", "set(CMAKE_SYSTEM_PROCESSOR x86_64)",
                 f"set(CMAKE_C_COMPILER {compiler}/bin/{MINGW}-clang)", f"set(CMAKE_CXX_COMPILER {compiler}/bin/{MINGW}-clang++)",
                 f"set(CMAKE_RC_COMPILER {compiler}/bin/{MINGW}-windres)", f"set(CMAKE_FIND_ROOT_PATH {compiler}/{MINGW})",
                 "set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)",
                 *(f"set(CMAKE_FIND_ROOT_PATH_MODE_{kind} ONLY)" for kind in ("LIBRARY", "INCLUDE", "PACKAGE"))]
        text = "\n".join(lines) + "\n"
        if not path.is_file() or path.read_text(encoding="utf-8") != text:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8")
        return [f"-DCMAKE_TOOLCHAIN_FILE={path}"]

    def tool(self, name: str) -> str:
        """A binutils program for the system's files."""
        return str(self.unpack(archives.LLVM_MINGW) / "bin" / f"llvm-{name}") if self.windows else name


def submodules(commit: str) -> list[tuple[str, str]]:
    """The path and the pinned revision of every submodule of `commit`."""
    listed = subprocess.run(["git", "-C", ROOT, "ls-tree", "-r", commit], check=True, capture_output=True, text=True).stdout
    rows = (line.split(None, 3) for line in listed.splitlines())
    return [(path, revision) for _, kind, revision, path in rows if kind == "commit"]


def export_source(release: Release) -> None:
    """The tracked files as committed (a development build: as they are now); unchanged ones keep their times."""
    commit = "HEAD"
    if release.version == "dev":
        commit = subprocess.run(["git", "-C", ROOT, "stash", "create"], check=True, capture_output=True, text=True).stdout.strip() or "HEAD"
    trees = [("", ROOT, commit), *((f"{path}/", ROOT / path, revision) for path, revision in submodules(commit))]
    listed = release.folder / "source-files.json"
    before = set(json.loads(listed.read_text(encoding="utf-8"))) if listed.is_file() else set()
    now = set()
    for prefix, repository, revision in trees:
        archive = ["git", "-C", repository, "archive", f"--prefix={prefix}", revision]
        data = subprocess.run(archive, check=True, capture_output=True).stdout
        with tarfile.open(fileobj=io.BytesIO(data)) as bundle:
            for member in bundle:
                if member.isdir():
                    continue
                now.add(member.name)
                path = release.source / member.name
                content = bundle.extractfile(member)
                if content is not None and path.is_file() and not path.is_symlink() and path.read_bytes() == content.read():
                    continue
                path.unlink(missing_ok=True)
                bundle.extract(member, release.source, filter="tar", set_attrs=False)
                if not member.issym():
                    path.chmod(member.mode)
    for name in before - now:
        (release.source / name).unlink(missing_ok=True)
    listed.write_text(json.dumps(sorted(now)), encoding="utf-8")


def sdl(release: Release) -> Path:
    options = ["-DSDL_SHARED=ON", "-DSDL_STATIC=OFF", "-DSDL_TESTS=OFF", "-DSDL_TEST_LIBRARY=OFF", "-DSDL_EXAMPLES=OFF",
               "-DCMAKE_INSTALL_LIBDIR=lib"]
    if release.windows:
        # Loaded at run time: SDL's Switch 2 pad and GameCube adapter drivers need it on Windows.
        usb = libusb(release)
        options += ["-DSDL_HIDAPI_LIBUSB=ON", "-DSDL_HIDAPI_LIBUSB_SHARED=ON", f"-DLibUSB_LIBRARY={usb}/lib/libusb-1.0.dll.a",
                    f"-DLibUSB_INCLUDE_PATH={usb}/include/libusb-1.0"]
    return library(release, "sdl3", archives.SDL3, options)


def library(release: Release, name: str, archive: archives.Archive, options: list[str]) -> Path:
    return release.built(name, [archive.sha256, options], lambda prefix: release.cmake(
        release.unpack(archive), release.folder / "objects" / name, [f"-DCMAKE_INSTALL_PREFIX={prefix}", *options], ("install",)))


def libusb(release: Release) -> Path:
    def make(prefix: Path) -> None:
        build = release.folder / "objects" / "libusb"
        build.mkdir(parents=True, exist_ok=True)
        run([release.unpack(archives.LIBUSB) / "configure", f"--host={MINGW}", f"--prefix={prefix}", "--enable-shared",
             "--disable-static", f"CC=ccache {MINGW}-clang"], cwd=build, env=release.environment)
        run(["make", f"-j{release.jobs}", "install"], cwd=build, env=release.environment)
    return release.built("libusb", archives.LIBUSB.sha256, make)


def glslang(release: Release) -> Path:
    return library(release, "glslang", archives.GLSLANG, [
        "-DCMAKE_INSTALL_LIBDIR=lib", "-DBUILD_SHARED_LIBS=OFF", "-DCMAKE_POSITION_INDEPENDENT_CODE=ON", "-DENABLE_OPT=OFF",
        "-DGLSLANG_TESTS=OFF", "-DENABLE_GLSLANG_BINARIES=OFF"])


def freetype(release: Release) -> Path:
    return library(release, "freetype", archives.FREETYPE, [
        "-DCMAKE_INSTALL_LIBDIR=lib", "-DBUILD_SHARED_LIBS=OFF", *(f"-DFT_DISABLE_{name}=ON" for name in ("ZLIB", "BZIP2", "PNG", "HARFBUZZ", "BROTLI"))])


def ffmpeg(release: Release) -> Path:
    """Decoders for the movies: shared and LGPL, with nothing of the build machine in them."""
    options = [*FFMPEG_OPTIONS]
    if release.windows:
        options += ["--target-os=mingw32", "--arch=x86_64", "--enable-cross-compile", f"--cross-prefix={MINGW}-", f"--cc=ccache {MINGW}-clang",
                    "--host-cc=clang-20"]
    else:
        options += ["--cc=ccache clang-20"]

    def make(prefix: Path) -> None:
        build = release.folder / "objects" / "ffmpeg"
        shutil.rmtree(build, ignore_errors=True)
        build.mkdir(parents=True)
        run([release.unpack(archives.FFMPEG) / "configure", f"--prefix={prefix}", *options], cwd=build, env=release.environment)
        if "#define HAVE_X86ASM 1" not in (build / "config.h").read_text(encoding="utf-8"):
            raise SystemExit("[release] FFmpeg was configured without its assembly: is nasm installed?")
        run(["make", f"-j{release.jobs}", "install"], cwd=build, env=release.environment)
        if not release.windows:
            for path in (prefix / "lib").glob("lib*.so.*.*"):
                if not path.is_symlink():
                    set_origin(release, path)
    return release.built("ffmpeg", [archives.FFMPEG.sha256, options], make)


def set_origin(release: Release, path: Path) -> None:
    """The program or library finds its libraries beside itself."""
    run([release.unpack(archives.PATCHELF) / "bin" / "patchelf", "--set-rpath", "$ORIGIN", path])


def player_compiler(release: Release) -> Path:
    """The clang and lld the player's PC builds the game with, and nothing else of LLVM's release."""
    major = archives.LLVM_VERSION.split(".")[0]
    headers = f"lib/clang/{major}/include/"
    if release.windows:
        archive, programs = archives.LLVM_WINDOWS, ("bin/clang.exe", "bin/ld.lld.exe")
        builtins = None
    else:
        archive, programs = archives.LLVM_LINUX, (f"bin/clang-{major}", "bin/lld")
        builtins = f"lib/clang/{major}/lib/x86_64-unknown-linux-gnu/libclang_rt.builtins.a"

    def make(prefix: Path) -> None:
        archives.extract(archive, prefix, lambda path: path in programs or path == builtins or path.startswith(headers))
        shutil.copy2(archives.fetch(archives.LLVM_LICENCE, release.downloads), prefix / "LICENSE.TXT")
        if release.windows:
            target = prefix / "lib" / "clang" / major / "lib" / "windows"
            target.mkdir(parents=True)
            given = list(release.unpack(archives.LLVM_MINGW).glob("lib/clang/*/lib/windows/libclang_rt.builtins-x86_64.a"))
            shutil.copy2(given[0], target)
            return
        run(["strip", *(prefix / program for program in programs)])
        for link, program in {"clang": f"clang-{major}", "clang++": f"clang-{major}", "ld.lld": "lld"}.items():
            (prefix / "bin" / link).symlink_to(program)
        run([prefix / "bin" / "clang", "--version"])
        run([prefix / "bin" / "ld.lld", "--version"])
    return release.built("llvm", [archive.sha256, archives.LLVM_MINGW.sha256], make)


def rust(release: Release) -> Path:
    """cargo and rustc with the standard libraries of both systems."""
    prefix = release.work / "rust"
    pins = json.dumps([archives.RUST.sha256, archives.RUST_WINDOWS.sha256])
    stamp = prefix / "pins.json"
    if not stamp.is_file() or stamp.read_text(encoding="utf-8") != pins:
        shutil.rmtree(prefix, ignore_errors=True)
        for archive, parts in ((archives.RUST, "rustc,cargo,rust-std-x86_64-unknown-linux-gnu"),
                               (archives.RUST_WINDOWS, f"rust-std-{RUST_WINDOWS_TARGET}")):
            folder = release.unpack(archive)
            run(["bash", folder / "install.sh", f"--prefix={prefix}", "--disable-ldconfig", f"--components={parts}"])
            shutil.rmtree(release.downloads / "unpacked" / f"{archive.name}-{archive.version}")
        stamp.write_text(pins, encoding="utf-8")
    return prefix


def hlbuild(release: Release, *, windows: bool) -> Path:
    """The program that builds the game, for the build machine or for Windows."""
    target = RUST_WINDOWS_TARGET if windows else "x86_64-unknown-linux-gnu"
    objects = release.folder / "objects" / "hlbuild"
    environment = {**release.environment, "CARGO_HOME": str(release.work / "cargo"), "CARGO_TARGET_DIR": str(objects),
                   "PATH": f"{rust(release)}/bin:{release.environment['PATH']}",
                   "CARGO_TARGET_X86_64_UNKNOWN_LINUX_GNU_LINKER": "clang-20",
                   "CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_LINKER": f"{MINGW}-clang",
                   "CARGO_TARGET_X86_64_PC_WINDOWS_GNULLVM_RUSTFLAGS": "-C target-feature=+crt-static"}
    cargo = ["--release", "--locked", "--jobs", str(release.jobs), "--target", target,
             "--manifest-path", release.source / "tools" / "hlbuild" / "Cargo.toml"]
    run(["cargo", "build", *cargo], env=environment)
    return objects / target / "release" / ("hlbuild.exe" if windows else "hlbuild")


def launcher(release: Release) -> Path:
    """The launcher; returns its build folder."""
    letters = freetype(release)
    build = release.folder / "objects" / "launcher"
    release.cmake(release.source / "launcher", build, [
        f"-DSDL3_DIR={sdl(release)}/lib/cmake/SDL3", f"-DFREETYPE_LIBRARY={letters}/lib/libfreetype.a",
        f"-DFREETYPE_INCLUDE_DIRS={letters}/include/freetype2", f"-DRMLUI_SOURCE_DIR={release.unpack(archives.RMLUI)}",
        f"-DVULKAN_HEADERS={release.unpack(archives.VULKAN_HEADERS)}/include", f"-DHL_VERSION={release.version}"])
    return build


def runtime(release: Release) -> Path:
    """The game's runtime with the libraries it uses, built as the player's PC would."""
    movies, shaders, window = ffmpeg(release), glslang(release), sdl(release)
    out = release.source / "prebuilt"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir()
    rumble = archives.RENHDRUM_WINDOWS if release.windows else archives.RENHDRUM_LINUX
    shutil.copyfile(archives.fetch(rumble, release.downloads), out / ("renhdrum.dll" if release.windows else "librenhdrum.so"))
    if release.windows:
        for path in (movies / "bin").glob("*.dll"):
            shutil.copy2(path, out)
    else:
        for name in FFMPEG_LIBRARIES:
            path = (movies / "lib" / f"lib{name}.so").resolve()
            shutil.copy2(path, out / ".".join(path.name.split(".")[:3]))
    static = " ".join(map(str, sorted((shaders / "lib").glob("*.a"))))
    glslang_libraries = f"{static} -static -lc++" if release.windows else (
        f"-Wl,--start-group {static} -Wl,--end-group -Wl,-Bstatic -lstdc++ -Wl,-Bdynamic -lm -lpthread -Wl,--exclude-libs,ALL")
    headers = [window, movies, release.unpack(archives.VULKAN_HEADERS), shaders]
    environment = {**release.environment, "HL_VERSION": release.version, "HLBUILD_GLSLANG_LIBS": glslang_libraries,
                   "LLVM_ROOT": str(release.unpack(archives.LLVM_MINGW) if release.windows else player_compiler(release)),
                   "CPATH": ":".join(f"{path}/include" for path in headers),
                   "LIBRARY_PATH": f"{window}/lib:{movies}/lib"}
    builder = hlbuild(release, windows=False)
    run([builder, "runtime", "--out", out, *(("--target", "windows") if release.windows else ())], cwd=release.source, env=environment)
    run([release.tool("strip"), out / ("hl_glslang.dll" if release.windows else "libhl_glslang.so")])
    return out


def environment(release: Release) -> dict[str, str]:
    """This process's environment, with the Windows compiler on the path of a Windows release."""
    result = dict(os.environ)
    if release.windows:
        result["PATH"] = f"{release.unpack(archives.LLVM_MINGW)}/bin:{result['PATH']}"
    return result

