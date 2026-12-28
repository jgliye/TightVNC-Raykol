param(
  [ValidateSet('Release', 'Debug')]
  [string]$Configuration = 'Release',
  [ValidateSet('x64', 'Win32')]
  [string]$Platform = 'x64',
  [string]$Version = ''
)

$ErrorActionPreference = 'Stop'

# Auto-detect version from Git tag or short commit SHA if not explicitly provided
$gitCommit = 'unknown'
$upstreamVersion = '2.8.91'
if (Get-Command git -ErrorAction SilentlyContinue) {
  try {
    $sha = (git -C $PSScriptRoot rev-parse --short HEAD 2>$null)
    if ($sha) { $gitCommit = $sha.Trim() }
    if (-not $Version) {
      $exactTag = (git -C $PSScriptRoot describe --tags --exact-match 2>$null)
      if ($exactTag) {
        $Version = $exactTag.Trim()
      }
    }
  } catch {}
}
if (-not $Version) {
  $Version = "v$upstreamVersion-r0-$gitCommit"
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
  throw "vswhere.exe not found. Please install Visual Studio with MSVC C++ Build Tools and Windows 10/11 SDK."
}

$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
  throw "No Visual Studio installation with MSVC C++ Build Tools found. Please add MSVC Build Tools + Windows 10/11 SDK in Visual Studio Installer."
}

$msbuild = Join-Path $vsPath 'MSBuild\Current\Bin\MSBuild.exe'
if (-not (Test-Path $msbuild)) {
  throw "MSBuild.exe not found under $vsPath"
}

# Detect newest installed PlatformToolset (v145 / v143 / v142)
$toolset = 'v143'
foreach ($vcVer in @('v180', 'v170', 'v160')) {
  $tsRoot = Join-Path $vsPath "MSBuild\Microsoft\VC\$vcVer\Platforms\$Platform\PlatformToolsets"
  if (Test-Path $tsRoot) {
    $found = Get-ChildItem $tsRoot -Directory | Where-Object { $_.Name -match '^v14\d$' } | Sort-Object Name -Descending | Select-Object -First 1
    if ($found) {
      $toolset = $found.Name
      break
    }
  }
}

# Detect newest installed Windows 10/11 SDK
$sdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10\Include"
$sdkVer = '10.0'
if (Test-Path $sdkRoot) {
  $latestSdk = Get-ChildItem $sdkRoot -Directory | Where-Object { $_.Name -match '^10\.0\.' } | Sort-Object Name -Descending | Select-Object -First 1
  if ($latestSdk) {
    $sdkVer = $latestSdk.Name
  }
}

Write-Host "Building TvnViewer-Raykol"
Write-Host "  Version:       $Version"
Write-Host "  Configuration: $Configuration | $Platform"
Write-Host "  Toolset:       $toolset"
Write-Host "  Windows SDK:   $sdkVer"

$sln = Join-Path $PSScriptRoot 'TvnViewer-Raykol.sln'

& $msbuild $sln `
  "/t:TvnViewer-Raykol" `
  "/p:Configuration=$Configuration" `
  "/p:Platform=$Platform" `
  "/p:PlatformToolset=$toolset" `
  "/p:WindowsTargetPlatformVersion=$sdkVer" `
  "/m"

if ($LASTEXITCODE -ne 0) {
  exit $LASTEXITCODE
}

$outExe = Join-Path $PSScriptRoot "build\$Platform\$Configuration\tvnviewer.exe"
if (-not (Test-Path $outExe)) {
  throw "Expected output binary not found: $outExe"
}

# Prepare versioned package directory under dist/
$packageName = "TightVNC-Raykol-$Version-$Platform"
$distRoot = Join-Path $PSScriptRoot 'dist'
$stageDir = Join-Path $distRoot $packageName
$zipPath  = Join-Path $distRoot "$packageName.zip"
$shaPath  = Join-Path $distRoot 'SHA256SUMS.txt'

if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
if (Test-Path $zipPath)  { Remove-Item -Force $zipPath }
New-Item -ItemType Directory -Force -Path $stageDir | Out-Null

Copy-Item $outExe (Join-Path $stageDir 'tvnviewer.exe') -Force

$licenseSrc = Join-Path $PSScriptRoot 'upstream\wix-installer\LICENSE.txt'
if (Test-Path $licenseSrc) {
  Copy-Item $licenseSrc (Join-Path $stageDir 'LICENSE.txt') -Force
}

$buildTime = (Get-Date).ToString('yyyy-MM-dd HH:mm:ss zzz')
@"
Product: TightVNC Viewer - Raykol
Version: $Version
Upstream: TightVNC $upstreamVersion (GPL v2)
Platform: $Platform
Configuration: $Configuration
Commit: $gitCommit
BuildTime: $buildTime
"@ | Set-Content -Path (Join-Path $stageDir 'VERSION.txt') -Encoding UTF8

Compress-Archive -Path "$stageDir\*" -DestinationPath $zipPath -Force

$zipHash = (Get-FileHash -Algorithm SHA256 $zipPath).Hash.ToLower()
$exeHash = (Get-FileHash -Algorithm SHA256 (Join-Path $stageDir 'tvnviewer.exe')).Hash.ToLower()
@"
$zipHash  $packageName.zip
$exeHash  $packageName/tvnviewer.exe
"@ | Set-Content -Path $shaPath -Encoding ASCII

Write-Host ""
Write-Host "Build & packaging succeeded:"
Write-Host "  Folder:  $stageDir"
Write-Host "  Archive: $zipPath"
Write-Host "  SHA256:  $shaPath"
