<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/photovisio-dark.png">
  <img src="docs/branding/photovisio-light.png" width="424" alt="Photovisio">
</picture>

# Photovisio for Windows x64

[Français](README.md) · [User guide](windows/README.txt) · [Build](BUILD.md) · [Changes](CHANGELOG.md)

Browse local folders and network shares, view photos and videos full screen, then
return to the same selection. Photovisio follows the Windows colour scheme and
supports both English and French.

**[Download Photovisio 0.3.2 for Windows x64](https://github.com/Metathesus/Photovisio/releases/download/v0.3.2/Photovisio-0.3.2-pv1-win64.zip)** · Portable pre-release, 18.5 MB

Extract the ZIP to a writable folder and run `Photovisio.exe`. Keep the included
`libmpv-2.dll` next to it for video playback. The [release page](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.2)
also provides the application source, video engine source and SHA-256 checksums.

| Action | Control |
| --- | --- |
| Browse folders | Start Photovisio.exe without arguments |
| View a file directly | Open the file with Photovisio |
| Select a thumbnail or row | Single click |
| Open selection | Double-click or Enter |
| Next or previous file in full screen | Space or Backspace |
| Pause or resume video | Left-click the video |
| Toggle slideshow | S |
| Return to the browser | Double-click or Escape |

Press **Ctrl+D** to pin a folder. Open **Network** to find visible computers or
press **Ctrl+L** to enter a path. Details view includes dates and dimensions.
The [guide](windows/README.txt) explains drag and drop, batch renaming and duplicate
detection. Paths, favourites and thumbnails may persist locally. Deleting a file
on a network share may be permanent.

See [build instructions](BUILD.md) for Visual Studio, CMake, optional video and testing.

## Credits and licence

Derived from [Glance 0.6.34](https://github.com/wards999/Glance/tree/v0.6.34)
© 2026 wards999, simon and contributors. Windows changes © 2026 Metathesus and
contributors, 19–21 December 2026, include the browser, network navigation, media
controls and artwork. PDF support and the Glance auto-updater are disabled.

You may use, modify and redistribute Photovisio under the [GNU GPL version 3](LICENSE),
without warranty. See [credits](AUTHORS.md) and [third-party notices](THIRD-PARTY-NOTICES.md).
