[CmdletBinding()]
param(
    [ValidateSet('Release','Debug')][string]$Config='Release',
    [string]$Stockfish,
    [switch]$Launch,
    [switch]$Install
)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
function Invoke-Checked {
    param([string]$Program, [string[]]$Arguments)
    & $Program @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Program failed with exit code $LASTEXITCODE" }
}
if (-not [Environment]::Is64BitOperatingSystem) { throw 'Use 64-bit Windows.' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path $vswhere)) { throw 'Install Visual Studio 2022 Build Tools with Desktop development with C++.' }
$vs = & $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Install Visual Studio 2022 with MSVC x64 and Windows SDK.' }
if (!(Get-Command cmake.exe -ErrorAction SilentlyContinue)) {
    $env:Path = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$env:Path"
}
if (!(Get-Command cmake.exe -ErrorAction SilentlyContinue)) { throw 'Install CMake 3.25+ or Visual Studio C++ CMake tools.' }
if (!$env:VCPKG_ROOT) {
    if (Test-Path 'C:\vcpkg\scripts\buildsystems\vcpkg.cmake') { $env:VCPKG_ROOT='C:\vcpkg' }
    else { $env:VCPKG_ROOT=Join-Path $env:LOCALAPPDATA 'EgoChessBuild\vcpkg' }
}
$toolchain=Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'
if (!(Test-Path $toolchain)) {
    if (Test-Path $env:VCPKG_ROOT) { throw 'VCPKG_ROOT does not contain a vcpkg checkout.' }
    if (!(Get-Command git.exe -ErrorAction SilentlyContinue)) { throw 'Install Git for Windows and reopen Setup.cmd.' }
    Invoke-Checked 'git.exe' @('clone','--depth','1','https://github.com/microsoft/vcpkg.git',$env:VCPKG_ROOT)
}
if (!(Test-Path "$env:VCPKG_ROOT\vcpkg.exe")) {
    Invoke-Checked "$env:VCPKG_ROOT\bootstrap-vcpkg.bat" @('-disableMetrics')
}
$env:VCPKG_DISABLE_METRICS='1'
$build='build-static'
$out=Join-Path $build $Config
Invoke-Checked 'cmake.exe' @('-S','.','-B',$build,'-G','Visual Studio 17 2022','-A','x64',"-DCMAKE_TOOLCHAIN_FILE=$toolchain",'-DVCPKG_TARGET_TRIPLET=x64-windows-static')
Invoke-Checked 'cmake.exe' @('--build',$build,'--config',$Config,'--parallel','2')
Invoke-Checked 'ctest.exe' @('--test-dir',$build,'-C',$Config,'--output-on-failure','--no-tests=error')
Invoke-Checked 'cmake.exe' @('--build',$build,'--config',$Config,'--target','stage_payload')
if (!$Stockfish -and (Test-Path '.\stockfish.exe')) { $Stockfish='.\stockfish.exe' }
if ($Stockfish) {
    $source=(Resolve-Path -LiteralPath $Stockfish).Path
    $dest=Join-Path (Resolve-Path $out).Path 'stockfish.exe'
    if ($source -ne $dest) { Copy-Item -LiteralPath $source -Destination $dest -Force }
    Copy-Item -LiteralPath $dest -Destination "$out\payload\stockfish.exe" -Force
} else { Write-Host 'No engine supplied. Local play and PGN replay are available.' }
$installer=Join-Path $out 'EgoChessInstaller.exe'
if ($Install) {
    Invoke-Checked $installer @('/nodesktop')
    Invoke-Checked $installer @('/verify')
}
Write-Host "Build and tests passed. Game in $out\EgoChess.exe"
if ($Launch) { Start-Process -FilePath (Resolve-Path "$out\EgoChess.exe").Path -WorkingDirectory (Resolve-Path $out).Path }
