[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [ValidatePattern('^14\.\d+$')]
    [string]$ToolsetVersion,

    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$ComponentId,

    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$InstanceChannelId,

    [Parameter(Mandatory = $true)]
    [ValidateNotNullOrEmpty()]
    [string]$ChannelId
)

$ErrorActionPreference = "Stop"

$programFilesX86 = [Environment]::GetFolderPath([Environment+SpecialFolder]::ProgramFilesX86)
if ([string]::IsNullOrWhiteSpace($programFilesX86)) {
    throw "Windows did not provide the ProgramFilesX86 directory."
}

$installerRoot = Join-Path $programFilesX86 "Microsoft Visual Studio\Installer"
$vswhere = Join-Path $installerRoot "vswhere.exe"
if (-not (Test-Path -LiteralPath $vswhere -PathType Leaf)) {
    throw "vswhere.exe was not found at '$vswhere'."
}

$vswhereJson = & $vswhere -all -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json
if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace(($vswhereJson -join ""))) {
    throw "vswhere.exe could not enumerate Visual Studio instances with x64/x86 MSVC tools."
}

$vswhereOutput = $vswhereJson -join [Environment]::NewLine
$vsInstances = @($vswhereOutput | ConvertFrom-Json)
$vsInstance = $vsInstances |
    Where-Object {
        $_.channelId -eq $InstanceChannelId -and
        $_.isComplete -eq $true -and
        $_.isLaunchable -eq $true
    } |
    Sort-Object { [version]$_.installationVersion } -Descending |
    Select-Object -First 1

if (-not $vsInstance) {
    Write-Host "Visual Studio instances found:"
    foreach ($instance in $vsInstances) {
        Write-Host "  $($instance.installationPath) | $($instance.installationVersion) | $($instance.channelId) | complete=$($instance.isComplete) | launchable=$($instance.isLaunchable)"
    }
    throw "No complete, launchable Visual Studio instance matches installed channel '$InstanceChannelId'. Refusing to service a different instance."
}

$vsPath = $vsInstance.installationPath
$installationVersion = $vsInstance.installationVersion
$productId = $vsInstance.productId
$instanceChannelId = $vsInstance.channelId
$instanceChannelUri = $vsInstance.channelUri
# On windows-2025, vswhere currently reports the installed instance ID as
# VisualStudio.18.Release even though its channel URI and setup-engine branch are Stable.
# The Visual Studio 2026 Stable servicing channel ID documented by Microsoft is
# VisualStudio.18.Stable; use that ID to resolve the servicing feed.
if ($ChannelId -ne "VisualStudio.18.Stable") {
    throw "Installer servicing channel ID '$ChannelId' must be VisualStudio.18.Stable for the verified Stable channel."
}
if ($installationVersion -notmatch "^18\.12\.") {
    throw "Expected Visual Studio 2026 18.12 Stable, found version '$installationVersion'."
}
if ($instanceChannelUri -notmatch "stable") {
    throw "Expected an installed Stable-channel Visual Studio instance, found channel URI '$instanceChannelUri'."
}
$toolsetRoot = Join-Path $vsPath "VC\Tools\MSVC"

Write-Host "Selected Visual Studio instance: $vsPath"
Write-Host "Visual Studio version: $installationVersion"
Write-Host "Visual Studio product: $productId"
Write-Host "Installed VS instance channel ID: $instanceChannelId"
Write-Host "Installed VS instance channel URI: $instanceChannelUri"
Write-Host "Visual Studio instance channel ID (vswhere): $instanceChannelId"
Write-Host "Visual Studio servicing channel ID: $ChannelId"
Write-Host "MSVC toolsets before provisioning:"
Get-ChildItem -LiteralPath $toolsetRoot -Directory -ErrorAction Stop |
    Sort-Object Name |
    ForEach-Object { Write-Host "  $($_.Name)" }

$toolset = Get-ChildItem -LiteralPath $toolsetRoot -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -like "$ToolsetVersion.*" } |
    Sort-Object Name -Descending |
    Select-Object -First 1

if (-not $toolset) {
    # Import a one-component .vsconfig into the selected existing instance. This is the
    # documented Visual Studio Installer path for adding components to an installation.
    # The selected Visual Studio instance and its Stable channel were verified above.
    $setupExe = Join-Path $installerRoot "setup.exe"
    if (-not (Test-Path -LiteralPath $setupExe -PathType Leaf)) {
        throw "Visual Studio setup.exe was not found at '$setupExe'."
    }

    $signature = Get-AuthenticodeSignature -FilePath $setupExe
    if ($signature.Status -ne "Valid" -or $signature.SignerCertificate.Subject -notmatch "Microsoft Corporation") {
        throw "The installed Visual Studio setup.exe does not have a valid Microsoft Authenticode signature."
    }

    # Visual Studio documents --config with setup.exe modify for adding components to
    # an existing instance. Keep the config minimal: only the exact requested toolset.
    $installerConfigPath = Join-Path $env:RUNNER_TEMP ("tgf-msvc-{0}.vsconfig" -f $ToolsetVersion)
    $installerConfig = @{
        version = "1.0"
        components = @($ComponentId)
    }
    $installerConfig | ConvertTo-Json -Depth 4 |
        Set-Content -LiteralPath $installerConfigPath -Encoding utf8
    Write-Host "Visual Studio component configuration: $installerConfigPath"
    Get-Content -LiteralPath $installerConfigPath

    # Start-Process -Wait waits for the installed setup.exe to complete.
    $installerArguments = 'modify --installPath "{0}" --channelId "{1}" --config "{2}" --quiet --norestart' -f $vsPath, $ChannelId, $installerConfigPath
    Write-Host "Visual Studio setup.exe command: $installerArguments"

    $installerProcess = Start-Process -FilePath $setupExe -ArgumentList $installerArguments -Wait -PassThru
    $installExitCode = $installerProcess.ExitCode
    Write-Host "Visual Studio setup.exe exit code: $installExitCode"
    if ($installExitCode -notin @(0, 3010)) {
        throw "Visual Studio setup.exe failed to install MSVC $ToolsetVersion (exit $installExitCode)."
    }

    for ($attempt = 0; $attempt -lt 12; $attempt++) {
        $toolset = Get-ChildItem -LiteralPath $toolsetRoot -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -like "$ToolsetVersion.*" } |
            Sort-Object Name -Descending |
            Select-Object -First 1
        if ($toolset) { break }
        Start-Sleep -Seconds 5
    }
}

if (-not $toolset) {
    Write-Host "MSVC toolsets after provisioning:"
    Get-ChildItem -LiteralPath $toolsetRoot -Directory -ErrorAction SilentlyContinue |
        Sort-Object Name |
        ForEach-Object { Write-Host "  $($_.Name)" }

    $logRoots = @(
        $env:TEMP,
        (Join-Path $env:ProgramData "Microsoft\VisualStudio\Setup\Logs")
    ) | Where-Object { Test-Path -LiteralPath $_ -PathType Container }

    foreach ($logRoot in $logRoots) {
        $recentLogs = Get-ChildItem -LiteralPath $logRoot -Filter "dd_*.log" -File -Recurse -ErrorAction SilentlyContinue |
            Sort-Object LastWriteTime -Descending |
            Select-Object -First 3
        foreach ($log in $recentLogs) {
            Write-Host "===== Visual Studio installer log: $($log.FullName) ====="
            Get-Content -LiteralPath $log.FullName -Tail 100
        }
    }

    throw "MSVC $ToolsetVersion was not installed; refusing to fall back to another compiler."
}

Write-Host "Selected MSVC toolset directory: $($toolset.FullName)"
