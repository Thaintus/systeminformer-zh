param(
    [string]$CompilerPath = '',
    [ValidatePattern('^(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)$')]
    [string]$BuildVersion = '1.7.3',
    [switch]$KeepStaging
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$outputRoot = Join-Path $PSScriptRoot 'output'
$distributionVersion = $BuildVersion
$packageName = "SystemInformer-zh $distributionVersion"
$utf8 = New-Object System.Text.UTF8Encoding($false)

$parsedVersion = [version]$BuildVersion
if ($parsedVersion.Major -gt 65535 -or $parsedVersion.Minor -gt 65535 -or $parsedVersion.Build -gt 65535) {
    throw 'Each version component must be between 0 and 65535.'
}
if (Test-Path -LiteralPath (Join-Path $outputRoot "$packageName.exe")) {
    throw "Package already exists: $packageName.exe. Increment -BuildVersion for the next release."
}

if (-not $CompilerPath) {
    $candidates = @(
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'),
        (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            $CompilerPath = $candidate
            break
        }
    }
}
if (-not $CompilerPath -or -not (Test-Path -LiteralPath $CompilerPath -PathType Leaf)) {
    throw 'Inno Setup 6.7.3 ISCC.exe was not found. Specify -CompilerPath.'
}

# Only package explicitly listed Release files. Never copy a live installation or user profile.
$files = [ordered]@{
    'CHANGELOG.txt' = 'CHANGELOG.txt'
    'CHANGELOG.zh-CN.txt' = 'CHANGELOG.zh-CN.txt'
    'COPYRIGHT.txt' = 'COPYRIGHT.txt'
    'LICENSE.txt' = 'LICENSE.txt'
    'README.txt' = 'README.txt'
    'README.zh-CN.txt' = 'README.zh-CN.txt'
    'README.zh-CN.md' = 'README.zh-CN.md'
    'SystemInformer.exe' = 'bin/Release64/SystemInformer.exe'
    'SystemInformer.sys' = 'bin/Release64/SystemInformer.sys'
    'ksi.dll' = 'bin/Release64/ksi.dll'
    'peview.exe' = 'bin/Release64/peview.exe'
    'simcp.exe' = 'bin/Release64/simcp.exe'
    'x86/SystemInformer.exe' = 'bin/Release32/SystemInformer.exe'
    'x86/plugins/DotNetTools.dll' = 'bin/Release32/plugins/DotNetTools.dll'
    'x86/plugins/ExtendedTools.dll' = 'bin/Release32/plugins/ExtendedTools.dll'
}
# A local build may have only the data file. Leave it out so the normal cache and
# configured upstream download can supply a pair. Never combine files from different locations.
$includeDynData = Test-Path -LiteralPath (Join-Path $repoRoot 'bin/Release64/ksidyn.sig') -PathType Leaf
if ($includeDynData) {
    $files['ksidyn.bin'] = 'bin/Release64/ksidyn.bin'
    $files['ksidyn.sig'] = 'bin/Release64/ksidyn.sig'
}
foreach ($plugin in @('AgentTools', 'DotNetTools', 'ExtendedNotifications', 'ExtendedServices',
    'ExtendedTools', 'HardwareDevices', 'NetworkTools', 'OnlineChecks', 'ToolStatus',
    'UserNotes', 'WindowExplorer')) {
    $files["plugins/$plugin.dll"] = "bin/Release64/plugins/$plugin.dll"
}
foreach ($resource in @('CapsList.txt', 'EtwGuids.txt', 'PoolTag.txt')) {
    $files["Resources/$resource"] = "bin/Release64/Resources/$resource"
}
# Use the current source icon even when MSBuild skips the resource-copy post-build step.
$files['Resources/icon.png'] = 'SystemInformer/resources/systeminformer.png'
foreach ($schema in @('settings.schema.json', 'settings.schema.zh-CN.json')) {
    $files["Resources/$schema"] = "SystemInformer/resources/$schema"
}
foreach ($fontResource in @('AlibabaPuHuiTi-3-55-Regular.ttf', 'LICENSE.txt', 'README.md')) {
    $files["Resources/Fonts/$fontResource"] = "SystemInformer/resources/Fonts/$fontResource"
}

function Assert-PeArchitecture([string]$Path, [string]$RelativePath) {
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4d -or $bytes[1] -ne 0x5a) {
        throw "Invalid PE file: $RelativePath"
    }
    $peOffset = [BitConverter]::ToInt32($bytes, 0x3c)
    if ($peOffset -lt 0 -or $peOffset -gt $bytes.Length - 24 -or
        [BitConverter]::ToUInt32($bytes, $peOffset) -ne 0x4550) {
        throw "Invalid PE header: $RelativePath"
    }
    $expectedMachine = if ($RelativePath.StartsWith('x86/')) { 0x14c } else { 0x8664 }
    if ([BitConverter]::ToUInt16($bytes, $peOffset + 4) -ne $expectedMachine) {
        throw "Unexpected PE architecture: $RelativePath"
    }
}

