"""Собирает движок RSE для Quake из закреплённой ревизии Ironwail.

Пакет переносимого лаунчера получает отдельный движок, его зависимости и
исходники изменённой сборки. Игровые архивы пользователя не читаются.
"""
import re
import subprocess
from hashlib import sha256
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZIP_DEFLATED, ZipFile

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "build/ports"
SOURCE = WORK / "ironwail"
CHECKSUM = "1abe69a27d61fa3c7f55a27cb621d6ae60e9695d2eb0c1b0a00e1dd242bc46a9"


def _sources(target: Path) -> None:
    """Сохраняет изменённые исходники движка и транзитивные заголовки RSE."""
    pending = [ROOT / "compat/bsp" / name for name in ("pose.cpp", "probe.cpp", "ironwail.inc")]
    seen = set()
    with ZipFile(target, "w", ZIP_DEFLATED) as z:
        for file in SOURCE.rglob("*"):
            if file.is_file():
                z.write(file, file.relative_to(ROOT))
        while pending:
            file = pending.pop().resolve()
            if file in seen:
                continue
            seen.add(file)
            z.write(file, file.relative_to(ROOT))
            for inc in re.findall(r'^\s*#include\s*"([^"]+)"', file.read_text("utf8"), re.MULTILINE):
                pending.append(file.parent / inc)
        z.writestr("BUILD.txt", "Modified Ironwail with RSE lighting. See build/ports/ironwail/LICENSE.txt.\n"
                   "cmake -S build/ports/ironwail -B out -A x64 -DCMAKE_POLICY_VERSION_MINIMUM=3.5\n"
                   "cmake --build out --config Release\n")


def payload() -> dict[str, Path]:
    """Возвращает файлы сборки, завершая упаковку при отсутствии движка."""
    release = WORK / "compiled/Release"
    files = {p.name: p for p in release.glob("*.dll")}
    files.update({"ironwail.exe": release / "ironwail.exe", "SDL2.dll": release / "SDL2.dll",
                  "ironwail.pak": SOURCE / "Quake/ironwail.pak", "LICENSE.txt": SOURCE / "LICENSE.txt",
                  "SDL2.txt": SOURCE / "Windows/SDL2/LICENSE.txt", "source.zip": WORK / "source.zip"})
    if not all(p.is_file() for p in files.values()):
        raise FileNotFoundError("Run python -m compat.tools.ironwail before packaging RSE")
    return files


def build() -> None:
    """Проверяет архив до извлечения, применяет патч и запускает CMake x64."""
    WORK.mkdir(parents=True, exist_ok=True)
    archive = WORK / "iron.tar.gz"
    patches = ROOT / "compat/bsp/ports"
    revision = dict(row.split() for row in (patches / "versions.txt").read_text().splitlines())["ironwail"]
    if not archive.exists():
        with urlopen(f"https://codeload.github.com/andrei-drexler/ironwail/tar.gz/{revision}", timeout=90) as response:
            archive.write_bytes(response.read())
    if sha256(archive.read_bytes()).hexdigest() != CHECKSUM:
        raise ValueError("Ironwail source checksum mismatch")
    SOURCE.mkdir(exist_ok=True)
    subprocess.run(["tar", "-xf", archive, "-C", SOURCE, "--strip-components", "1"], check=True)
    subprocess.run(["git", "apply", "--unidiff-zero", patches / "ironwail.patch"], cwd=SOURCE, check=True)
    output = WORK / "compiled"
    subprocess.run(["cmake", "-S", SOURCE, "-B", output, "-A", "x64",
                    "-DCMAKE_POLICY_VERSION_MINIMUM=3.5"], check=True)
    subprocess.run(["cmake", "--build", output, "--config", "Release", "--parallel", "6"], check=True)
    _sources(WORK / "source.zip")


if __name__ == "__main__":
    build()
