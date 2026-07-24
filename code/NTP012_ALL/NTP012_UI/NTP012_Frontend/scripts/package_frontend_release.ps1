$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$frontendRoot = [System.IO.Path]::GetFullPath((Join-Path $scriptDir ".."))
$allRoot = [System.IO.Path]::GetFullPath((Join-Path $frontendRoot ".."))
$isUnifiedLayout = ((Split-Path -Leaf $allRoot) -eq "NTP012_UI")
$localServiceRoot = Join-Path $allRoot "NTP012_LocalService"
$gatewayRoot = Join-Path $allRoot "ntp012_gateway"
if (-not (Test-Path -LiteralPath $gatewayRoot)) {
  $gatewayRoot = [System.IO.Path]::GetFullPath((Join-Path $allRoot "..\..\tools\ntp012_gateway"))
}
$distDir = Join-Path $frontendRoot "dist"
$releaseRoot = Join-Path $frontendRoot "release"
$packageDir = Join-Path $releaseRoot "NTP012_Frontend_Package"
$zipPath = Join-Path $releaseRoot "NTP012_Frontend_Package.zip"
$unifiedRoot = if ($isUnifiedLayout) { $allRoot } else { Join-Path $allRoot "NTP012_UI" }
$unifiedZipPath = Join-Path (Split-Path -Parent $unifiedRoot) "NTP012_UI.zip"
$unifiedPackageDir = Join-Path (Split-Path -Parent $unifiedRoot) "NTP012_UI_Package"

if (-not (Test-Path -LiteralPath (Join-Path $localServiceRoot "main.go"))) {
  throw "NTP012_LocalService main.go not found: $localServiceRoot"
}
if (-not (Test-Path -LiteralPath (Join-Path $gatewayRoot "dist\NTP012Gateway.exe"))) {
  throw "NTP012Gateway.exe not found: $gatewayRoot\dist"
}

$releaseRootFull = [System.IO.Path]::GetFullPath($releaseRoot)
$packageDirFull = [System.IO.Path]::GetFullPath($packageDir)
if (-not $packageDirFull.StartsWith($releaseRootFull, [System.StringComparison]::OrdinalIgnoreCase)) {
  throw "Unsafe package directory: $packageDirFull"
}
$allRootFull = [System.IO.Path]::GetFullPath($allRoot)
$unifiedRootFull = [System.IO.Path]::GetFullPath($unifiedRoot)
if (-not $unifiedRootFull.StartsWith($allRootFull, [System.StringComparison]::OrdinalIgnoreCase)) {
  throw "Unsafe unified directory: $unifiedRootFull"
}

Push-Location $frontendRoot
try {
  npm run build
} finally {
  Pop-Location
}

New-Item -ItemType Directory -Force -Path $releaseRoot | Out-Null
if (Test-Path -LiteralPath $zipPath) {
  Remove-Item -LiteralPath $zipPath -Force
}

New-Item -ItemType Directory -Force -Path $packageDir | Out-Null
$packageDistDir = Join-Path $packageDir "dist"
if (Test-Path -LiteralPath $packageDistDir) {
  Remove-Item -LiteralPath $packageDistDir -Recurse -Force
}

$packageExePath = Join-Path $packageDir "NTP012_Start.exe"
$tempExePath = Join-Path $releaseRoot "NTP012_Start.tmp.exe"
if (Test-Path -LiteralPath $tempExePath) {
  Remove-Item -LiteralPath $tempExePath -Force
}
Push-Location $localServiceRoot
try {
  go build -ldflags "-H=windowsgui" -o $tempExePath .
} finally {
  Pop-Location
}

try {
  Move-Item -LiteralPath $tempExePath -Destination $packageExePath -Force
} catch {
  if (Test-Path -LiteralPath $packageExePath) {
    Write-Warning "NTP012_Start.exe is running or locked; keeping existing launcher exe and updating dist only."
    if (Test-Path -LiteralPath $tempExePath) {
      Remove-Item -LiteralPath $tempExePath -Force
    }
  } else {
    throw
  }
}

