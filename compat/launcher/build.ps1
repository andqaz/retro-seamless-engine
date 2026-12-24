# Собирает автономный x64-клиент WinUI 3 с проекциями C++/WinRT из локального SDK.
param([ValidateSet('RSE','RSE.next')][string]$OutputName='RSE',[switch]$Portable)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..").Path
$target=Join-Path $root 'build\launcher'
$defines=@()
if($Portable) {
    $target=Join-Path $root 'build\portable-obj'
    $defines+='/DRSE_PORTABLE'
}
$sdl=Join-Path $root 'third_party/SDL3-3.4.12'
$nuget=Join-Path $env:USERPROFILE '.nuget\packages'
$foundation="$nuget\microsoft.windowsappsdk.foundation\1.8.260803002"
$ui="$nuget\microsoft.windowsappsdk.winui\1.8.260803003"
$ix="$nuget\microsoft.windowsappsdk.interactiveexperiences\1.8.260708001"
New-Item -ItemType Directory -Force $target|Out-Null
Push-Location $target
try {
    if (!(Test-Path 'include\winrt\Microsoft.UI.Xaml.h')) {
        $web=(Get-ChildItem "$nuget\microsoft.web.webview2\*\lib\Microsoft.Web.WebView2.Core.winmd" | Sort-Object FullName | Select-Object -Last 1).FullName
        & cppwinrt -in sdk -in "$ui\metadata" -in "$ix\metadata\10.0.18362.0" -in "$foundation\metadata" -in $web -out include
        if($LASTEXITCODE){throw 'Projection generation failed'}
    }
    $files=(Get-ChildItem "$PSScriptRoot\*.cpp").FullName
    & rc.exe /nologo "/i$PSScriptRoot" /foRSE.res "$PSScriptRoot\RSE.rc"
    if($LASTEXITCODE){throw 'RSE icon compilation failed'}
    $libs=@('RSE.res')
    if($Portable){
        $msix="$nuget\microsoft.windowsappsdk.runtime\1.8.260921001\tools\MSIX\win10-x64\Microsoft.WindowsAppRuntime.1.8.msix"
        $sdkDir=Join-Path $target 'runtime'
        New-Item -ItemType Directory -Force $sdkDir | Out-Null
        & tar.exe -xf $msix -C $sdkDir AppxManifest.xml '*.dll'
        if($LASTEXITCODE){throw 'Runtime extraction failed'}
        & msbuild.exe "$PSScriptRoot\portable.proj" /nologo /v:minimal "/p:ContentDir=$sdkDir"
        if($LASTEXITCODE){throw 'WinRT manifest generation failed'}
        $libs+=@('/MANIFEST:EMBED',"/MANIFESTINPUT:$sdkDir\runtime.manifest")
    }
    if(!$Portable){ $libs+="$foundation\lib\native\x64\Microsoft.WindowsAppRuntime.Bootstrap.lib" }
    & cl @defines /nologo /W4 /EHsc /bigobj /utf-8 /std:c++20 /O1 /MP4 /MD /permissive- /DUNICODE /D_UNICODE /Iinclude /I"$sdl/include" /I"$foundation\include" /I"$ui\include" @files "/Fe:$OutputName.exe" /link /MAP /SUBSYSTEM:WINDOWS "$sdl/lib/x64/SDL3.lib" windowsapp.lib user32.lib shell32.lib advapi32.lib @libs
    if($LASTEXITCODE){throw 'WinUI build failed'}
    $depthDir=Join-Path $root 'build/x64'
    New-Item -ItemType Directory -Force $depthDir | Out-Null
    & cl /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /LD "$PSScriptRoot/../sdl_depth.cpp" "/Fe:$depthDir/rseDepth64.dll" /link /noimplib opengl32.lib user32.lib
    if($LASTEXITCODE){throw 'SDL2 depth build failed'}
    & "$PSScriptRoot\..\skin\build.ps1"
    if($Portable){ return }
    python "$root/compat/tools/strings_pri.py"
    if($LASTEXITCODE){throw "RSE localization build failed"}
    Copy-Item "$root\LICENSE" .\LICENSE.txt -Force
    Copy-Item "$root\build\skin\RSESkin.exe" . -Force
    # Запущенные проверки могут держать DLL открытой. Заменяем только изменившийся файл.
    foreach ($runtime in @("$sdl/lib/x64/SDL3.dll", "$foundation\runtimes\win-x64\native\Microsoft.WindowsAppRuntime.Bootstrap.dll")) {
        $installed = Join-Path $target ([IO.Path]::GetFileName($runtime))
        if (!(Test-Path -LiteralPath $installed) -or
            ![Linq.Enumerable]::SequenceEqual([IO.File]::ReadAllBytes($runtime), [IO.File]::ReadAllBytes($installed))) {
            Copy-Item -LiteralPath $runtime -Destination .
        }
    }
    Copy-Item "$sdl/LICENSE.txt" SDL3-LICENSE.txt
    Copy-Item "$PSScriptRoot\*.xaml","$PSScriptRoot\RSE.ico","$PSScriptRoot\RSE.png" . -Force
    Copy-Item "$PSScriptRoot\..\quake3\scripts\rse_projection.shader" . -Force
} finally {Pop-Location}
