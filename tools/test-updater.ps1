<#
.SYNOPSIS
    End-to-end check of a sillicene Windows release package.

.DESCRIPTION
    Downloads the release asset, verifies the size and the SHA-256 digest that
    GitHub publishes, extracts it, and runs `kyty_updater.exe --validate`
    against the payload. With -Install it also copies an installation to a
    temporary directory and performs a real `--install`, then stops the
    launcher the updater restarts. The restarted launcher consumes
    `.kyty-update-result` before it shows its dialog, so the install is judged
    by the exit code, the installed launcher hash and the absence of a lock.

    The repository may be private: the script uses GITHUB_TOKEN when set and
    otherwise asks the Git credential helper for github.com credentials.

.PARAMETER Repository
    GitHub repository that hosts the releases. Defaults to linoreal/sillicene.

.PARAMETER Tag
    Release tag to test, for example sillicene-29112026.0008. Empty means the
    latest published release.

.PARAMETER WorkDir
    Scratch directory. It is recreated on every run.

.PARAMETER Install
    Perform a real installation into a temporary copy of the current build.

.EXAMPLE
    .\tools\test-updater.ps1 -Install
#>
[CmdletBinding()]
param(
    [string]$Repository = 'linoreal/sillicene',
    [string]$Tag = '',
    [string]$WorkDir = (Join-Path $env:TEMP 'sillicene-updater-test'),
    [switch]$Install,
    [string]$InstallSource = ''
)

$ErrorActionPreference = 'Stop'

function Write-Step([string]$Message) {
    Write-Host "==> $Message" -ForegroundColor Cyan
}

function Write-Ok([string]$Message) {
    Write-Host "ok  $Message" -ForegroundColor Green
}

function Stop-Test([string]$Message) {
    Write-Host "FAIL $Message" -ForegroundColor Red
    exit 1
}

function Get-GitHubToken {
    if ($env:GITHUB_TOKEN) {
        return $env:GITHUB_TOKEN.Trim()
    }
    try {
        $request = "protocol=https`nhost=github.com`n`n"
        $answer  = $request | & git credential fill 2>$null
        $line    = $answer | Where-Object { $_ -like 'password=*' } | Select-Object -First 1
        if ($line) {
            return ($line -replace '^password=', '').Trim()
        }
    } catch {
        # No helper, no credentials; public repositories still work.
    }
    return ''
}

$token = Get-GitHubToken
$headers = @{
    'User-Agent' = 'sillicene-updater-test'
    'Accept'     = 'application/vnd.github+json'
}
if ($token) {
    $headers['Authorization'] = "Bearer $token"
}

if (Test-Path -LiteralPath $WorkDir) {
    Remove-Item -LiteralPath $WorkDir -Recurse -Force
}
New-Item -ItemType Directory -Path $WorkDir | Out-Null

# --- Release metadata -------------------------------------------------------

$api = if ($Tag) {
    "https://api.github.com/repos/$Repository/releases/tags/$([uri]::EscapeDataString($Tag))"
} else {
    "https://api.github.com/repos/$Repository/releases/latest"
}

Write-Step "Reading release metadata from $api"
try {
    $release = Invoke-RestMethod -Uri $api -Headers $headers -TimeoutSec 30
} catch {
    Stop-Test "cannot read the release: $($_.Exception.Message)"
}

if ($release.draft -or $release.prerelease) {
    Stop-Test "release $($release.tag_name) is a draft or a prerelease"
}
if (-not $release.published_at) {
    Stop-Test "release $($release.tag_name) has no publication date"
}
if ($release.tag_name -notmatch '^sillicene-\d{8}\.\d{4}$') {
    Stop-Test "unexpected release tag: $($release.tag_name)"
}
Write-Ok "release $($release.tag_name), published $($release.published_at)"

$assetName = "$($release.tag_name)-Windows-x64.zip"
$asset     = $release.assets | Where-Object { $_.name -eq $assetName } | Select-Object -First 1
if (-not $asset) {
    $available = ($release.assets | ForEach-Object { $_.name }) -join ', '
    Stop-Test "release has no $assetName (found: $available)"
}
if ($asset.digest -notmatch '^sha256:([0-9a-fA-F]{64})$') {
    Stop-Test "asset has no usable SHA-256 digest: '$($asset.digest)'"
}
$expectedSha  = $Matches[1].ToLowerInvariant()
$expectedSize = [int64]$asset.size
if ($expectedSize -le 0) {
    Stop-Test 'asset size is zero'
}
Write-Ok "$assetName, $expectedSize bytes, sha256 $expectedSha"

# --- Download ---------------------------------------------------------------

$zip = Join-Path $WorkDir $assetName
Write-Step "Downloading $assetName"
$downloadHeaders = $headers.Clone()
$downloadHeaders['Accept'] = 'application/octet-stream'
$assetApi = "https://api.github.com/repos/$Repository/releases/assets/$($asset.id)"

