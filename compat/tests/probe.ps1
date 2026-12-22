# Отдельная диагностическая DLL x86. Нужна таблица экспортов из compat/build.ps1.
$ErrorActionPreference='Stop'
Push-Location "$PSScriptRoot\..\..\build\compat"
try {
    & cl /nologo /W4 /WX /wd4191 /utf-8 /O2 /MT /EHsc /std:c++17 /I. /DRSE_FRAME_PROBE /LD "$PSScriptRoot\..\opengl.cpp" projection_mask.obj material_gl.obj /Fo:probe.obj /Fe:rseprobe.dll /link /noimplib opengl32.lib user32.lib gdi32.lib
    if($LASTEXITCODE){throw 'WGL diagnostic build failed'}
} finally {Pop-Location}
