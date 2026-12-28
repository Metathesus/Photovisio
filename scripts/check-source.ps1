# Run against the committed tree. Do not rely on .gitignore alone.
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    $files = @(git ls-tree -r --name-only HEAD)
    if ($LASTEXITCODE -or !$files.Count) { throw 'Cannot inspect git tree' }
    $excluded = $files | Where-Object {
        $_ -match '^(runtime/)|(^|/)(build|dist|cache|__pycache__|\.vs)/|(^|/)(AGENTS\.local\.md$|\.env($|\.))|\.(exe|dll|ini|log|dmp|pdb|pyc|zip|7z|pem|pfx|key)$'
    }
    if ($excluded) { throw "Files outside source scope: $excluded" }
    $upstream = @{
        'LICENSE' = 'f288702d2fa16d3cdf0035b15a9fcbc552cd88e7'
        'Sources/CMpv/include/mpv/client.h' = 'f970b9ab5dc792a20c8a5d4eca5a4526fbadb594'
        'Sources/CMpv/include/mpv/render.h' = '0b59982fc49974af0aa644c0b6e34fbdac6b38a6'
        'Sources/CMpv/include/mpv/render_gl.h' = 'aa2719d5c4ebfa1ecaee469b563d138e10b1df4e'
    }
    foreach ($path in $upstream.Keys) {
        if ((git rev-parse "HEAD:$path") -ne $upstream[$path]) {
            throw "Upstream licence or header changed. Review notices and reference hash for $path"
        }
    }
    foreach ($file in 'AUTHORS.md','THIRD-PARTY-NOTICES.md','docs/LICENCES.md','windows/src/About.h',
                      'windows/README.txt','README.md','README.en.md','windows/portable.ps1','windows/CMakeLists.txt','windows/video-pv2.cmake',
                      'common/MediaRules.h','common/Slideshow.h','common/Duplicates.h','common/RulesTest.cpp',
                      'linux/CMakeLists.txt','linux/main.cpp','linux/package.sh','linux/test_catalog.cpp','linux/test_smb.py') {
        if ($file -notin $files) { throw "Missing $file" }
    }
    Write-Output "Checked $($files.Count) tracked files, GPLv3 and three ISC headers."
} finally {
    Pop-Location
}
