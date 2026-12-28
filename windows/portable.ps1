param([switch]$MediaTests, [switch]$ExifTests, [switch]$DialogTests, [switch]$SideBySide, [switch]$TestsOnly)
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
    & $cmake --build build --config Release --target Photovisio photovisio-tests photovisio-rules --parallel 6
    if ($LASTEXITCODE) {throw 'Build failed'}
    & build\Release\photovisio-rules.exe
    if ($LASTEXITCODE) {throw 'Shared rules tests failed'}
    $scratch = $null
    try {
        $arguments = @()
        if ($MediaTests -or $ExifTests -or $DialogTests) {
            # The test creates Transfers-* beside the sample. Own both in one unique directory.
            $build = (Resolve-Path -LiteralPath 'build').ProviderPath
            $scratch = New-Item -ItemType Directory -Path (Join-Path $build ("test-" + [guid]::NewGuid()))
            $sample = Join-Path $scratch.FullName 'fixture'
            New-Item -ItemType Directory -Path "$sample\Album" -Force | Out-Null
            $subtitle = Join-Path $scratch.FullName 'text.srt'
            Set-Content -LiteralPath $subtitle -Encoding ASCII -Value "1`r`n00:00:00,000 --> 00:00:04,000`r`nPhotovisio`r`n"
            & ffmpeg -nostdin -loglevel error -f lavfi -i testsrc2=size=1280x720:rate=25 -f lavfi -i anullsrc=r=48000:cl=stereo -i $subtitle -t 4 -pix_fmt yuv420p -c:v libx264 -preset ultrafast -c:a aac -c:s mov_text "$sample\02.mp4"
            if ($LASTEXITCODE) {throw 'Cannot generate test video'}
            & build\Release\photovisio-tests.exe --tracks "$sample\02.mp4"
            if ($LASTEXITCODE) {throw 'Video, audio or subtitle check failed'}
            & ffmpeg -nostdin -loglevel error -f lavfi -i smptebars=size=720x480 -frames:v 1 "$sample\01.jpg"
            if ($LASTEXITCODE) {throw 'Cannot generate test JPEG'}
            & ffmpeg -nostdin -loglevel error -f lavfi -i testsrc=size=320x480 -frames:v 1 "$sample\03.png"
            if ($LASTEXITCODE) {throw 'Cannot generate test PNG'}
            Copy-Item "$sample\*.jpg","$sample\*.png" "$sample\Album\"
            New-Item -ItemType File -Path "$sample\ignored.pdf" | Out-Null
            $arguments += $sample
            if ($ExifTests) { $arguments += '--exif' }
            elseif ($DialogTests) { $arguments += '--media' }
            if ($DialogTests) { $arguments += '--dialogs' }
        }
        & build\Release\photovisio-tests.exe @arguments
        if ($LASTEXITCODE) {throw 'Photovisio tests failed'}
    } finally {
        if ($scratch) {
            $path = (Resolve-Path -LiteralPath $scratch.FullName).ProviderPath
            if ((Split-Path -Parent $path) -ne $build -or $path -ne $scratch.FullName -or
                (Get-Item -LiteralPath $path).Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "Unexpected test directory: $path"
            }
            Remove-Item -LiteralPath $path -Recurse -Force
        }
    }
    if ($TestsOnly) { return }
    # CMake checked the pv2 manifest. Package only named files and its verified notices.
    $cache = Join-Path $root 'runtime\pv2'
    $folder = Join-Path $root 'dist\Photovisio'
    $version = (Get-Item 'build\Release\Photovisio.exe').VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Invalid Photovisio version'}
    if ($SideBySide) { $folder = Join-Path $root "dist\Photovisio-$version" }
    $archive = Join-Path $root "dist\Photovisio-$version-pv2-win64.zip"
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
    # Read every entry back before replacing a previous archive.
    $verify = [IO.Compression.ZipFile]::OpenRead($pending)
    try {
        if ($verify.Entries.Count -ne $files.Count) {throw 'Unexpected ZIP inventory'}
        foreach ($key in $files.Keys) {
            $entry = $verify.GetEntry($key)
            if (!$entry) {throw "Missing ZIP entry: $key"}
            $reader = $entry.Open()
            try { $actual = (Get-FileHash -InputStream $reader -Algorithm SHA256).Hash }
            finally { $reader.Dispose() }
            if ($actual -ne (Get-FileHash -LiteralPath $files[$key] -Algorithm SHA256).Hash) {
                throw "ZIP content mismatch: $key"
            }
        }
    } finally { $verify.Dispose() }
    Move-Item -LiteralPath $pending -Destination $archive -Force
    $hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $archive -Leaf)" | Set-Content -LiteralPath "$archive.sha256" -Encoding ASCII
    Get-Item $archive
} finally {
    Pop-Location
}
