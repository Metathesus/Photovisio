# Local use only while DLL source review is pending. See docs/LICENCES.md.
param([switch]$MediaTests)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -First 1
    if (!$cmake) {
        $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        $cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    }
    & $cmake -S windows -B build -A x64
    if ($LASTEXITCODE) {throw 'Configuration failed'}
    & $cmake --build build --config Release --target Photovisio glance-tests photovisio-tests --parallel 6
    if ($LASTEXITCODE) {throw 'Build failed'}
    $dll = 'build\upstream\Glance\libmpv-2.dll'
    if (!(Test-Path $dll)) {
        $url = 'https://github.com/wards999/Glance/releases/download/v0.6.34/Glance-win-v0.6.34.zip'
        Invoke-WebRequest $url -OutFile build\glance.zip -UseBasicParsing
        if ((Get-FileHash build\glance.zip).Hash -ne 'B5E31DCEA906F773A2B1C7F619461C6785CA10E2A6A35F0C06B23C592D394683') {throw 'Archive hash mismatch'}
        Expand-Archive build\glance.zip build\upstream -Force
    }
    if ((Get-FileHash $dll).Hash -ne '04E4D27DC385DC18DDD93FBE69C75E635B864F3C6EC53A9122DF54C2F7842F4A') {throw 'libmpv hash mismatch'}
    Copy-Item $dll build\Release\
    & build\Release\glance-tests.exe
    if ($LASTEXITCODE) {throw 'Glance tests failed'}
    $arguments = @()
    if ($MediaTests) {
        $sample = Join-Path "$root\build" ("fixture-" + [guid]::NewGuid())
        New-Item -ItemType Directory -Path "$sample\Album" -Force | Out-Null
        & ffmpeg -loglevel error -f lavfi -i testsrc2=size=1280x720:rate=25 -t 4 -pix_fmt yuv420p "$sample\02.mp4"
        & ffmpeg -loglevel error -f lavfi -i smptebars=size=720x480 -frames:v 1 "$sample\01.jpg"
        & ffmpeg -loglevel error -f lavfi -i testsrc=size=320x480 -frames:v 1 "$sample\03.png"
        Copy-Item "$sample\*.jpg","$sample\*.png" "$sample\Album\"
        New-Item -ItemType File -Path "$sample\ignored.pdf" | Out-Null
        $arguments += $sample
    }
    & build\Release\photovisio-tests.exe @arguments
    if ($LASTEXITCODE) {throw 'Photovisio tests failed'}
    $folder = 'dist\Photovisio'
    New-Item -ItemType Directory $folder -Force | Out-Null
    Copy-Item build\Release\Photovisio.exe $folder
    if (!(Test-Path "$folder\libmpv-2.dll") -or (Get-FileHash "$folder\libmpv-2.dll").Hash -ne (Get-FileHash $dll).Hash) {
        Copy-Item $dll $folder
    }
    Copy-Item LICENSE "$folder\LICENSE.txt"
    Copy-Item THIRD-PARTY-NOTICES.md "$folder\THIRD-PARTY-NOTICES.md"
    Copy-Item windows\README.txt "$folder\README.txt"
    # Never include user preferences, paths, thumbnails or history in a packaged build.
    $files = 'Photovisio.exe','libmpv-2.dll','LICENSE.txt','THIRD-PARTY-NOTICES.md','README.txt' |
        ForEach-Object {Join-Path $folder $_}
    $version = (Get-Item "$folder\Photovisio.exe").VersionInfo.ProductVersion
    if ($version -notmatch '^\d+\.\d+\.\d+$') {throw 'Invalid Photovisio version'}
    $archive = "dist\Photovisio-$version-win64-local.zip"
    Compress-Archive -LiteralPath $files -DestinationPath $archive -Force
    $hash = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    "$hash  $(Split-Path $archive -Leaf)" | Set-Content -LiteralPath "$archive.sha256" -Encoding ASCII
    Write-Warning 'Local build with libmpv. Review docs/LICENCES.md before distribution.'
    Get-Item $archive
} finally {
    Pop-Location
}
