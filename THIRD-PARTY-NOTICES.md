# Photovisio · Third-party notices

Photovisio is a Windows adaptation of [Glance 0.6.34](https://github.com/wards999/Glance/tree/v0.6.34).
Glance © 2026 wards999, simon and contributors. Photovisio changes © 2026 Metathesus and
contributors, 19–28 December 2026. The combined program is free software under the
GNU General Public License version 3, without warranty. See LICENSE in the repository
or LICENSE.txt in the local package. Source and build instructions are maintained at
https://github.com/Metathesus/Photovisio.

## Linux preview

The Linux application uses Qt 6 and loads libmpv at runtime. Ubuntu supplies
these libraries and the external tools ExifTool, Python 3, FUSE 3 and rclone.
The package includes the application, its own SMB helper, desktop entry, artwork
and documentation. See /usr/share/doc/photovisio/ for the licence and credits
and the respective Ubuntu package copyright files for system components.

## Files in this tree

The three mpv headers in Sources/CMpv/include/mpv/ retain the following ISC terms.
The first copyright line applies to client.h, the second to render.h and render_gl.h.

```text
/* Copyright (C) 2017 the mpv developers
 * Copyright (C) 2018 the mpv developers
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
```

## Photovisio video engine pv2

The Windows ZIP includes a custom build of libmpv with FFmpeg. Its SHA-256 is
`371d5aa7aac9b2e13df623f8e30c1cd1ed42f3dd62992b2cea4299fb04623c78`.
See VIDEO-NOTICES.md and licences/ in the ZIP for component terms and credits.
The [release page](https://github.com/Metathesus/Photovisio/releases/tag/v0.8.0)
provides the application source and the pv2 dependency source archive with build scripts.
The pv2 build uses the same upstream source archives as pv1 with revised compiler
and linker options. Its README and build.sh document the new build.

## Optional metadata tool

Photovisio can invoke a separately installed copy of [ExifTool by Phil Harvey](https://exiftool.org/).
ExifTool is not bundled with Photovisio. Basic photo metadata is available without it.

## Historical notices from Glance

The following upstream text describes the original Glance distributions. The Glance
video binary, PDFium and macOS libraries listed below are absent from our Windows ZIP.

---

# Third-party software

Glance itself is licensed under the GNU General Public License, version 3 (see `LICENSE`).
The downloads include the following software by others.

## PDFium (`pdfium.dll`, Windows)

Chrome's PDF engine, prebuilt by [bblanchon/pdfium-binaries](https://github.com/bblanchon/pdfium-binaries)
(build chromium/8076). BSD-3-Clause licence, in `pdfium-LICENSE.txt`; the licences of the
libraries built into it are in `pdfium-licenses/`. Source: <https://pdfium.googlesource.com/pdfium/>.

## libmpv (`libmpv-2.dll`, Windows)

mpv's player engine, including FFmpeg and other libraries, prebuilt by
[shinchiro/mpv-winbuild-cmake](https://github.com/shinchiro/mpv-winbuild-cmake), release
`20261021`, file `mpv-dev-x86_64-20261021-git-e471496c56.7z`
(SHA-256 `efc719eff3dc5954b4a5efc800632808bcec01cc9034940dd14e5eb7fe9ea633`). This build is
licensed under the GNU General Public License.

Corresponding source:

- mpv, at the commit this build was made from: <https://github.com/mpv-player/mpv/tree/e471496c56>
- The build scripts, which fetch and record the exact versions of FFmpeg and every other library
  included: <https://github.com/shinchiro/mpv-winbuild-cmake> (release `20261021`)

## libmpv for the Mac (`Glance.app/Contents/Frameworks/`)

libmpv 0.41.0 with FFmpeg and the other libraries it uses (44 files, universal: Apple Silicon and
Intel), as prebuilt and published by [IINA](https://iina.io) at <https://iina.io/dylibs/universal/>
on 2026-10-26. Glance keeps its own copy as the `mac-deps-20261026` release asset
(SHA-256 `07ba5b95e191c530f87282562b360e6070502182b8905e1303eb63868b5cc9e6`, with per-file hashes
inside), and the Mac build checks it. These libraries are under the GNU GPL and LGPL.

Corresponding source:

- mpv 0.41.0: <https://github.com/mpv-player/mpv/tree/v0.41.0>
- FFmpeg and the other libraries, and how IINA builds them: <https://github.com/iina/iina> (see
  `other/download_libs.sh` and IINA's build documentation) and each library's own project.

## mpv client API headers (`Sources/CMpv/include/mpv/`, used by both versions)

`client.h`, `render.h` and `render_gl.h` from mpv, under the ISC licence stated at the top of each
file.
