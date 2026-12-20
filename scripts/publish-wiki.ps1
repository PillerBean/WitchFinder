<#
.SYNOPSIS
    Publish docs/wiki/*.md to the GitHub Wiki (WitchFinder.wiki.git).

.DESCRIPTION
    GitHub creates the wiki backing repo lazily: it does not exist until the
    first page is saved once through the web UI. There is no API for that
    first page. If the clone fails with "Repository not found":
      1. open https://github.com/PillerBean/WitchFinder/wiki
      2. click "Create the first page", save any title/content
      3. rerun this script; it overwrites Home and pushes all wiki pages.

    The source of truth is tracked docs/wiki/*.md. This script does not delete
    pages that only exist on the wiki; it updates/adds the local ones.
#>
param(
    [string]$Remote = "https://github.com/PillerBean/WitchFinder.wiki.git",
    [string]$SourceDir = "",
    [string]$CloneDir = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $SourceDir) { $SourceDir = Join-Path $root "docs\wiki" }
if (-not $CloneDir) { $CloneDir = Join-Path $root "_scratch\wiki-clone" }
if (-not (Test-Path -LiteralPath $SourceDir)) { throw "Wiki source directory missing: $SourceDir" }

if (Test-Path -LiteralPath $CloneDir) {
    $resolved = (Resolve-Path -LiteralPath $CloneDir).Path
    $scratchRoot = Join-Path $root "_scratch"
    if (-not $resolved.StartsWith($scratchRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to remove unexpected clone directory: $resolved"
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $CloneDir) | Out-Null

$oldErrorAction = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$cloneOutput = & git clone $Remote $CloneDir 2>&1
$cloneCode = $LASTEXITCODE
$ErrorActionPreference = $oldErrorAction
if ($cloneCode -ne 0) {
    $cloneOutput | ForEach-Object { Write-Host $_ }
    Write-Host ""
    Write-Host "Wiki repository is not initialized yet (GitHub creates it only on the first web save)."
    Write-Host "Open https://github.com/PillerBean/WitchFinder/wiki , click 'Create the first page', save any content, then rerun:"
    Write-Host "  powershell -ExecutionPolicy Bypass -File scripts\publish-wiki.ps1"
    exit 2
}

Copy-Item -Path (Join-Path $SourceDir "*.md") -Destination $CloneDir -Force
Set-Location -LiteralPath $CloneDir
git config user.name "PillerBean"
git config user.email "PillerBean@users.noreply.github.com"
git add -A
if (git diff --cached --quiet) {
    Write-Host "Wiki is already up to date."
    exit 0
}
git commit -m "docs(wiki): sync from docs/wiki (v0.4.0)"
git push origin HEAD:master
if ($LASTEXITCODE -ne 0) { throw "git push to wiki failed ($LASTEXITCODE)." }
Write-Host "Wiki published: https://github.com/PillerBean/WitchFinder/wiki"
