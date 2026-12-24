# Отдельная сборка x86 общего конвейера DirectDraw и D3D9Ex без объектов VMM.
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..").Path
$out=Join-Path $root 'build\compat\hal7'
New-Item -ItemType Directory -Force $out|Out-Null
Push-Location $out
try {
    $client=(Get-ChildItem "$root\guest\rsed3d\*.cpp").FullName
    $camera=(Get-ChildItem "$root\third_party\EmperorReborn\*.cpp").FullName
    $hal=(Get-ChildItem "$root\src\rse\d3d*.cpp").FullName
    & cl /nologo /W4 /WX /c /MP8 /utf-8 /O2 /MT /std:c++20 /EHsc /DRSE_WIN32_LAYER "/FI$PSScriptRoot\transport.hpp" @client
    if($LASTEXITCODE){ throw 'DDraw client failed' }
    & cl /nologo /c /MP8 /utf-8 /O2 /MT /std:c++20 /EHsc /DRSE_NATIVE /DRSE_WIN32_LAYER @hal @camera "$PSScriptRoot\transport.cpp"
    if($LASTEXITCODE){throw 'D3D9 HAL failed'}
    & link /nologo /dll /out:..\rse7.dll *.obj d3d9.lib d3dcompiler.lib dxguid.lib advapi32.lib user32.lib gdi32.lib /export:DirectDrawCreate=_DirectDrawCreate@12 /export:DirectDrawCreateEx=_DirectDrawCreateEx@16 /export:DirectDrawEnumerateA=_DirectDrawEnumerateA@8 /export:DirectDrawCreateClipper=_DirectDrawCreateClipper@12
    if($LASTEXITCODE){throw 'HAL link failed'}
} finally { Pop-Location }
