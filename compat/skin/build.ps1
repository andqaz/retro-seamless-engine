# Собирает нативный обработчик скелетных моделей для локальной и переносимой сборки.
# Использовать из MSVC x64 Native Tools. Зависимости от Python в программе нет.
param([switch]$Curvature,[switch]$Objects,[switch]$Sculpt,[switch]$Neutral)
$ErrorActionPreference='Stop'
$out=Join-Path $PSScriptRoot '../../build/skin'
$defines=@()
if($Sculpt -or $Neutral){
    $out=Join-Path $PSScriptRoot '../../build/skin-sculpt'
    $defines+=@('/DRSE_CURVATURE','/DRSE_OBJECTS','/DRSE_SCULPT')
    if($Neutral){
        $out=Join-Path $PSScriptRoot '../../build/skin-neutral'
        $defines+='/DRSE_NEUTRAL'
    }
} elseif($Objects){
    $out=Join-Path $PSScriptRoot '../../build/skin-objects'
    $defines+=@('/DRSE_CURVATURE','/DRSE_OBJECTS')
} elseif($Curvature){
    $out=Join-Path $PSScriptRoot '../../build/skin-curvature'
    $defines+='/DRSE_CURVATURE'
}
New-Item -ItemType Directory -Force $out | Out-Null
Push-Location $out
try {
    & "$PSScriptRoot/embed_texture.ps1" -OutputPath "$out/texture_weights.inc"
    $sources=(Get-ChildItem -LiteralPath $PSScriptRoot -Filter '*.cpp').FullName
    $sources+=@('model_formats','model_geometry','model_tessellation') | ForEach-Object { "$PSScriptRoot/../launcher/$_.cpp" }
    & cl /nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /WX /MP4 /I. @defines @sources "$PSScriptRoot/../launcher/model_deflate.cpp" /Fe:RSESkin.exe
    if($LASTEXITCODE){throw 'RSESkin build failed'}
    & cl /nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /WX "$PSScriptRoot/../tests/mesh_contacts.cpp" contacts.obj /Fe:mesh_contacts.exe
    if($LASTEXITCODE){throw 'Contact probe build failed'}
} finally {Pop-Location}
