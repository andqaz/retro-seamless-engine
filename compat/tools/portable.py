"""Собирает переносимый архив RSE из результата build.cmd portable.

Выбирает ресурсы по списку, извлекает локальный WinUI из SDK и записывает
состав с SHA-256. Python нужен только на машине сборки.
"""

import hashlib
import json
import os
import subprocess
from pathlib import Path
from tempfile import NamedTemporaryFile
from urllib.parse import unquote
from zipfile import ZIP_DEFLATED, ZipFile

from compat.tools.ironwail import payload as ironwail_payload
from compat.tools.strings_pri import compile_strings

ROOT = Path(__file__).resolve().parents[2]
BUILD = ROOT / "build"
RUNTIME = "1.8.260921001"
SDL = "3.4.12"
OUTPUT = ROOT / "output" / "windows" / "RSE-1.1.0-win-x64.zip"
MODULES = ("d3d8.dll", "d3drm.dll", "rse7.dll", "rsegl.dll", "rseStudio.dll", "rseStudioClassic.dll", "ddraw.dll")
RESOURCES = (
    "Dashboard.xaml",
    "BindingRow.xaml",
    "Settings.xaml",
    "About.xaml",
    "RSE.png",
    "RSE.ico",
    "rse_projection.shader",
)


def crt_directory() -> Path:
    """Находит CRT установленного компилятора через штатный vswhere."""
    vswhere = (
        Path(os.environ["ProgramFiles(x86)"])
        / "Microsoft Visual Studio/Installer/vswhere.exe"
    )
    vs = subprocess.check_output(
        [
            str(vswhere),
            "-latest",
            "-products",
            "*",
            "-requires",
            "Microsoft.VisualStudio.Component.VC.Tools.x86.x64",
            "-property",
            "installationPath",
            "-utf8",
        ],
        encoding="utf8",
    ).strip()
    if not vs:
        raise FileNotFoundError("MSVC x64")
    redist = Path(vs) / "VC/Redist/MSVC"
    return max(
        redist.glob("*/x64/Microsoft.VC*.CRT"),
        key=lambda p: tuple(map(int, p.parents[1].name.split("."))),
    )


def package(destination: Path) -> None:
    """Пишет ZIP во временный файл и заменяет предыдущий только после проверки."""
    runtime = Path.home() / ".nuget/packages/microsoft.windowsappsdk.runtime" / RUNTIME
    sdl = ROOT / "third_party" / f"SDL3-{SDL}"
    crt = crt_directory()
    msix = runtime / "tools/MSIX/win10-x64/Microsoft.WindowsAppRuntime.1.8.msix"
    destination.parent.mkdir(parents=True, exist_ok=True)
    pending = destination.with_suffix(".partial")
    digests: dict[str, str] = {}
    try:
        with ZipFile(pending, "w", ZIP_DEFLATED, compresslevel=4) as archive:

            def add(name: str, data: bytes) -> None:
                """Отклоняет конфликтующие и выходящие за каталог пути пакета."""
                if (
                    not name
                    or "\\" in name
                    or ":" in name
                    or name.startswith("/")
                    or ".." in name.split("/")
                    or name.lower() in digests
                ):
                    raise ValueError(name)
                archive.writestr("RSE/" + name, data)
                digests[name.lower()] = hashlib.sha256(data).hexdigest()

            add("RSESkin.exe", (BUILD / "skin/RSESkin.exe").read_bytes())
            add("RSE.exe", (BUILD / "portable-obj/RSE.exe").read_bytes())
            license_text = (ROOT / "LICENSE").read_bytes()
            add("LICENSE.txt", license_text)
            add("README.txt", (ROOT / "docs/compat/README-portable.txt").read_bytes())
            for name in RESOURCES:
                source = "quake3/scripts" if name.endswith(".shader") else "launcher"
                add("resources/" + name, (ROOT / "compat" / source / name).read_bytes())
            add("resources/RSE.pri", compile_strings())
            add("modules/x64/rseDepth64.dll", (BUILD / "x64/rseDepth64.dll").read_bytes())
            add("modules/x86/rseDepth32.dll", (BUILD / "compat/rseDepth32.dll").read_bytes())
            for name, file in ironwail_payload().items():
                add("modules/ports/quake/" + name, file.read_bytes())
            for name in MODULES:
                add("modules/x86/" + name, (BUILD / "compat" / name).read_bytes())
            add("SDL3.dll", (sdl / "lib/x64/SDL3.dll").read_bytes())
            add("licenses/SDL3.txt", (sdl / "LICENSE.txt").read_bytes())
            emperor = ROOT / "third_party" / "EmperorReborn"
            add("licenses/EmperorReborn.txt", (emperor / "README.md").read_bytes() +
                b"\n" + (emperor / "license.txt").read_bytes())
            for name in ("license.txt", "NOTICE.txt"):
                add("licenses/WindowsAppRuntime-" + name, (runtime / name).read_bytes())
            for dll in sorted(crt.glob("*.dll")):
                add(dll.name, dll.read_bytes())
            with ZipFile(msix) as sdk:
                for entry in sdk.namelist():
                    if entry.endswith((".dll", ".mui", ".pri")) or entry.startswith(
                        "Microsoft.UI.Xaml/Assets/"
                    ):
                        add(unquote(entry), sdk.read(entry))
            required = {
                "microsoft.windowsappruntime.dll",
                "microsoft.ui.xaml.dll",
                "vcruntime140.dll",
                "msvcp140.dll",
                "microsoft.ui.xaml.controls.pri",
                "resources.pri",
            }
            if missing := required.difference(digests):
                raise ValueError(missing)
            manifest = {
                "WindowsAppRuntime": RUNTIME,
                "SDL3": SDL,
                "VC": crt.parents[1].name,
                "sha256": digests,
            }
            archive.writestr("RSE/components.json", json.dumps(manifest, indent=2))
        with ZipFile(pending) as check:
            if bad := check.testzip():
                raise ValueError(bad)
        pending.replace(destination)
    finally:
        pending.unlink(missing_ok=True)
    checksum = hashlib.sha256(destination.read_bytes()).hexdigest()
    destination.with_suffix(".zip.sha256").write_text(
        f"{checksum}  {destination.name}\n", encoding="ascii"
    )
    print(destination, destination.stat().st_size, checksum)


def publish_windows() -> None:
    """Обновляет файлы локальной сборки из проверенного ZIP, сохраняя данные игр."""
    package(OUTPUT)
    folder = OUTPUT.parent
    with ZipFile(OUTPUT) as archive:
        for member in archive.namelist():
            relative = member.removeprefix("RSE/")
            if relative.lower().startswith("user-data/"):
                raise ValueError(member)
            target = folder / relative
            if not target.resolve().is_relative_to(folder.resolve()):
                raise ValueError(member)
            data = archive.read(member)
            if target.is_file() and target.read_bytes() == data:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with NamedTemporaryFile(dir=target.parent, delete=False) as stream:
                pending = Path(stream.name)
            try:
                pending.write_bytes(data)
                pending.replace(target)
            finally:
                pending.unlink(missing_ok=True)
    (folder / ".rse-workspace").touch()


if __name__ == "__main__":
    publish_windows()
