# Export the committed tree only. This does not package or publish a binary.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & "$PSScriptRoot\check-source.ps1"
    $commit = git rev-parse --verify HEAD
    if ($LASTEXITCODE) { throw 'Cannot resolve HEAD' }
    $header = git show HEAD:windows/src/Version.h
    if (($header -join ' ') -notmatch '(?:PHOTOVISIO|GLANCE)_VERSION_TEXT "(\d+\.\d+\.\d+)"') { throw 'Invalid version' }
    $name = "Photovisio-$($Matches[1])-$($commit.Substring(0,12))"
    New-Item -ItemType Directory -Force -Path dist | Out-Null
    $archive = "dist\$name-source.zip"
    git archive --format=zip "--prefix=$name/" "--output=$archive" $commit
    if ($LASTEXITCODE) { throw 'Source export failed' }
    $hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $archive -Leaf)" | Set-Content -LiteralPath "$archive.sha256" -Encoding ASCII
    Get-Item $archive
} finally {
    Pop-Location
}