Copy-Item -LiteralPath $distDir -Destination $packageDistDir -Recurse

$readme = @(
  "NTP012 Frontend Release Package",
  "",
  "Usage:",
  "1. Double-click NTP012_Start.exe.",
  "2. The browser will open http://127.0.0.1:18080/ automatically.",
  "3. Local logs are saved to Documents\NTP012_mini\.",
  "",
  "Send the whole NTP012_Frontend_Package folder, or send NTP012_Frontend_Package.zip.",
  "",
  "Notes:",
  "- node_modules is not needed.",
  "- Source code is not needed.",
  "- NTP012_LocalService.exe is not needed.",
  "- dist must stay in the same folder as NTP012_Start.exe."
) -join [Environment]::NewLine
Set-Content -Path (Join-Path $packageDir "README.txt") -Value $readme -Encoding UTF8

Compress-Archive -LiteralPath $packageDir -DestinationPath $zipPath -Force

New-Item -ItemType Directory -Force -Path $unifiedRoot | Out-Null
$unifiedFrontendRoot = Join-Path $unifiedRoot "NTP012_Frontend"
$unifiedLocalServiceRoot = Join-Path $unifiedRoot "NTP012_LocalService"
$unifiedGatewayRoot = Join-Path $unifiedRoot "ntp012_gateway"
New-Item -ItemType Directory -Force -Path $unifiedFrontendRoot | Out-Null
New-Item -ItemType Directory -Force -Path $unifiedLocalServiceRoot | Out-Null
New-Item -ItemType Directory -Force -Path $unifiedGatewayRoot | Out-Null

$unifiedDistDir = Join-Path $unifiedFrontendRoot "dist"
if ([System.IO.Path]::GetFullPath($unifiedFrontendRoot) -ne [System.IO.Path]::GetFullPath($frontendRoot)) {
  if (Test-Path -LiteralPath $unifiedDistDir) {
    Remove-Item -LiteralPath $unifiedDistDir -Recurse -Force
  }
  Copy-Item -LiteralPath $distDir -Destination $unifiedDistDir -Recurse
}

$unifiedLocalServiceExe = Join-Path $unifiedLocalServiceRoot "NTP012_LocalService.exe"
$unifiedLocalServiceTempExe = Join-Path $allRoot "NTP012_LocalService.tmp.exe"
if (Test-Path -LiteralPath $unifiedLocalServiceTempExe) {
  Remove-Item -LiteralPath $unifiedLocalServiceTempExe -Force
}
Push-Location $localServiceRoot
try {
  go build -ldflags "-H=windowsgui" -o $unifiedLocalServiceTempExe .
} finally {
  Pop-Location
}
try {
  Move-Item -LiteralPath $unifiedLocalServiceTempExe -Destination $unifiedLocalServiceExe -Force
} catch {
  if (Test-Path -LiteralPath $unifiedLocalServiceExe) {
    Write-Warning "NTP012_LocalService.exe is running or locked; keeping existing local service exe."
    if (Test-Path -LiteralPath $unifiedLocalServiceTempExe) {
      Remove-Item -LiteralPath $unifiedLocalServiceTempExe -Force
    }
  } else {
    throw
  }
}

$unifiedLauncherExe = Join-Path $unifiedRoot "NTP012_Start.exe"
$unifiedLauncherTempExe = Join-Path $allRoot "NTP012_Start.tmp.exe"
if (Test-Path -LiteralPath $unifiedLauncherTempExe) {
  Remove-Item -LiteralPath $unifiedLauncherTempExe -Force
}
Push-Location (Join-Path $localServiceRoot "cmd\unified_launcher")
try {
  go build -ldflags "-H=windowsgui" -o $unifiedLauncherTempExe .
} finally {
  Pop-Location
}
try {
  Move-Item -LiteralPath $unifiedLauncherTempExe -Destination $unifiedLauncherExe -Force
} catch {
  if (Test-Path -LiteralPath $unifiedLauncherExe) {
    Write-Warning "NTP012_Start.exe is running or locked; keeping existing unified launcher exe."
    if (Test-Path -LiteralPath $unifiedLauncherTempExe) {
      Remove-Item -LiteralPath $unifiedLauncherTempExe -Force
    }
  } else {
    throw
  }
}

