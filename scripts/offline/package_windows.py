"""Package this fork's staged Windows x64 client and server for offline play.

Run on Windows with MinGW-w64 on PATH, after building the game:
    python package_windows.py <portable-package-directory> <output.zip>
Use --cc to select a specific x86_64 MinGW-w64 compiler.
"""

import argparse
from pathlib import Path
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path, help="Clean extracted or staged DDNet Windows x64 package")
    parser.add_argument("output", type=Path)
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()
    assets = Path(__file__).resolve().parent
    for name in ("DDNet.exe", "DDNet-Server.exe", "license.txt", "data/maps/Tutorial.map"):
        if not (args.game / name).is_file():
            parser.error(f"Missing {name} in {args.game}")

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as tmp:
        launcher = Path(tmp) / "Play-Offline.exe"
        subprocess.run([
            args.cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-municode",
            "-mwindows", "-s", "-o", str(launcher), str(assets / "launcher.c"),
            "-lole32", "-luser32",
        ], check=True)
        archive = Path(tmp) / "game.zip"
        with ZipFile(archive, "w", compression=ZIP_DEFLATED, compresslevel=6) as output:
            for name in ("DDNet.exe", "DDNet-Server.exe", "license.txt"):
                output.write(args.game / name, "DDNet-Offline/" + name)
            for library in sorted(args.game.glob("*.dll")):
                output.write(library, "DDNet-Offline/" + library.name)
            for resource in sorted((args.game / "data").rglob("*")):
                if resource.is_file():
                    output.write(resource, "DDNet-Offline/" + resource.relative_to(args.game).as_posix())
            for extra in (launcher, assets / "storage.cfg", assets / "README-zh-CN.txt"):
                output.write(extra, "DDNet-Offline/" + extra.name)
        archive.replace(args.output)


if __name__ == "__main__":
    main()