# Check every prerequisite before creating a fresh, isolated staging directory.
foreach ($entry in $files.GetEnumerator()) {
    $source = Join-Path $repoRoot $entry.Value
    if (-not (Test-Path -LiteralPath $source -PathType Leaf) -or
        (Get-Item -LiteralPath $source).Length -eq 0) {
        throw "Missing Release payload: $($entry.Value). Build the application before packaging."
    }
    if ([System.IO.Path]::GetExtension($entry.Key) -in @('.exe', '.dll', '.sys')) {
        Assert-PeArchitecture $source $entry.Key
    }
}
[System.IO.Directory]::CreateDirectory($outputRoot) | Out-Null
$stageRoot = Join-Path $outputRoot ('inno-stage-' + [guid]::NewGuid().ToString('N'))
[System.IO.Directory]::CreateDirectory($stageRoot) | Out-Null
$manifest = [ordered]@{}
foreach ($entry in $files.GetEnumerator()) {
    $source = Join-Path $repoRoot $entry.Value
    $target = Join-Path $stageRoot $entry.Key
    [System.IO.Directory]::CreateDirectory((Split-Path -Parent $target)) | Out-Null
    Copy-Item -LiteralPath $source -Destination $target
    $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash.ToLowerInvariant()
    $targetHash = (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($sourceHash -ne $targetHash) { throw "Staged payload mismatch: $($entry.Key)" }
    $manifest[$entry.Key] = [ordered]@{
        source = $entry.Value
        bytes = (Get-Item -LiteralPath $target).Length
        sha256 = $targetHash
    }
}
# Verify the exact staged bytes against the KPH production public key. KphVerifyBuffer
# uses RSA-PSS with a SHA-512 digest and a 64-byte salt, as does RSACng.VerifyData here.
# Production and test keys coexist in verify.c; only the named production key is eligible.
$dynDataInfo = '未内置动态数据。程序可使用有效缓存，或在相应设置启用时从上游下载。'
if ($includeDynData) {
    $keySource = [IO.File]::ReadAllText((Join-Path $repoRoot 'KSystemInformer/verify.c'))
    $prodKey = [regex]::Match($keySource, 'KphKeyTypeProd,\s*// kph[^\S\r\n]*\r?\n\s*\{(?<bytes>(?:\s*0x[0-9A-Fa-f]{2}\s*,?)+)\s*\}')
    if (-not $prodKey.Success) { throw 'Cannot identify the KPH production verification key.' }
    [byte[]]$blob = @([regex]::Matches($prodKey.Groups['bytes'].Value, '0x([0-9A-Fa-f]{2})') |
        ForEach-Object { [Convert]::ToByte($_.Groups[1].Value, 16) })
    $key = [Security.Cryptography.CngKey]::Import($blob, [Security.Cryptography.CngKeyBlobFormat]::GenericPublicBlob)
    try {
        $rsa = [Security.Cryptography.RSACng]::new($key)
        try {
            $verified = $rsa.VerifyData(
                [IO.File]::ReadAllBytes((Join-Path $stageRoot 'ksidyn.bin')),
                [IO.File]::ReadAllBytes((Join-Path $stageRoot 'ksidyn.sig')),
                [Security.Cryptography.HashAlgorithmName]::SHA512,
                [Security.Cryptography.RSASignaturePadding]::Pss)
            if (-not $verified) { throw 'KPH production signature verification failed for the staged ksidyn.bin and ksidyn.sig.' }
        } finally { $rsa.Dispose() }
    } finally { $key.Dispose() }
    $dynDataInfo = '内置动态数据已通过 KPH 生产公钥验签，适用的内核版本及驱动激活结果由运行时确认。'
}
$buildInfo = @"
SystemInformer-zh 本地发行版 $distributionVersion
安装器：Inno Setup 6.7.3，简体中文，Windows 10 或更高版本的 x64 系统
内容：当前本地 Release 程序及 x86 辅助组件
安装包版本用于识别本地发行包，不代表上游版本。
打包脚本仅封装文件，本身不执行源码编译、安装或回归测试。
驱动和 ksi 组件使用仓库已有的二进制依赖。
$dynDataInfo
上游源码：https://github.com/winsiderss/systeminformer
本地功能：中文界面、全局应用汇总、共享宿主折叠、进程网络上下行速率、暂停与恢复刷新和可配置桌面悬浮球
右键单击 System Informer 托盘图标可开启或关闭桌面悬浮球。
本版移除官方更新插件，后续使用本地完整安装包手动升级。
使用方法与验证范围请参阅 README.zh-CN.md。
"@
$infoPath = Join-Path $stageRoot 'BUILD-INFO.zh-CN.txt'
[System.IO.File]::WriteAllText($infoPath, $buildInfo, $utf8)
$manifest['BUILD-INFO.zh-CN.txt'] = [ordered]@{
    source = 'generated package information'
    bytes = (Get-Item -LiteralPath $infoPath).Length
    sha256 = (Get-FileHash -LiteralPath $infoPath -Algorithm SHA256).Hash.ToLowerInvariant()
}

# 字典覆盖当前载荷，避免小包固定承担 64 MiB 解压字典
$payloadBytes = [long]0
foreach ($entry in $manifest.GetEnumerator()) {
    $payloadBytes += $entry.Value.bytes
}
$dictionarySizeKiB = 8192
while ($dictionarySizeKiB -lt 65536 -and [long]$dictionarySizeKiB * 1024 -lt $payloadBytes) {
    $dictionarySizeKiB *= 2
}
$manifestPath = Join-Path $outputRoot "$packageName.payload.json"
[System.IO.File]::WriteAllText($manifestPath, (@{
    product = 'SystemInformer'; version = $distributionVersion; compiler = 'Inno Setup 6.7.3'; language = 'zh-CN'
    compression = [ordered]@{ method = 'lzma2/ultra64'; solid = $true; dictionaryKiB = $dictionarySizeKiB; sort = 'extension,name,path' }
    payloadBytes = $payloadBytes; files = $manifest
} | ConvertTo-Json -Depth 6), $utf8)

# The .iss preprocessor rejects any compiler other than version 6.7.3.
$compilerArgs = @("/DBuildVersion=$BuildVersion", "/DPayloadDir=$stageRoot",
    "/DPackageName=$packageName", "/DPayloadDictionaryKiB=$dictionarySizeKiB", (Join-Path $PSScriptRoot 'systeminformer.iss'))
& $CompilerPath @compilerArgs | Tee-Object -FilePath (Join-Path $outputRoot "$packageName.compile.log")
if ($LASTEXITCODE -ne 0) { throw "ISCC failed with exit code $LASTEXITCODE" }
$installer = Join-Path $outputRoot "$packageName.exe"
if (-not (Test-Path -LiteralPath $installer -PathType Leaf)) { throw 'Installer output is missing.' }
$hash = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash.ToLowerInvariant()
[System.IO.File]::WriteAllText("$installer.sha256", "$hash  $packageName.exe`r`n", $utf8)
$launcher = "@echo off`r`nstart `"`" /wait `"%~dp0$packageName.exe`" /LANG=chinesesimplified /LOG=`"%TEMP%\SystemInformer-Inno-install.log`"`r`n"
[System.IO.File]::WriteAllText((Join-Path $outputRoot 'Install-SystemInformer.cmd'), $launcher, $utf8)

# 记录每次发行体积，后续可以从清单定位增长来源
$sizeReportPath = Join-Path $outputRoot "$packageName.size.json"
$largestFiles = @($manifest.GetEnumerator() | ForEach-Object {
    [pscustomobject]@{ path = $_.Key; bytes = $_.Value.bytes }
} | Sort-Object bytes -Descending | Select-Object -First 10)
[System.IO.File]::WriteAllText($sizeReportPath, (@{
    version = $distributionVersion
    installerBytes = (Get-Item -LiteralPath $installer).Length
    payloadBytes = $payloadBytes
    payloadCount = $manifest.Count
    dictionaryKiB = $dictionarySizeKiB
    largestFiles = $largestFiles
} | ConvertTo-Json -Depth 4), $utf8)

# 仅在完整打包成功后清理本次自建目录，失败现场及历史发行目录保留
$stageRetained = $true
if (-not $KeepStaging) {
    try {
        $resolvedOutputRoot = (Resolve-Path -LiteralPath $outputRoot).ProviderPath.TrimEnd('\', '/')
        $resolvedStageRoot = (Resolve-Path -LiteralPath $stageRoot).ProviderPath.TrimEnd('\', '/')
        $stageItem = Get-Item -LiteralPath $resolvedStageRoot
        if (-not [string]::Equals([System.IO.Path]::GetDirectoryName($resolvedStageRoot), $resolvedOutputRoot, [StringComparison]::OrdinalIgnoreCase) -or
            $stageItem.Name -ne [System.IO.Path]::GetFileName($stageRoot) -or
            $stageItem.Name -notmatch '^inno-stage-[0-9a-f]{32}$' -or
            ($stageItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint)) {
            throw 'Staging cleanup target is not the expected isolated directory.'
        }
        $reparsePoints = @(Get-ChildItem -LiteralPath $resolvedStageRoot -Recurse -Force -Attributes ReparsePoint)
        if ($reparsePoints.Count -ne 0) {
            throw 'Staging contains reparse points; cleanup was skipped.'
        }
        Remove-Item -LiteralPath $resolvedStageRoot -Recurse -Force
        $stageRetained = $false
    }
    catch {
        Write-Warning "Package created; staging retained: $($_.Exception.Message)"
    }
}
Write-Output "Installer: $installer"
Write-Output "SHA256: $hash"
Write-Output "Payload manifest: $manifestPath"
Write-Output "Size report: $sizeReportPath"
if ($stageRetained) {
    Write-Output "Payload staging: $stageRoot"
}
else {
    Write-Output 'Payload staging: removed after successful packaging'
}
