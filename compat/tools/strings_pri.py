"""Компилирует переводы RSE в отдельный индекс MRT Core, сохраняя PRI самой WinUI."""

import json
import os
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[2]
LANGUAGES = ("ru", "kk", "de", "es", "fr", "pt", "zh")
TAGS = {"zh": "zh-Hans", "pt": "pt-BR", "en": "en-US"}


def compile_strings() -> bytes:
    """Проверяет единый набор ключей и возвращает PRI, созданный Windows SDK."""
    sdk = Path(os.environ["ProgramFiles(x86)"]) / "Windows Kits/10/bin"
    tool = max(
        sdk.glob("10.*/x64/makepri.exe"),
        key=lambda p: tuple(map(int, p.parents[1].name.split("."))),
    )
    source = ROOT / "compat/launcher/locales"
    catalogs = {
        lang: json.loads((source / f"{lang}.json").read_text("utf8"))
        for lang in LANGUAGES
    }
    keys = sorted(catalogs["ru"])
    catalogs["en"] = {key: key for key in keys}
    with TemporaryDirectory() as temp:
        folder = Path(temp)
        for lang, catalog in catalogs.items():
            if sorted(catalog) != keys:
                raise ValueError(f"Incomplete RSE localization: {lang}")
            path = folder / "app/Strings" / TAGS.get(lang, lang)
            path.mkdir(parents=True)
            root = ET.Element("root")
            for index, key in enumerate(keys):
                item = ET.SubElement(
                    root, "data", name=f"Label{index}", **{"xml:space": "preserve"}
                )
                ET.SubElement(item, "value").text = catalog[key]
            ET.ElementTree(root).write(
                path / "Resources.resw", encoding="utf-8", xml_declaration=True
            )
        subprocess.run(
            [tool, "createconfig", "/cf", "config.xml", "/dq", "en-US"],
            cwd=folder,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        # В автономной сборке все языки должны находиться в одном файле.
        config = ET.parse(folder / "config.xml")
        for group in config.findall("packaging"):
            config.getroot().remove(group)
        config.write(folder / "config.xml", encoding="utf-8", xml_declaration=True)
        subprocess.run(
            [
                tool,
                "new",
                "/pr",
                "app",
                "/cf",
                "config.xml",
                "/of",
                "RSE.pri",
                "/in",
                "RSE",
                "/o",
            ],
            cwd=folder,
            check=True,
            stdout=subprocess.DEVNULL,
        )
        return (folder / "RSE.pri").read_bytes()


if __name__ == "__main__":
    (Path.cwd() / "RSE.pri").write_bytes(compile_strings())
