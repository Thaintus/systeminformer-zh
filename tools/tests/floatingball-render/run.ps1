param(
    [string]$VcVarsPath,
    [ValidateSet('x64', 'x86')][string]$Architecture = 'x64',
    [string]$OutputDirectory = (Join-Path $env:TEMP ('SystemInformer-floatingball-render-' + [guid]::NewGuid().ToString('N')))
)

$ErrorActionPreference = 'Stop'
$sourcePath = Join-Path $PSScriptRoot 'main.c'
$headerPath = Join-Path $PSScriptRoot '../../../SystemInformer/include/floatingballrender.h'
$outputPath = [System.IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $outputPath -Force | Out-Null
$exePath = Join-Path $outputPath 'floatingball-render.exe'
$objectPath = Join-Path $outputPath 'floatingball-render.obj'
$compilerArguments = @('/nologo', '/TC', '/std:c11', '/W4', '/WX', '/O2', '/utf-8', $sourcePath, "/Fo$objectPath", "/Fe$exePath", '/link', 'gdi32.lib', 'user32.lib')

if ($VcVarsPath) {
    $vcvars = (Resolve-Path -LiteralPath $VcVarsPath).Path
    $commandPath = Join-Path $outputPath 'run.cmd'
    $quotedArguments = ($compilerArguments | ForEach-Object { '"' + $_ + '"' }) -join ' '
    $command = @"
@echo off
call "$vcvars" $Architecture >nul
if errorlevel 1 exit /b %errorlevel%
cl.exe $quotedArguments
if errorlevel 1 exit /b %errorlevel%
"$exePath"
exit /b %errorlevel%
"@
    [System.IO.File]::WriteAllText($commandPath, $command, [System.Text.Encoding]::Default)
    & $env:ComSpec /d /c "`"$commandPath`""
} else {
    if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
        throw 'Run from a Visual Studio developer shell, or pass -VcVarsPath pointing to vcvarsall.bat.'
    }
    & cl.exe @compilerArguments
    if ($LASTEXITCODE -ne 0) { throw "Native test compilation failed: $LASTEXITCODE" }
    & $exePath
}

if ($LASTEXITCODE -ne 0) { throw "Floating ball pixel tests failed: $LASTEXITCODE" }
Write-Host "Production pixel header SHA256: $((Get-FileHash -LiteralPath $headerPath -Algorithm SHA256).Hash)"
Write-Host "Test artifacts: $outputPath"
