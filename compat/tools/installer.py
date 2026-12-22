"""Создаёт Inno Setup для RSE из проверенного ZIP, без пользовательских файлов.

Использует тесты переносимой сборки и отдельную временную папку. Сохраняет
установщик и контрольные суммы двух вариантов рядом с исходным архивом.
"""

import hashlib
import os
import shutil
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from compat.tools.portable import OUTPUT, ROOT


def compiler() -> Path:
    """Находит Inno Setup 6 в PATH или стандартном каталоге установки."""
    command = shutil.which("ISCC.exe")
    if command:
        return Path(command)
    for parent in (Path(os.environ["LOCALAPPDATA"]) / "Programs", Path(os.environ["ProgramFiles(x86)"])):
        path = parent / "Inno Setup 6/ISCC.exe"
        if path.is_file():
            return path
    raise FileNotFoundError("Install Inno Setup 6.3 or newer (6.x)")


def build() -> None:
    """Проверяет архив, компилирует EXE и публикует его после успешной сборки."""
    if not OUTPUT.is_file():
        raise FileNotFoundError(OUTPUT)
    subprocess.run([sys.executable, "-m", "unittest", "compat.tests.test_portable"], cwd=ROOT, check=True)
    script = Path(__file__).with_name("windows.iss")
    with TemporaryDirectory(dir=OUTPUT.parent) as temp:
        stage = Path(temp)
        with ZipFile(OUTPUT) as archive:
            archive.extractall(stage)
        subprocess.run(
            [str(compiler()), "/Q", f"/O{stage}", f"/DPayload={stage / 'RSE'}", str(script)],
            check=True,
        )
        setup, = stage.glob("*.exe")
        checksums = stage / "SHA256SUMS.txt"
        checksums.write_text("".join(
            f"{hashlib.sha256(file.read_bytes()).hexdigest()}  {file.name}\n"
            for file in (setup, OUTPUT)
        ), encoding="ascii")
        for file in (setup, checksums):
            file.replace(OUTPUT.parent / file.name)


if __name__ == "__main__":
    build()
