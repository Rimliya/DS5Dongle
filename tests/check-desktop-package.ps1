# SPDX-License-Identifier: MIT
# Read the MSI database, then request an administrative image in the
# workspace only. This does not install or register the app on this PC.
[CmdletBinding()]
param([string]$Distribution='build/desktop/dist')
$ErrorActionPreference='Stop'
$folder=(Resolve-Path -LiteralPath $Distribution).Path
$msi=(Get-Item -Path "$folder/*.msi").FullName
$archive=(Get-Item -Path "$folder/*-portable.zip").FullName
$source=(Get-Content -LiteralPath 'build/desktop/last-payload.txt' -Raw).Trim()
if ($msi.Count -ne 1 -or $archive.Count -ne 1) {throw 'Expected one installer and one portable ZIP'}
$installer=New-Object -ComObject WindowsInstaller.Installer
$db=$installer.OpenDatabase($msi,0)
function Read-MsiRows([string]$table) {
    $view=$db.OpenView("SELECT * FROM $table")
    try {
        [void]$view.Execute()
        while($row=$view.Fetch()) {
            $count=$row.GetType().InvokeMember('FieldCount','GetProperty',$null,$row,$null)
            $cols=foreach($column in 1..$count) {[string]$row.StringData($column)}
            ,$cols
        }
    } finally { [void]$view.Close() }
}
$property=@{}
foreach($row in (Read-MsiRows Property)) {$property[$row[0]]=$row[1]}
if ($property.ALLUSERS -or $property.ProductLanguage -ne '2052' -or $property.ProductName -ne 'DS5Dongle 控制台') {throw 'Product scope or localization mismatch'}
$shortcuts=@(Read-MsiRows Shortcut)
if ($shortcuts.Count -ne 2) {throw 'Wrong shortcut count'}
foreach($row in $shortcuts) {
    if ($row[1] -notin 'DesktopFolder','ProgramMenuFolder' -or $row[4] -ne '[#AppExe]') { throw 'Unexpected shortcut' }
}
foreach($row in (Read-MsiRows Registry)) {
    if ($row[1] -ne 1 -or $row[2] -ne 'Software\DS5Dongle-GIP') { throw 'Unexpected registry entry' }
}
foreach($row in @(Read-MsiRows CustomAction)) {
    if ($row[0] -ne 'WixUIPrintEula_X64') { throw 'Unexpected MSI custom action' }
}
foreach($row in (Read-MsiRows AdminExecuteSequence)) {
    if ($row[0] -notin 'CostInitialize','FileCost','CostFinalize','InstallValidate','InstallInitialize','InstallAdminPackage','InstallFiles','InstallFinalize') {
        throw 'Unexpected administrative action'
    }
}
foreach($row in (Read-MsiRows Dialog)) {
    if ($row[6] -notlike '*安装程序*') {throw 'Unlocalized dialog'}
}
$files=@(Read-MsiRows File)
$before=$installer.ProductState($property.ProductCode)
"PASS $($property.ProductName) $($property.ProductVersion) per-user zh-CN, HKCU, shortcuts, no service or autorun action, $($files.Count) files"
$test=(New-Item -ItemType Directory -Path "build/desktop/check-$([Guid]::NewGuid().ToString('N'))").FullName
$admin=Join-Path $test 'msi'
$log=Join-Path $test 'extract.log'
$argsList=@('/a',('"' + $msi + '"'),('TARGETDIR="' + $admin + '"'),'/qn','/norestart','/L*v',('"'+$log+'"'))
$p=Start-Process -FilePath "$env:SystemRoot\System32\msiexec.exe" -ArgumentList $argsList -WindowStyle Hidden -Wait -PassThru
if ($p.ExitCode -ne 0) {throw "MSI extract $($p.ExitCode) see $log"}
if ($installer.ProductState($property.ProductCode) -ne $before) {throw 'Product registration changed'}
$portable=Join-Path $test 'portable'
[IO.Compression.ZipFile]::ExtractToDirectory($archive,$portable)
$extracted=(Get-ChildItem -LiteralPath $admin -Recurse -File -Filter DS5Dongle.exe).Directory.FullName
if (!$extracted) {throw 'MSI did not contain the application'}
function Get-PayloadHashes([string]$Root) {
    Get-ChildItem -LiteralPath $Root -Recurse -File | ForEach-Object {
        (Get-FileHash -LiteralPath $_.FullName).Hash+'  '+[IO.Path]::GetRelativePath($Root,$_.FullName)
    } | Sort-Object
}
$baseline=@(Get-PayloadHashes $source)
if ($baseline.Count -ne $files.Count) {throw 'Published payload file count mismatch'}
foreach($path in $extracted,$portable) {
    if (Compare-Object $baseline @(Get-PayloadHashes $path)) {throw "Payload mismatch $path"}
}
"PASS $($baseline.Count) files byte-identical in MSI, ZIP and publish folder, product registration unchanged"
$test | Set-Content build/desktop/last-check.txt
