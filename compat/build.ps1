# Сборка локальных x86-модулей совместимости Windows 11 отдельно от VMM.
# Имена OpenGL берутся из системной библиотеки на машине сборки.
$ErrorActionPreference = 'Stop'
if ($env:VSCMD_ARG_TGT_ARCH -ne 'x86') {throw 'Use MSVC x86'}
$out=Join-Path $PSScriptRoot '..\build\compat'
New-Item -ItemType Directory -Force $out | Out-Null
Push-Location $out
try {
    $names = & dumpbin /nologo /exports "$env:windir\SysWOW64\opengl32.dll" | ForEach-Object {
        if ($_ -cmatch '^\s+\d+\s+[\dA-F]+\s+[\dA-F]+\s+((?:gl|wgl)\w+)\s*$' -and $Matches[1] -notin @('wglSwapBuffers','glOrtho','glDrawElements','glTexParameterf','glTexParameteri')) {
            $Matches[1]
        }
    }
    if ($names.Count -lt 335 -or $names.Count -gt 400) {throw "Incomplete OpenGL exports"}
    $index = 0
    $names | ForEach-Object {
        "RSE_GL($_,$index)"
        $index++
    } | Set-Content -Encoding ascii rsegl.inc
    $sdk = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Filter d3d8.h -Recurse | Select-Object -First 1
    if (!$sdk) {throw 'WinLibs d3d8.h required'}
    $header = Get-Content -Raw $sdk.FullName
    foreach($iface in 'IDirect3D8','IDirect3DDevice8') {
        $block=[regex]::Match($header,"(?s)#define INTERFACE $iface\s+.*?\};").Value
        $methods=[regex]::Matches($block,'STDMETHOD(?:_\(\w+,\s*|\()(\w+)\s*\)')
        if ($methods.Count -lt 16) {throw "Cannot read $iface"}
        $methods | ForEach-Object {"RSE_METHOD($($iface)Vtbl,$($_.Groups[1].Value))"} | Set-Content "$iface.inc" -Encoding ascii
    }
    $env:INCLUDE += ";$($sdk.DirectoryName)"
    & cl /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /c "$PSScriptRoot/enhance/projection_mask.cpp"
    if ($LASTEXITCODE) {throw "Shadow mask compile failed"}
    & "$PSScriptRoot/skin/embed_texture.ps1" -World -OutputPath "world_weights.inc"
    & "$PSScriptRoot/skin/embed_texture.ps1" -Wide -OutputPath "world_wide.inc"
    & "$PSScriptRoot/skin/embed_texture.ps1" -Character -OutputPath "character_weights.inc"
    & cl /DRSE_CLASSIC_LIGHT /I. /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /LD "$PSScriptRoot/goldsrc/client.cpp" "$PSScriptRoot/enhance/material_gl.cpp" projection_mask.obj /Fe:rseStudioClassic.dll /link /noimplib opengl32.lib user32.lib gdi32.lib
    if ($LASTEXITCODE) {throw "Classic lighting build failed"}
    & cl /I. /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /LD "$PSScriptRoot/goldsrc/client.cpp" "$PSScriptRoot/enhance/material_gl.cpp" projection_mask.obj /Fe:rseStudio.dll /link /noimplib opengl32.lib user32.lib gdi32.lib
    if ($LASTEXITCODE) {throw "Studio adapter build failed"}
    & cl /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /LD "$PSScriptRoot/sdl_depth.cpp" /Fe:rseDepth32.dll /link /noimplib opengl32.lib user32.lib
    if($LASTEXITCODE){throw 'SDL3 depth build failed'}
    $units = @{opengl='rsegl';rotation='d3drm';directdraw='ddraw';direct8='d3d8'}
    foreach ($entry in $units.GetEnumerator()) {
        & cl /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /I. /c "$PSScriptRoot\$($entry.Key).cpp"
        if ($LASTEXITCODE) {throw "Compile failed"}
        $objects=@("$($entry.Key).obj")
        if($entry.Key -eq 'opengl'){$objects+=@('projection_mask.obj','material_gl.obj')}
        & link /nologo /dll /noimplib @objects "/out:$($entry.Value).dll" dxguid.lib opengl32.lib user32.lib gdi32.lib
        if ($LASTEXITCODE) {throw "Failed $($entry.Key)"}
    }
    & cl /nologo /W4 /WX /utf-8 /O2 /MT /EHsc /std:c++17 "$PSScriptRoot\rotation_test.cpp" /Fe:rotation_test.exe
    if ($LASTEXITCODE) {throw 'Rotation test build failed'}
} finally {
    Pop-Location
}