$curl = Get-Command curl.exe -ErrorAction SilentlyContinue
if ($curl) {
    $curlArgs = @('--fail', '--silent', '--show-error', '--location', '--output', $zip)
    if ($token) {
        $curlArgs += @('--header', "Authorization: Bearer $token")
    }
    $curlArgs += @('--header', 'Accept: application/octet-stream', '--header', 'User-Agent: sillicene-updater-test', $assetApi)
    & $curl.Path @curlArgs
    if ($LASTEXITCODE -ne 0) {
        Stop-Test "curl failed with exit code $LASTEXITCODE"
    }
} else {
    Invoke-WebRequest -Uri $assetApi -Headers $downloadHeaders -OutFile $zip -TimeoutSec 600
}

$actualSize = (Get-Item -LiteralPath $zip).Length
if ($actualSize -ne $expectedSize) {
    Stop-Test "size mismatch: expected $expectedSize, got $actualSize"
}
$actualSha = (Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash.ToLowerInvariant()
if ($actualSha -ne $expectedSha) {
    Stop-Test "SHA-256 mismatch: expected $expectedSha, got $actualSha"
}
Write-Ok 'size and SHA-256 match the release metadata'

# --- Extract ----------------------------------------------------------------

$payload = Join-Path $WorkDir 'payload'
New-Item -ItemType Directory -Path $payload | Out-Null
Write-Step 'Extracting the package'
& "$env:SystemRoot\System32\tar.exe" -xf $zip -C $payload
if ($LASTEXITCODE -ne 0) {
    Stop-Test "tar failed with exit code $LASTEXITCODE"
}

$launcher = Get-ChildItem -LiteralPath $payload -Filter 'sillicene_launcher.exe' -Recurse -File |
    Select-Object -First 1
if (-not $launcher) {
    Stop-Test 'package has no sillicene_launcher.exe'
}
$payloadRoot = $launcher.Directory.FullName
$launcherRel = $launcher.FullName.Substring($payloadRoot.Length).TrimStart('\', '/') -replace '\\', '/'
foreach ($required in @('sillicene.exe', 'kyty_updater.exe')) {
    if (-not (Test-Path -LiteralPath (Join-Path $payloadRoot $required))) {
        Stop-Test "package has no $required"
    }
}
Write-Ok "package root $payloadRoot"

# --- Validate ---------------------------------------------------------------

$target = Join-Path $WorkDir 'target'
New-Item -ItemType Directory -Path $target | Out-Null

$updater = Join-Path $payloadRoot 'kyty_updater.exe'
Write-Step 'Running kyty_updater --validate'
& $updater --validate $payloadRoot $target $launcherRel
if ($LASTEXITCODE -ne 0) {
    Stop-Test "validate failed with exit code $LASTEXITCODE"
}
Write-Ok 'validate accepted the payload'

# --- Optional install -------------------------------------------------------

if ($Install) {
    $source = if ($InstallSource) { $InstallSource } else { Join-Path $PSScriptRoot '..\_Build\build\launcher' }
    if (-not (Test-Path -LiteralPath $source)) {
        Stop-Test "no local installation to copy from: $source"
    }
    $install = Join-Path $WorkDir 'install'
    Write-Step "Copying $source to $install"
    Copy-Item -LiteralPath $source -Destination $install -Recurse -Force

    # A launcher that already exited is treated as "parent is gone".
    $helper = Start-Process -FilePath "$env:SystemRoot\System32\cmd.exe" `
        -ArgumentList '/c', 'exit', '0' -PassThru -WindowStyle Hidden
    $helper.WaitForExit()

    Write-Step 'Running kyty_updater --install'
    & $updater --install $payloadRoot $install $launcherRel $helper.Id $WorkDir
    $installExit = $LASTEXITCODE

    Start-Sleep -Seconds 8
    $restarted = @(Get-Process -Name 'sillicene_launcher' -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -and $_.Path.StartsWith($install, [StringComparison]::OrdinalIgnoreCase) })
    $restarted | ForEach-Object { Stop-Process -Id $_.Id -Force -ErrorAction SilentlyContinue }

    if ($installExit -ne 0) {
        Stop-Test "install failed with exit code $installExit"
    }
    if ($restarted.Count -ne 1) {
        Stop-Test "expected the updated launcher to restart once, got $($restarted.Count)"
    }
    if (Test-Path -LiteralPath (Join-Path $install '.kyty-update-lock')) {
        Stop-Test 'install left its lock directory behind'
    }
    if ((Get-FileHash -LiteralPath (Join-Path $install $launcherRel) -Algorithm SHA256).Hash -ne
        (Get-FileHash -LiteralPath (Join-Path $payloadRoot $launcherRel) -Algorithm SHA256).Hash) {
        Stop-Test 'installed launcher does not match the payload'
    }
    Write-Ok 'install replaced the launcher and restarted it'
}

Write-Host ''
Write-Host "PASS $($release.tag_name)" -ForegroundColor Green
Write-Host "     $assetName"
Write-Host "     sha256 $actualSha"
