# SPDX-License-Identifier: MIT
# Run with PowerShell 7 from the repository after dotnet restore --locked-mode.
[CmdletBinding()]
param(
    [string]$WixRoot='.deps/desktop/wixtools',
    [string]$LicenseDir='.deps/desktop/licenses',
    [string]$Output='build/desktop/dist'
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$true
$root=(Resolve-Path "$PSScriptRoot/..").Path
if ($PWD.Path -ne $root) { throw 'Run from the repository root.' }
$project=Join-Path $PSScriptRoot 'DS5Dongle.csproj'
$version=([xml](Get-Content -LiteralPath $project -Raw)).Project.PropertyGroup.Version
$name="DS5Dongle-Console-$version-win-x64"
$wix=Join-Path $WixRoot 'wix.exe'
$extension=Join-Path $WixRoot 'ui/wixext4/WixToolset.UI.wixext.dll'
$cache=if($env:NUGET_PACKAGES){$env:NUGET_PACKAGES}else{Join-Path $HOME '.nuget/packages'}
$web=Join-Path $cache 'microsoft.web.webview2/1.0.4402.50'
$dist=(New-Item -ItemType Directory -Force -Path $Output).FullName
$work=(New-Item -ItemType Directory -Force -Path "build/desktop/package-$([Guid]::NewGuid().ToString('N'))").FullName
$payload=(New-Item -ItemType Directory -Path "$work/app").FullName
dotnet publish $project -c Release --no-restore --no-self-contained -r win-x64 -p:UseSharedCompilation=false -p:PublishReferencesDocumentationFiles=false -o $payload
$license=Get-Content LICENSE -Encoding utf8 -Raw
$notices=@(
    $license,
    'Microsoft.Web.WebView2 1.0.4402.50',
    (Get-Content -LiteralPath "$web/LICENSE.txt" -Encoding utf8 -Raw),
    (Get-Content -LiteralPath "$web/NOTICE.txt" -Encoding utf8 -Raw),
    'Windows SDK for .NET 10.0.19041.57, Microsoft Corporation. See Windows-SDK.rtf.',
    'https://www.nuget.org/packages/Microsoft.Windows.SDK.NET.Ref/10.0.19041.57',
    'C#/WinRT and .NET app host',
    (Get-Content -LiteralPath "$LicenseDir/CsWinRT.txt" -Encoding utf8 -Raw),
    (Get-Content -LiteralPath "$LicenseDir/dotnet.txt" -Encoding utf8 -Raw),
    'WiX Toolset 4.0.6 installer UI, unmodified. https://github.com/wixtoolset/wix/tree/v4.0.6',
    (Get-Content -LiteralPath "$LicenseDir/WiX.txt" -Encoding utf8 -Raw)
)
[IO.File]::WriteAllText("$payload/LICENSES.txt",($notices -join [Environment]::NewLine))
Copy-Item -LiteralPath "$PSScriptRoot/README.txt" -Destination "$payload/README.txt"
Copy-Item -LiteralPath "$LicenseDir/Windows-SDK" -Destination "$payload/Windows-SDK.rtf"
if (!(Get-Content "$payload/Windows-SDK.rtf" -First 1).StartsWith('{\rtf')) {throw 'Invalid SDK license'}
$rtf=Join-Path $work 'LICENSE.rtf'
$plain=$license.Replace('\','\\').Replace('{','\{').Replace('}','\}').Replace([string][char]13,'').Replace([string][char]10,'\par ')
[IO.File]::WriteAllText($rtf,('{\rtf1\ansi\deff0{\fonttbl{\f0 Segoe UI;}}\f0\fs18 '+$plain+'}'),[Text.Encoding]::ASCII)
$msi=Join-Path $dist "$name.msi"
& $wix build "$PSScriptRoot/Installer.wxs" -arch x64 -ext $extension -culture zh-CN -d "Version=$version" -d "AppIcon=$PSScriptRoot/DS5Dongle.ico" -d "License=$rtf" -d "Payload=$payload" -intermediateFolder "$work/wix" -pdb "$work/setup.wixpdb" -o $msi
$zip=Join-Path $dist "$name-portable.zip"
Compress-Archive -Path "$payload/*" -DestinationPath $zip -Force
$offline=Get-Content web/index.html -Raw -Encoding utf8
$offline=$offline.Replace('<link rel="stylesheet" href="style.css">',('<style>'+(Get-Content web/style.css -Raw -Encoding utf8)+'</style>'))
foreach($js in 'protocol.js','controller.js','app.js') {
    $offline=$offline.Replace(('<script src="'+$js+'"></script>'),('<script>'+(Get-Content "web/$js" -Raw -Encoding utf8)+'</script>'))
}
if ($offline.Contains('<script src=') -or $offline.Contains('<link rel=')) {throw 'Offline HTML incomplete'}
$html=Join-Path $dist 'DS5Dongle-Console.html'
[IO.File]::WriteAllText($html,$offline)
$payload | Set-Content -Encoding utf8 -LiteralPath 'build/desktop/last-payload.txt'
Get-Item -LiteralPath $msi,$zip,$html | ForEach-Object {
    "{0}  {1}  {2}" -f (Get-FileHash $_.FullName).Hash,$_.Length,$_.Name
}
