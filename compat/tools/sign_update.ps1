# Подпись манифеста официального установщика для клиента из updates.cpp.
# Использует существующий закрытый ключ Windows текущего пользователя.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$header = Get-Content "$root\compat\launcher\updates.hpp" -Raw
$version = [regex]::Match($header, 'current\[\]="(\d+\.\d+\.\d+)"').Groups[1].Value
$expected = [regex]::Match($header, 'publicKey\[\]="([a-f0-9]{144})"').Groups[1].Value
$target = "$root\output\windows"
$file = Get-Item "$target\RSE-$version-Setup-x64.exe"
if ($file.VersionInfo.FileVersion.Trim() -ne "$version.0") { throw 'Wrong setup version' }
$digest = (Get-FileHash $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
$payload = "RSE1 $version $($file.Length) $digest"
$key = [Security.Cryptography.CngKey]::Open('RSE.Release.P256')
try {
    $blob = $key.Export([Security.Cryptography.CngKeyBlobFormat]::EccPublicBlob)
    if ([BitConverter]::ToString($blob).Replace('-', '') -ne $expected) { throw 'Wrong signing key' }
    $signer = [Security.Cryptography.ECDsaCng]::new($key)
    try {
        $signature = $signer.SignData([Text.Encoding]::ASCII.GetBytes($payload), [Security.Cryptography.HashAlgorithmName]::SHA256)
        $hex = [BitConverter]::ToString($signature).Replace('-', '').ToLowerInvariant()
        [IO.File]::WriteAllText("$target\RSE-update.txt", "$payload`n$hex", [Text.Encoding]::ASCII)
    } finally { $signer.Dispose() }
} finally { $key.Dispose() }
