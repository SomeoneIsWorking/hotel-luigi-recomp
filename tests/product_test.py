"""The files that cannot include runtime/product.h say the same as it: recomplauncher.json, the desktop entry, AppRun.
    python3 tests/product_test.py"""

import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def product() -> dict[str, str]:
    return dict(re.findall(r'^#define PRODUCT_(\w+) "([^"]*)"', (ROOT / "runtime/product.h").read_text(), re.M))


if __name__ == "__main__":
    p = product()
    launcher = json.loads((ROOT / "recomplauncher.json").read_text())
    assert (launcher["name"], launcher["repo"]) == (p["NAME"], p["REPO"])
    for step in ("prepare", "start"):
        assert launcher[step]["program"][0] == f"{p['FILE']}-x86_64.AppImage"
    entry = (ROOT / f"launcher/linux/{p['ID']}.desktop").read_text().splitlines()
    assert f"Name={p['NAME']}" in entry and f"Icon={p['ID']}" in entry
    assert f"~/.local/share/{p['ID']} " in (ROOT / "launcher/linux/AppRun").read_text()
    print("product_test: ok")