$gatewayExeSource = Join-Path $gatewayRoot "dist\NTP012Gateway.exe"
if (-not (Test-Path -LiteralPath $gatewayExeSource)) {
  $gatewayExeSource = Join-Path $gatewayRoot "NTP012Gateway.exe"
}
$gatewayExeDestination = Join-Path $unifiedGatewayRoot "NTP012Gateway.exe"
if ([System.IO.Path]::GetFullPath($gatewayExeSource) -ne [System.IO.Path]::GetFullPath($gatewayExeDestination)) {
  try {
    Copy-Item -LiteralPath $gatewayExeSource -Destination $gatewayExeDestination -Force
  } catch {
    if (Test-Path -LiteralPath $gatewayExeDestination) {
      Write-Warning "NTP012Gateway.exe is running or locked; keeping existing gateway exe."
    } else {
      throw
    }
  }
}

$unifiedReadme = @(
  "NTP012 UI Unified Package",
  "",
  "Usage:",
  "1. Double-click NTP012_Start.exe in this folder.",
  "2. It starts NTP012_LocalService and ntp012_gateway by relative paths.",
  "3. The desktop UI opens http://127.0.0.1:18080/ automatically.",
  "4. The mobile web UI opens http://127.0.0.1:18080/#/mobile automatically.",
  "5. The phone gateway API listens on http://127.0.0.1:8080/ and LAN IP:8080.",
  "",
  "Directory layout:",
  "- NTP012_Frontend\dist: built desktop and mobile web UI.",
  "- NTP012_LocalService\NTP012_LocalService.exe: local web host and persistent file service.",
  "- ntp012_gateway\NTP012Gateway.exe: phone HTTP gateway to COM/485/Modbus.",
  "",
  "Keep these folders next to NTP012_Start.exe. The launcher uses relative paths only."
) -join [Environment]::NewLine
Set-Content -Path (Join-Path $unifiedRoot "README.txt") -Value $unifiedReadme -Encoding UTF8

if (Test-Path -LiteralPath $unifiedZipPath) {
  Remove-Item -LiteralPath $unifiedZipPath -Force
}
if (Test-Path -LiteralPath $unifiedPackageDir) {
  Remove-Item -LiteralPath $unifiedPackageDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $unifiedPackageDir | Out-Null
Copy-Item -LiteralPath (Join-Path $unifiedRoot "NTP012_Start.exe") -Destination (Join-Path $unifiedPackageDir "NTP012_Start.exe") -Force
Copy-Item -LiteralPath (Join-Path $unifiedRoot "README.txt") -Destination (Join-Path $unifiedPackageDir "README.txt") -Force
New-Item -ItemType Directory -Force -Path (Join-Path $unifiedPackageDir "NTP012_Frontend") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $unifiedPackageDir "NTP012_LocalService") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $unifiedPackageDir "ntp012_gateway") | Out-Null
Copy-Item -LiteralPath $unifiedDistDir -Destination (Join-Path $unifiedPackageDir "NTP012_Frontend\dist") -Recurse
Copy-Item -LiteralPath $unifiedLocalServiceExe -Destination (Join-Path $unifiedPackageDir "NTP012_LocalService\NTP012_LocalService.exe") -Force
Copy-Item -LiteralPath $gatewayExeDestination -Destination (Join-Path $unifiedPackageDir "ntp012_gateway\NTP012Gateway.exe") -Force
Compress-Archive -LiteralPath $unifiedPackageDir -DestinationPath $unifiedZipPath -Force
Remove-Item -LiteralPath $unifiedPackageDir -Recurse -Force

Write-Host "Release folder: $packageDir"
Write-Host "Release zip:    $zipPath"
Write-Host "Unified folder: $unifiedRoot"
Write-Host "Unified zip:    $unifiedZipPath"
