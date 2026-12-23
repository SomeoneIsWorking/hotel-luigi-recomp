"""The pinned downloads a release is built from, and how they are fetched and unpacked."""

from __future__ import annotations

import hashlib
import shutil
import tarfile
import urllib.request
from collections.abc import Callable
from dataclasses import dataclass
from pathlib import Path, PurePosixPath


@dataclass(frozen=True)
class Archive:
    name: str
    version: str
    url: str
    sha256: str


def github_commit(repository: str, version: str, commit: str, sha256: str) -> Archive:
    return Archive(repository.split("/")[1], version, f"https://github.com/{repository}/archive/{commit}.tar.gz", sha256)


def github_asset(repository: str, tag: str, asset: str, sha256: str) -> Archive:
    return Archive(repository.split("/")[1], tag, f"https://github.com/{repository}/releases/download/{tag}/{asset}", sha256)


# release-3.4.18 with a WM_NAME the AppImage catalog can find (fork branch wwhd/release-3.4.18)
SDL3 = github_commit("SomeoneIsWorking/SDL", "3.4.18-wm-name", "19400c9fa93aba7027f39264f606e77ac3cd048b",
                     "17a4452643015756022b08bf1eb729da723ec61a5608ea0a9cceb72a06ac490d")
FFMPEG = github_commit("FFmpeg/FFmpeg", "7.1.5", "3a0867c2bfda4a4d4309ca1a8cbdc6175e67f587",
                       "83220fe0807da10df19714176f02ec3d3812ef0e055f69e940d01b3ad1379cdb")
GLSLANG = github_commit("KhronosGroup/glslang", "16.6.0", "e1b562a8bed273a02f30b59b66a5d499793cede5",
                        "907174a24713c6202c146f164bf81783f1fbc79c8cb821a30f18f159eb980312")
VULKAN_HEADERS = github_commit("KhronosGroup/Vulkan-Headers", "1.4.341.0", "b5c8f996196ba4aa6d8f97e52b5d3b6e70f7e4e2",
                               "7937d8ec21785736436d9ff52564db7d55992070b5ac98324472cce6e425a7ba")
FREETYPE = github_commit("freetype/freetype", "2.13.3", "42608f77f20749dd6ddc9e0536788eaad70ea4b5",
                         "68ce87bb59ea209eb7350f41a94a27519ce16b37011b475a1e62d4abee154b66")
RMLUI = github_commit("mikke89/RmlUi", "6.3", "ba95ffe8bfb6370efb2cdcca927eaad4710c5413",
                      "1541ef5577115e9368f8ed389b29f0925ef6572f326a33d378ea16c3cfa2cde8")
LIBUSB = github_asset("libusb/libusb", "v1.0.30", "libusb-1.0.30.tar.bz2",
                      "fea36f34f9156400209595e300840767ab1a385ede1dc7ee893015aea9c6dbaf")

RENHDRUM_LINUX = github_asset("trzz1214/RenHDrum", "v0.8.0", "librenhdrum-linux-x64.so",
                              "2806b99e308a6124488f89142e9e865ccd864ebac07cbcf4ed354a3e61debc5a")
RENHDRUM_WINDOWS = github_asset("trzz1214/RenHDrum", "v0.8.0", "renhdrum.dll",
                                "cbacf4eae2527bda6835b155c5d03da519723dfef4aa0b61d61ac796645c7338")

LLVM_VERSION = "23.1.4"
LLVM_LINUX = github_asset("llvm/llvm-project", f"llvmorg-{LLVM_VERSION}", f"LLVM-{LLVM_VERSION}-Linux-X64.tar.xz",
                          "25d814fda50d5fb0084b42be09605d8b1595d49d5e2e03a3345d7e112ff6f9f3")
LLVM_WINDOWS = github_asset("llvm/llvm-project", f"llvmorg-{LLVM_VERSION}",
                            f"clang+llvm-{LLVM_VERSION}-x86_64-pc-windows-msvc.tar.xz",
                            "854bffcfc84528e0ee92490ff5c178920abd358a79c3e98f053e41e3e8e4c6d2")
