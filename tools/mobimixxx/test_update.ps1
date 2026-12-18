# Runs the update script against a small stand-in for the app and for GitHub.
# Needs Windows and python. Usage: powershell tools/mobimixxx/test_update.ps1
$ErrorActionPreference = "Stop"
$script = Join-Path $PSScriptRoot "..\..\packaging\mobimixxx\update-mobimixxx.ps1"
$root = Join-Path $env:TEMP "mobimixxx update test"
if (Test-Path $root) { Remove-Item $root -Recurse -Force }
$port = 8766

function New-App($dir, $version) {
    New-Item -ItemType Directory -Force -Path "$dir\skins\mobimixxx" | Out-Null
    Set-Content "$dir\mixxx.exe" "app $version"
    Set-Content "$dir\skins\mobimixxx\version.txt" $version
    Copy-Item $script $dir
}
function Publish($version, $inside, $hash) {
    New-App "$root\make $inside" $inside
    $zip = "$root\web\mobimixxx-windows-x64.zip"
    if (Test-Path $zip) { Remove-Item $zip }
    Compress-Archive "$root\make $inside\*" $zip
    if (-not $hash) { $hash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower() }
    @{tag_name = "v$version"; body = "notes"; assets = @(@{
        name = "mobimixxx-windows-x64.zip"; size = 1000000; digest = "sha256:$hash"
        browser_download_url = "http://127.0.0.1:$port/mobimixxx-windows-x64.zip"})} |
        ConvertTo-Json -Depth 5 | Set-Content "$root\web\latest" -Encoding Ascii
}
function Update([string[]]$more) {
    $ErrorActionPreference = "Continue"
    & powershell -NoProfile -ExecutionPolicy Bypass -File "$app\update-mobimixxx.ps1" -Quiet -Api "http://127.0.0.1:$port/latest" @more | Out-Host
    $script:code = $LASTEXITCODE
}
function Check($name, $expected, $actual) {
    if ("$expected" -ne "$actual") { throw "${name}: expected '$expected', got '$actual'" }
    Write-Host "ok   $name"
}
function VersionOf($dir) { if (Test-Path "$dir\skins\mobimixxx\version.txt") { (Get-Content "$dir\skins\mobimixxx\version.txt" -Raw).Trim() } else { "none" } }

New-Item -ItemType Directory -Force -Path "$root\web" | Out-Null
$app = "$root\my mobimixxx"
New-App $app "0.6.0"
$server = Start-Process python -ArgumentList "-m", "http.server", $port, "--bind", "127.0.0.1" -WorkingDirectory "$root\web" -PassThru -WindowStyle Hidden
try {
    Start-Sleep -Seconds 3
    Publish "0.6.0" "0.6.0"; Update
    Check "the same version is not installed again" "0 0.6.0 none" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Publish "0.5.9" "0.5.9"; Update
    Check "an older one is not installed" "0.6.0" (VersionOf $app)
    Publish "0.10.0" "0.10.0" ("0" * 64); Update
    Check "a damaged download is refused" "1 0.6.0" "$code $(VersionOf $app)"
    Publish "0.10.0" "0.7.0"; Update
    Check "a wrong version is refused" "1 0.6.0" "$code $(VersionOf $app)"
    Publish "0.10.0" "0.10.0"; Update
    Check "a newer one is installed, the old one kept" "0 0.10.0 0.6.0" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Update @("-GoBack")
    Check "going back" "0 0.6.0 0.10.0" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Update
    Check "updating again" "0 0.10.0 0.6.0" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Publish "0.11.0" "0.11.0"
    $hold = [IO.File]::Open("$app\mixxx.exe", "Open", "Read", "None")
    try { Update } finally { $hold.Close() }
    Check "an app in use is left as it was" "1 0.10.0 0.6.0" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Update
    Check "and can be updated later" "0 0.11.0 0.10.0" "$code $(VersionOf $app) $(VersionOf "$app-previous")"
    Check "nothing is left behind" "my mobimixxx,my mobimixxx-previous" ((Get-ChildItem $root -Filter "my*" | Sort-Object Name | ForEach-Object Name) -join ",")
} finally {
    Stop-Process -Id $server.Id -Force
}
