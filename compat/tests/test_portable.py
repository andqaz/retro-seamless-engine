"""Проверяет целостность поставки WinUI, разрядность модулей и отсутствие данных игр.

Тест читает готовый архив, не устанавливает пакеты и не запускает приложения.
На машине без сборки проверка пропускается при обычном обнаружении тестов.
"""

import hashlib
import json
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from zipfile import ZipFile

from compat.tools.portable import MODULES, OUTPUT, RESOURCES
from compat.tools.strings_pri import LANGUAGES, ROOT, TAGS


@unittest.skipUnless(OUTPUT.is_file(), "Build portable ZIP first")
class PortableTests(unittest.TestCase):
    """Контракт переносимой сборки RSE для Windows x64."""

    def test_inventory(self) -> None:
        """Сверяет контрольные суммы ZIP и файлов с перечнем поставки."""
        expected = OUTPUT.with_suffix(".zip.sha256").read_text().split()[0]
        self.assertEqual(hashlib.sha256(OUTPUT.read_bytes()).hexdigest(), expected)
        with ZipFile(OUTPUT) as archive:
            inventory = json.loads(archive.read("RSE/components.json"))["sha256"]
            actual = {}
            for path in archive.namelist():
                self.assertTrue(path.startswith("RSE/"))
                key = path[4:].lower()
                self.assertNotIn(key, actual)
                self.assertNotIn("..", key.split("/"))
                self.assertFalse(key.startswith(("user-data/", "build/", "docs/")))
                self.assertFalse(key.endswith((".obj", ".pdb", ".py", ".bak")))
                if key != "components.json":
                    actual[key] = hashlib.sha256(archive.read(path)).hexdigest()
            self.assertEqual(actual, inventory)

    def test_no_game_payload(self) -> None:
        """Разрешает только сам лаунчер, библиотеки, ресурсы интерфейса и лицензии."""
        allowed = {
            "resources/RSE.pri",
            "RSE.exe",
            "RSESkin.exe",
            "LICENSE.txt",
            "README.txt",
            "components.json",
            "licenses/SDL3.txt",
            "licenses/EmperorReborn.txt",
            "licenses/WindowsAppRuntime-license.txt",
            "licenses/WindowsAppRuntime-NOTICE.txt",
            "Microsoft.UI.Xaml/Assets/map.html",
            "Microsoft.UI.Xaml/Assets/NoiseAsset_256x256_PNG.png",
            "resources/Dashboard.xaml",
            "resources/BindingRow.xaml",
            "resources/Settings.xaml",
            "resources/About.xaml",
            "resources/RSE.ico",
            "resources/RSE.png",
            "resources/rse_projection.shader",
            "modules/ports/quake/ironwail.exe",
            "modules/ports/quake/ironwail.pak",
            "modules/ports/quake/LICENSE.txt",
            "modules/ports/quake/SDL2.txt",
            "modules/ports/quake/source.zip",
        }
        with ZipFile(OUTPUT) as archive:
            for path in archive.namelist():
                name = path.removeprefix("RSE/")
                if name not in allowed:
                    self.assertTrue(
                        name.lower().endswith((".dll", ".mui", ".pri")), name
                    )

    def test_instructions(self) -> None:
        """Проверяет наличие автономной инструкции и отсутствие путей разработчика."""
        with ZipFile(OUTPUT) as archive:
            license_text = archive.read("RSE/LICENSE.txt")
            self.assertIn(b"RSE Source Available License 1.1", license_text)
            self.assertFalse(
                any("/wiki/" in name.lower() for name in archive.namelist())
            )
            dashboard = archive.read("RSE/resources/Dashboard.xaml")
            self.assertNotRegex(dashboard, rb"OpenGuide|WelcomeGuide|RSE Wiki")
            guide = archive.read("RSE/README.txt").decode("utf8")
            for text in (
                "Windows 11 x64",
                "RSE.exe",
                "Back up now",
                "roll back",
                "user-data",
            ):
                self.assertIn(text, guide)
            self.assertNotRegex(guide, r"(?i)[a-z]:[\\/]")

    def test_languages(self) -> None:
        """Сверяет набор ключей, переключатель WinUI внутри ZIP."""
        with ZipFile(OUTPUT) as archive:
            base = "RSE/resources/"
            settings = ET.fromstring(archive.read(base + "Settings.xaml"))
            name = "{http://schemas.microsoft.com/winfx/2006/xaml}Name"
            picker = next(x for x in settings.iter() if x.get(name) == "LanguageChoice")
            codes = ["en", "zh", "es", "fr", "pt", "ru", "de", "kk"]
            labels = [
                "English",
                "简体中文",
                "Español",
                "Français",
                "Português (Brasil)",
                "Русский",
                "Deutsch",
                "Қазақша",
            ]
            self.assertEqual(
                [item.get("Content") for item in picker], ["Windows language", *labels]
            )
            header = Path(__file__).parents[1] / "launcher/localization.hpp"
            catalog = header.read_text("utf8").split("codes[]=", 1)[1].split(";", 1)[0]
            self.assertEqual(re.findall(r'L"([a-z]+)"', catalog), ["auto", *codes])
            pri = archive.read(base + "RSE.pri")
            self.assertTrue(pri.startswith(b"mrm_pri"))
            locales = ROOT / "compat/launcher/locales"
            reference = json.loads((locales / "ru.json").read_text("utf8"))
            for lang in LANGUAGES:
                data = json.loads((locales / f"{lang}.json").read_text("utf8"))
                self.assertEqual(data.keys(), reference.keys())
                for key, value in data.items():
                    self.assertIsInstance(value, str)
                    self.assertTrue(value.strip(), (lang, key))
                    self.assertNotRegex(value, r"[{}\x00-\x1f⁇]")

    def test_localization_coverage(self) -> None:
        """Ищет пропуски в подписях XAML и прямых вызовах label в C++."""
        source = ROOT / "compat/launcher"
        catalog = json.loads((source / "locales/ru.json").read_text("utf8"))
        fixed = {
            "Deutsch",
            "English",
            "Español",
            "Français",
            "Português (Brasil)",
            "Direct3D 11",
            "DualShock",
            "GitHub",
            "Steam",
            "GOG",
            "Steam / GOG",
            "goggame-*.info …",
            "RSE Surface CNN · 4×",
            "RSE",
            "RSE Enhance",
            "RSE Geometry Engine",
            "RSE Source Available License 1.1",
            "Retro Seamless Engine",
            "WASD → ↑ ← ↓ →  ·  F8",
            "Xbox",
            "© 2026 Andrey Komarov",
        }
        props = {
            "Text",
            "Content",
            "Header",
            "PlaceholderText",
            "ToolTipService.ToolTip",
            "AutomationProperties.Name",
            "OnContent",
            "OffContent",
            "CloseButtonText",
            "Title",
            "Subtitle",
            "PrimaryButtonText",
            "SecondaryButtonText",
        }
        for file in source.glob("*.xaml"):
            for node in ET.parse(file).iter():
                for key, value in node.attrib.items():
                    if key not in props or value in fixed or value.startswith("{"):
                        continue
                    if re.search("[a-zA-Z]", value) and not re.fullmatch(
                        r"\d+ FPS", value
                    ):
                        self.assertIn(value, catalog, file.name)
        for file in source.glob("*.cpp"):
            for key in re.findall(r'label\(L"([^"]+)"', file.read_text("utf8")):
                self.assertIn(key, catalog, file.name)

    def test_compiled_translations(self) -> None:
        """Сопоставляет каждый перевод из готового индекса MRT с исходным каталогом."""
        tools = list(
            Path("C:/Program Files (x86)/Windows Kits/10/bin").glob(
                "10.*/x64/makepri.exe"
            )
        )
        tool = shutil.which("makepri") or (str(max(tools)) if tools else None)
        if not tool:
            self.skipTest("Windows SDK required for PRI dump")
        with tempfile.TemporaryDirectory() as temp, ZipFile(OUTPUT) as archive:
            pri = archive.extract("RSE/resources/RSE.pri", temp)
            dump = Path(temp) / "dump.xml"
            subprocess.run(
                [tool, "dump", "/if", pri, "/of", dump, "/dt", "detailed"],
                check=True,
                stdout=subprocess.DEVNULL,
            )
            resources = ET.parse(dump).findall(".//NamedResource")
            catalogs = {
                TAGS.get(code, code): json.loads(
                    (ROOT / "compat/launcher/locales" / f"{code}.json").read_text(
                        "utf8"
                    )
                )
                for code in LANGUAGES
            }
            seen = set()
            for resource in resources:
                values = {
                    c.find(".//Qualifier").get("value"): c.findtext("Value")
                    for c in resource.findall("Candidate")
                }
                key = values.pop("en-US")
                self.assertEqual(
                    values, {code: data[key] for code, data in catalogs.items()}, key
                )
                seen.add(key)
            self.assertEqual(seen, set(catalogs["ru"]))

    def test_unique_xaml_names(self) -> None:
        """Исключает конфликты FindName в одном шаблоне WinUI."""
        name = "{http://schemas.microsoft.com/winfx/2006/xaml}Name"
        with ZipFile(OUTPUT) as archive:
            for item in RESOURCES:
                if item.endswith(".xaml"):
                    tree = ET.fromstring(archive.read("RSE/resources/" + item))
                    ids = [
                        node.attrib[name] for node in tree.iter() if name in node.attrib
                    ]
                    self.assertEqual(len(ids), len(set(ids)), item)

    def test_native_components(self) -> None:
        """Проверяет локальную регистрацию WinUI и модули обеих архитектур."""
        with ZipFile(OUTPUT) as archive:

            def machine(name: str) -> int:
                data = archive.read("RSE/" + name)
                offset = struct.unpack_from("<I", data, 60)[0]
                self.assertEqual(data[offset : offset + 4], b"PE\0\0")
                return struct.unpack_from("<H", data, offset + 4)[0]

            for name in (
                "RSE.exe",
                "RSESkin.exe",
                "SDL3.dll",
                "Microsoft.WindowsAppRuntime.dll",
                "Microsoft.ui.xaml.dll",
                "vcruntime140.dll",
                "msvcp140.dll",
            ):
                self.assertEqual(machine(name), 0x8664)
            for name in MODULES:
                self.assertEqual(machine("modules/x86/" + name), 0x14C)
            self.assertTrue(archive.read("RSE/resources.pri").startswith(b"mrm_pri"))
            for name in RESOURCES:
                self.assertTrue(archive.read("RSE/resources/" + name))
            binary = archive.read("RSE/RSE.exe")
            self.assertNotIn(b"Microsoft.WindowsAppRuntime.Bootstrap.dll", binary)
            self.assertIn(b"Microsoft.UI.Xaml.Application", binary)