LLVM_LICENCE = Archive("llvm-licence", LLVM_VERSION,
                       f"https://raw.githubusercontent.com/llvm/llvm-project/llvmorg-{LLVM_VERSION}/llvm/LICENSE.TXT",
                       "8d85c1057d742e597985c7d4e6320b015a9139385cff4cbae06ffc0ebe89afee")
LLVM_MINGW = github_asset("mstorsjo/llvm-mingw", "20260922", "llvm-mingw-20260922-ucrt-ubuntu-22.04-x86_64.tar.xz",
                          "bb7bb7654b33d5aa8712acb837c963b2e0c56352560c76105270a3268c665c21")

RUST = Archive("rust", "1.99.1", "https://static.rust-lang.org/dist/rust-1.99.1-x86_64-unknown-linux-gnu.tar.xz",
               "231fcae47ee950621374725b5fc3b5441d2fbda2955ac45dd7dc816d8876cfe7")
RUST_WINDOWS = Archive("rust-std-windows", "1.99.1",
                       "https://static.rust-lang.org/dist/rust-std-1.99.1-x86_64-pc-windows-gnullvm.tar.xz",
                       "8ddc26705e13c46530c898524b0d2657b7d416a25e8d9ffe369a97b23a619bf6")

APPIMAGETOOL = github_asset("AppImage/appimagetool", "1.9.1", "appimagetool-x86_64.AppImage",
                            "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0")
APPIMAGE_RUNTIME = github_asset("AppImage/type2-runtime", "20251108", "runtime-x86_64",
                                "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d")
PATCHELF = github_asset("NixOS/patchelf", "0.19.1", "patchelf-0.19.1-x86_64.tar.gz",
                        "a6818fef80128fb354423234ecacdcca3e993913d774e5d8346bc63f70fed4cf")


class _Hashed:
    """A download that is hashed as it is read."""

    def __init__(self, stream) -> None:
        self.stream = stream
        self.hash = hashlib.sha256()

    def read(self, size: int = -1) -> bytes:
        data = self.stream.read(size)
        self.hash.update(data)
        return data


def _check(archive: Archive, digest: str) -> None:
    if digest != archive.sha256:
        raise SystemExit(f"[release] {archive.url} has SHA-256 {digest}, not {archive.sha256}")


def fetch(archive: Archive, cache: Path) -> Path:
    """The downloaded file, checked against its SHA-256."""
    cache.mkdir(parents=True, exist_ok=True)
    path = cache / f"{archive.name}-{archive.version}-{archive.url.rsplit('/', 1)[1]}"
    if not path.is_file():
        partial = path.with_name(path.name + ".part")
        print(f"[release] downloading {archive.url}", flush=True)
        with urllib.request.urlopen(archive.url) as response, partial.open("wb") as out:
            shutil.copyfileobj(response, out)
        partial.replace(path)
    _check(archive, hashlib.sha256(path.read_bytes()).hexdigest())
    return path


def unpack(archive: Archive, cache: Path) -> Path:
    """The archive's folder, unpacked once."""
    destination = cache / "unpacked" / f"{archive.name}-{archive.version}"
    if not destination.is_dir():
        partial = destination.with_name(destination.name + ".part")
        shutil.rmtree(partial, ignore_errors=True)
        with tarfile.open(fetch(archive, cache)) as bundle:
            bundle.extractall(partial, filter="tar")  # `data` in Python 3.10 refuses relative links that stay inside
        partial.rename(destination)
    children = list(destination.iterdir())
    return children[0] if len(children) == 1 and children[0].is_dir() else destination


def extract(archive: Archive, destination: Path, wanted: Callable[[str], bool]) -> None:
    """The members of a large archive whose path below its top folder is `wanted`, without keeping the download."""
    print(f"[release] reading {archive.url}", flush=True)
    with urllib.request.urlopen(archive.url) as response:
        stream = _Hashed(response)
        with tarfile.open(fileobj=stream, mode="r|xz") as bundle:
            for member in bundle:
                path = str(PurePosixPath(*PurePosixPath(member.name).parts[1:]))
                if wanted(path):
                    bundle.extract(member.replace(name=path), destination, filter="data")
        while stream.read(1 << 20):
            pass
    _check(archive, stream.hash.hexdigest())
