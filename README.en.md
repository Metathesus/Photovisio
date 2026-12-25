<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/photovisio-dark.png">
  <img src="docs/branding/photovisio-light.png" width="424" alt="Photovisio">
</picture>

# Photovisio for Windows and Linux

[Français](README.md) · [User guide](windows/README.txt) · [Build](BUILD.md) · [Changes](CHANGELOG.md)

Photovisio is a lightweight alternative to XnView MP, ACDSee and IrfanView for
browsing, organizing and viewing photos and videos. Browse local folders
and network shares, switch to full screen and return to the same selection.
Video playback uses hardware acceleration when available. The interface follows
the Windows colour scheme and supports English and French on Windows.
The native Qt 6 Linux preview currently has a French interface.

**[Download Photovisio 0.7.1 for Ubuntu amd64](https://github.com/Metathesus/Photovisio/releases/download/v0.7.1/Photovisio-Linux-0.7.1-amd64.deb)** · [Linux guide in French](linux/README.md)

From your download folder, run `sudo apt install ./Photovisio-Linux-0.7.1-amd64.deb`.

**[Download Photovisio 0.7.1 for Windows x64](https://github.com/Metathesus/Photovisio/releases/download/v0.7.1/Photovisio-0.7.1-pv1-win64.zip)** · Portable pre-release

Extract the ZIP and run `Photovisio.exe`. Keep the included
`libmpv-2.dll` next to it for video playback. The [release page](https://github.com/Metathesus/Photovisio/releases/tag/v0.7.1)
also provides the application source, video engine source and SHA-256 checksums.

## Windows controls

Press E to adjust a photo, hold B to compare and press Ctrl+S to create a new file.
Windows caches are stored under `%LOCALAPPDATA%\Photovisio`.

| Action | Control |
| --- | --- |
| Browse folders | Start Photovisio.exe without arguments |
| View a file directly | Open the file with Photovisio |
| Select a thumbnail or row | Single click |
| Open selection | Double-click or Enter |
| Copy or move selected files | Right-click → Send to |
| Send one file to an editor | Right-click → Open with |
| Show photo metadata | Right-click → EXIF → Basic metadata or Alt+Enter |
| Switch displays in full screen | Ctrl+M |
| Next or previous file in full screen | Space or Backspace |
| Pause or resume video | Left-click the video |
| Toggle slideshow | S |
| Return to the browser | Double-click or Escape |

Press **Ctrl+D** to pin a folder. Open **Network** to find visible computers or
press **Ctrl+L** to enter a path. Details view includes dates and dimensions.
The [guide](windows/README.txt) explains drag and drop, batch renaming and duplicate
detection. Paths, favourites and thumbnails may persist locally. Deleting a file
on a network share may be permanent.

## Formats and editors

Choose **⚙ → General → Supported formats** to see the extensions recognized on this PC.
Image support follows the installed Windows decoders. Playback depends on each file’s codec.

| Type | Examples depending on configuration |
| --- | --- |
| Images | JPEG, PNG, animated GIF, BMP, TIFF, ICO |
| Other Windows decoders | WebP, HEIC, AVIF, JPEG XL, RAW (CR3, NEF, ARW, DNG…) |
| Videos with pv1 | MP4, MOV, MKV, AVI, WebM, M2TS |

Under **⚙ → Tools → Manage editors**, add an `.exe`, choose its name and position, and select
photos, videos or both. Right-click a thumbnail, a row or the full-screen view and
choose **Open with**. The editor receives the original. Press **Ctrl+R** to reload
an edited photo.

## Metadata and ExifTool commands

Basic metadata is built in. For **Full metadata** and batch commands, install
[ExifTool](https://exiftool.org/) separately. Set its location and name your
commands under **⚙ → Tools → ExifTool commands**. Select photos or videos, then
**right-click → EXIF**. Review the arguments before confirming. Test on copies
because Ctrl+Z cannot undo these changes.

Preferences are stored in `%APPDATA%\Photovisio`. First launch imports legacy INI
files without overwriting an existing profile.

See [build instructions](BUILD.md) for Visual Studio, CMake, pv1 and tests.

## Credits and licence

Derived from [Glance 0.6.34](https://github.com/wards999/Glance/tree/v0.6.34)
© 2026 wards999, simon and contributors. Windows changes © 2026 Metathesus and
contributors, 19–25 December 2026, include the browser, network navigation, media
controls and artwork. As of 0.4.0, Photovisio’s source tree excludes the Glance PDF reader and updater.

You may use, modify and redistribute Photovisio under the [GNU GPL version 3](LICENSE),
without warranty. See [credits](AUTHORS.md) and [third-party notices](THIRD-PARTY-NOTICES.md).
