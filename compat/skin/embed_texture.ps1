# Преобразует обученные параметры RSE 2× в таблицы C++ для RSESkin и OpenGL.
# Проверяет форму каждого слоя до компиляции, использует десятичную точку при любой локали.
param([Parameter(Mandatory)][string]$OutputPath, [switch]$Wide, [switch]$World, [switch]$Character)
$ErrorActionPreference = 'Stop'
$source = if ($Wide) { 'world_wide.json' } elseif ($Character) { 'character_weights.json' } elseif ($World) { 'world_weights.json' } else { 'texture_weights.json' }
$weights = Get-Content "$PSScriptRoot/../textures/$source" -Raw | ConvertFrom-Json
$lines = @("/** Таблицы модели RSE 2×, автоматически полученные из $source. */")
function Format-Row($values, $count) {
    if ($values.Count -ne $count) {throw 'Invalid texture layer width'}
    ($values | ForEach-Object {([double]$_).ToString('E9',[Globalization.CultureInfo]::InvariantCulture)+'f'}) -join ','
}
$layers=@(@(0,25,48),@(2,48,32),@(4,32,4))
if($Wide){$layers=@(@(0,25,96),@(2,96,64),@(4,64,4))}
foreach ($layer in $layers) {
    $id,$n,$m=$layer
    $matrix=$weights."$id.weight"
    if ($matrix.Count -ne $m) {throw 'Invalid texture layer height'}
    $lines+="constexpr float w$id[$m][$n]={"
    foreach ($row in $matrix) { $lines+='{'+(Format-Row $row $n)+'},' }
    $lines+='};'
    $lines+="constexpr float b$id[$m]={"+(Format-Row $weights."$id.bias" $m)+'};'
}
$lines | Set-Content -LiteralPath $OutputPath -Encoding utf8
