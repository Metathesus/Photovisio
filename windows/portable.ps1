param([switch]$MediaTests, [switch]$ExifTests, [switch]$DialogTests, [switch]$SideBySide)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -First 1
    if (!$cmake) {
        $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    }
    & $cmake -S windows -B build -A x64 -DPHOTOVISIO_VIDEO=ON
    if ($LASTEXITCODE) {throw 'Configuration failed'}
    & $cmake --build build --config Release --target Photovisio photovisio-tests --parallel 6
    if ($LASTEXITCODE) {throw 'Build failed'}
    $arguments = @()
    if ($MediaTests -or $ExifTests -or $DialogTests) {
        $sample = Join-Path "$root\build" ("fixture-" + [guid]::NewGuid())
        New-Item -ItemType Directory -Path "$sample\Album" -Force | Out-Null
        & ffmpeg -loglevel error -f lavfi -i testsrc2=size=1280x720:rate=25 -t 4 -pix_fmt yuv420p "$sample\02.mp4"
        & ffmpeg -loglevel error -f lavfi -i smptebars=size=720x480 -frames:v 1 "$sample\01.jpg"
        & ffmpeg -loglevel error -f lavfi -i testsrc=size=320x480 -frames:v 1 "$sample\03.png"
        Copy-Item "$sample\*.jpg","$sample\*.png" "$sample\Album\"
        New-Item -ItemType File -Path "$sample\ignored.pdf" | Out-Null
        $arguments += $sample
        if ($ExifTests) { $arguments += '--exif' }
        elseif ($DialogTests) { $arguments += '--media' }
        if ($DialogTests) { $arguments += '--dialogs' }
    }
    & build\Release\photovisio-tests.exe @arguments
    if ($LASTEXITCODE) {throw 'Photovisio tests failed'}
    # CMake checked the pv1 manifest. Package only named files and its verified notices.
    $cache = Join-Path $root 'runtime\pv1'
    $folder = Join-Path $root 'dist\Photovisio'
    $version = (Get-Item 'build\Release\Photovisio.exe').VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Invalid Photovisio version'}
    if ($SideBySide) { $folder = Join-Path $root "dist\Photovisio-$version" }
    $archive = Join-Path $root "dist\Photovisio-$version-pv1-win64.zip"
    $files = [ordered]@{
        'Photovisio.exe' = 'build\Release\Photovisio.exe'
        'LICENSE.txt' = 'LICENSE'
        'THIRD-PARTY-NOTICES.md' = 'THIRD-PARTY-NOTICES.md'
        'README.txt' = 'windows\README.txt'
        'libmpv-2.dll' = 'build\Release\libmpv-2.dll'
        'VIDEO-NOTICES.md' = 'build\Release\VIDEO-NOTICES.md'
    }
    foreach ($notice in (Get-ChildItem -LiteralPath "$cache\licences" -Recurse -File -Force)) {
        $key = $notice.FullName.Substring($cache.Length + 1).Replace('\', '/')
        $files[$key] = $notice.FullName
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    New-Item -ItemType Directory -Path $folder -Force | Out-Null
    $pending = "$archive.partial"
    $stream = [IO.File]::Open($pending, [IO.FileMode]::Create, [IO.FileAccess]::Write)
    try {
        $zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
        try {
            foreach ($key in $files.Keys) {
                $source = (Resolve-Path -LiteralPath $files[$key]).Path
                $dest = Join-Path $folder $key
                [IO.Directory]::CreateDirectory((Split-Path -Parent $dest)) | Out-Null
                Copy-Item -LiteralPath $source -Destination $dest -Force
                [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip, $source, $key) | Out-Null
            }
        } finally { $zip.Dispose() }
    } finally { $stream.Dispose() }
    Move-Item -LiteralPath $pending -Destination $archive -Force
    $hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $archive -Leaf)" | Set-Content -LiteralPath "$archive.sha256" -Encoding ASCII
    Get-Item $archive
} finally {
    Pop-Location
}
