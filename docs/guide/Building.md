# Building RSE 1.0.0

Use Windows 11 x64, MSVC with both x86 and x64 C++ tools, Windows SDK including cppwinrt, makepri and rc, PowerShell and Python 3.11 or newer. Use a short writable path. No games are required to compile.

1. Extract the SDL3 3.4.12 Visual C++ development package into third_party/SDL3-3.4.12. Check for include/SDL3 and lib/x64. Keep its LICENSE.txt.
2. Install WinLibs through WinGet so that its d3d8.h is available under the local WinGet Packages directory.
3. Restore Windows App SDK packages into the standard user NuGet cache. The build expects Foundation 1.8.260803002, WinUI 1.8.260803003, InteractiveExperiences 1.8.260708001, Base 1.8.251216001, Runtime 1.8.260921001 and Microsoft.Web.WebView2 with its WinMD. See the exact paths in [the launcher build](../../compat/launcher/build.ps1).
4. From the repository root run the following in a Windows command prompt.

```bat
build.cmd
python -m unittest compat.tests.test_portable
```

The build switches between MSVC environments. The legacy modules are x86. The WinUI launcher and preparation helper are x64. Python packages the runtime, licenses, compiled translations and native modules. Inspect output/windows and keep the entire directory structure when extracting the ZIP.

## Windows installer

After the portable build, install Inno Setup 6.3 or later in the 6.x series on the build machine. From the repository root run `python -m compat.tools.installer`. The packager tests the ZIP, extracts only the distribution into a temporary directory and generates the per-user setup executable and SHA256SUMS.txt under output/windows.

## Localization

The English labels are the source keys. The compiler creates eight RESW sets, runs MakePri and emits RSE.pri beside the XAML templates. The executable uses MRT Core contexts for language selection. Runtime-loaded templates receive escaped localized attributes. The Windows App Runtime has its own resources.pri. Keep the two files separate.

Source access is for study and the purposes in the [license](../../LICENSE). Mark locally modified builds as unofficial. Do not redistribute binaries or games.
