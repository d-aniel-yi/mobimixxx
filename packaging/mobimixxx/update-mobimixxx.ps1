# Installs the latest mobimixxx release in place of the folder this file is in.
# The old version stays next to it as "<folder>-previous". With -GoBack the two
# change places. Settings are in %LOCALAPPDATA%\mobimixxx and are not touched.
param(
    [int]$WaitFor = 0,
    [switch]$GoBack,
    # For tests
    [string]$Folder = "",
    [string]$Api = "https://api.github.com/repos/d-aniel-yi/mobimixxx/releases/latest",
    [switch]$Quiet
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12

function Get-Version($dir) {
    $file = Join-Path $dir "skins\mobimixxx\version.txt"
    if (Test-Path -LiteralPath $file) { (Get-Content -LiteralPath $file -Raw).Trim() } else { "0.0" }
}

# A virus scanner can hold a new file for a moment
function Move-Folder($from, $to) {
    for ($try = 1; ; $try++) {
        try { Move-Item -LiteralPath $from -Destination $to; return }
        catch { if ($try -ge 15) { throw }; Start-Sleep -Seconds 1 }
    }
}

# Puts $new where $app is. Whatever goes wrong, $app is there at the end.
function Switch-Folder($new, $app, $old) {
    Move-Folder $app $old
    try { Move-Folder $new $app } catch { Move-Folder $old $app; throw }
}

$work = $null
$start = $false
$failed = $false
try {
    if (-not $Folder) { $Folder = $PSScriptRoot }
    $app = (Resolve-Path -LiteralPath $Folder).Path.TrimEnd("\")
    if (-not (Test-Path -LiteralPath (Join-Path $app "mixxx.exe"))) { throw "mobimixxx is not in $app." }
    # Windows cannot rename a folder that a program is working in
    Set-Location -LiteralPath $env:TEMP

    if ($WaitFor) {
        Write-Host "Waiting for mobimixxx to close..."
        Wait-Process -Id $WaitFor -Timeout 60 -ErrorAction SilentlyContinue
    }
    $running = Get-Process -Name mixxx -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith("$app\") }
    if ($running) { throw "mobimixxx is still open. Close it and try again." }
    $start = $true

    $previous = "$app-previous"
    if ($GoBack) {
        if (-not (Test-Path -LiteralPath (Join-Path $previous "mixxx.exe"))) { throw "There is no earlier version to go back to." }
        $aside = "$app-swap"
        if (Test-Path -LiteralPath $aside) { throw "$aside is in the way. Move it somewhere else and try again." }
        Switch-Folder $previous $app $aside
        Move-Folder $aside $previous
        Write-Host "This is version $(Get-Version $app) again."
    } else {
        Write-Host "Looking for the latest version..."
        $release = Invoke-RestMethod -Uri $Api -Headers @{"User-Agent" = "mobimixxx"}
        $asset = $release.assets | Where-Object { $_.name -eq "mobimixxx-windows-x64.zip" } | Select-Object -First 1
        if (-not $asset) { throw "The latest release has no download for Windows." }
        $latest = $release.tag_name.TrimStart("v")
        if ([version]$latest -le [version](Get-Version $app)) {
            Write-Host "Version $(Get-Version $app) is the latest."
        } else {
            if ("$($asset.digest)" -notmatch "^sha256:[0-9a-f]{64}$") { throw "GitHub gave no checksum for the download." }
            # On the same drive as the app, so that moving it is quick and safe
            $work = "$app-update"
            if (Test-Path -LiteralPath $work) { Remove-Item -LiteralPath $work -Recurse -Force }
            New-Item -ItemType Directory -Path $work | Out-Null
            $zip = Join-Path $work "mobimixxx.zip"
            Write-Host "Downloading version $latest, $([math]::Round($asset.size / 1MB)) MB. This can take a few minutes..."
            Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip -UseBasicParsing
            $hash = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash
            if ("sha256:$hash" -ne $asset.digest) { throw "The download is damaged." }
            Write-Host "Unpacking..."
            $new = Join-Path $work "new"
            Expand-Archive -LiteralPath $zip -DestinationPath $new
            if (-not (Test-Path -LiteralPath (Join-Path $new "mixxx.exe"))) { throw "The download is not complete." }
            if ((Get-Version $new) -ne $latest) { throw "The download is not version $latest." }
            Write-Host "Installing..."
            $aside = "$app-swap"
            if (Test-Path -LiteralPath $aside) { throw "$aside is in the way. Move it somewhere else and try again." }
            Switch-Folder $new $app $aside
            Write-Host "Version $latest is installed."
            try {
                if (Test-Path -LiteralPath $previous) { Remove-Item -LiteralPath $previous -Recurse -Force }
                Move-Folder $aside $previous
            } catch {
                Write-Host "The old version is in $aside."
            }
        }
    }
} catch {
    $failed = $true
    Write-Host ""
    Write-Host "That did not work: $($_.Exception.Message)" -ForegroundColor Red
    Write-Host "Your version of mobimixxx is unchanged."
} finally {
    if ($work -and (Test-Path -LiteralPath $work)) { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue }
}
if ($failed -and -not $Quiet) { Read-Host "Press Enter" | Out-Null }
if ($start -and -not $Quiet) { Start-Process -FilePath (Join-Path $app "mixxx.exe") -WorkingDirectory $app }
if ($failed) { exit 1 }
