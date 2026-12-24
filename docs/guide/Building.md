# Building RSE 1.1.0

Use Windows 11 x64, MSVC with both x86 and x64 C++ tools, Windows SDK including cppwinrt, makepri and rc, PowerShell and Python 3.11 or newer. Use a short writable path. No games are required to compile.

1. Extract the SDL3 3.4.12 Visual C++ development package into third_party/SDL3-3.4.12. Check for include/SDL3 and lib/x64. Keep its LICENSE.txt.
2. Install WinLibs through WinGet so that its d3d8.h is available under the local WinGet Packages directory.
3. Restore Windows App SDK packages into the standard user NuGet cache. The build expects Foundation 1.8.260803002, WinUI 1.8.260803003, InteractiveExperiences 1.8.260708001, Base 1.8.251216001, Runtime 1.8.260921001 and Microsoft.Web.WebView2 with its WinMD. See the exact paths in [the launcher build](../../compat/launcher/build.ps1).
4. Install CMake, Git and tar. The portable build fetches a pinned Ironwail source archive, verifies its SHA-256, applies the RSE patch and includes the modified source alongside the engine. Quake game data is not included.
5. From the repository root run the following in a Windows command prompt.

```bat
build.cmd
python -m unittest compat.tests.test_portable
```

The build switches between MSVC environments. The legacy modules are x86. The WinUI launcher and preparation helper are x64. Python packages the runtime, licenses, compiled translations and native modules. Inspect output/windows and keep the entire directory structure when extracting the ZIP.

## Windows installer

After the portable build, install Inno Setup 6.3 or later in the 6.x series on the build machine. From the repository root run `python -m compat.tools.installer`. The packager tests the ZIP, extracts only the distribution into a temporary directory and generates the per-user setup executable and SHA256SUMS.txt under output/windows.

## Official release updates

The official Windows client reads `RSE-update.txt` from the latest stable GitHub release. The manifest contains an ASCII line (`RSE1 VERSION SIZE SHA256`), one LF, then a hex-encoded P-256 signature over the line without LF (SHA-256, P1363). There is no trailing newline. The client checks the embedded public key, compares numeric versions, downloads the versioned setup over HTTPS and checks the length and hash again before launch. This signature is separate from Windows Authenticode.

For official releases, build both distributions, then run `powershell -NoProfile -ExecutionPolicy Bypass -File compat/tools/sign_update.ps1` under the signing account. The matching CNG key is required only for release signing. Never regenerate it for an existing release channel. Loss of that key requires a manual upgrade to establish new trust. Publish the EXE, ZIP, SHA256SUMS.txt and RSE-update.txt together under a stable vX.Y.Z tag. Run `compat/tests/update_test.cpp` linked with `compat/launcher/updates.cpp` from the repo root after signing. Locally modified builds should disable automatic updates to avoid replacement by an official release.

## Localization

The English labels are the source keys. The compiler creates eight RESW sets, runs MakePri and emits RSE.pri beside the XAML templates. The executable uses MRT Core contexts for language selection. Runtime-loaded templates receive escaped localized attributes. The Windows App Runtime has its own resources.pri. Keep the two files separate.

Source access is for study and the purposes in the [license](../../LICENSE). Mark locally modified builds as unofficial. Do not redistribute binaries or games.
