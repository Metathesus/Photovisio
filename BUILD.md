# Compilation · Build

Voir aussi [l’architecture](docs/ARCHITECTURE.md) et les [tests de régression](docs/TESTS.md).

Sous Ubuntu, consultez le [guide Linux](linux/README.md) et exécutez `bash linux/package.sh` à la racine du dépôt après installation des dépendances.
On Ubuntu, install the dependencies listed in the [Linux guide](linux/README.md) and run `bash linux/package.sh` from the repository root.

## Windows x64

Utilisez Visual Studio 2022 ou plus récent avec **Développement Desktop en C++**,
le SDK Windows et CMake. Lancez PowerShell à la racine du dossier des sources.

Use Visual Studio 2022 or newer with **Desktop development with C++**, the Windows SDK
and CMake. Run PowerShell from the source directory.

## Version portable · Portable build

Pour compiler et tester sans remplacer l’installation locale ni le ZIP existant,
exécutez `.\windows\portable.ps1 -TestsOnly -MediaTests` avec FFmpeg disponible.
Use `-TestsOnly` to skip packaging and leave `dist` untouched.

```powershell
.\windows\portable.ps1 -MediaTests
```

Ajoutez FFmpeg au PATH pour générer les médias d’essai, ou omettez `-MediaTests` pour
les tests de base. Le script compile en Release et installe l’application dans
`dist/Photovisio`. Le ZIP `dist/Photovisio-<version>-pv2-win64.zip` et son empreinte
SHA-256 excluent les préférences, les miniatures et les chemins des éditeurs.
Le test facultatif `build\Release\photovisio-tests.exe --network` interroge le réseau local.

Put FFmpeg on PATH for generated test media, or omit `-MediaTests` for basic tests.
Both modes build the portable app in `dist/Photovisio` and create a ZIP and SHA-256
sidecar. Personal settings and caches are excluded.

Si Photovisio est en cours d’utilisation, ajoutez `-SideBySide` pour installer
la version compilée dans un dossier distinct. Use `-SideBySide` to keep the
running application untouched and stage the build in a versioned folder.

Le paramètre facultatif `-ExifTests` nécessite FFmpeg et ExifTool. Il vérifie
les deux commandes fournies sur des copies temporaires. `-DialogTests`
nécessite FFmpeg et une session Windows interactive. Il teste les fenêtres
de réglage sans modifier les applications par défaut.

Use `-ExifTests` with FFmpeg and ExifTool for the bundled commands on temporary
files. `-DialogTests` requires FFmpeg and an interactive Windows desktop.

## Moteur vidéo · Video engine

La première compilation récupère le [ZIP de référence pv2](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-0.8.0-pv2-win64.zip)
et vérifie son SHA-256. Seuls `libmpv-2.dll`, `VIDEO-NOTICES.md` et `licences/`
sont extraits dans `runtime/pv2`. Les compilations suivantes réutilisent ces fichiers
hors ligne. [Le script CMake](windows/video-pv2.cmake) vérifie la DLL et les notices
à chaque compilation. En cas d’erreur d’intégrité, déplacez ce cache puis recompilez.
Pour reconstruire la DLL, suivez le README de
[l’archive des sources pv2](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-pv2-dependencies-source.zip).
Le profil pv2 conserve les composants multimédias de pv1. Les options de compilation
réduisent la taille du code et l’éditeur de liens élimine les sections inutilisées.

The first build downloads and verifies the pinned 0.8.0 portable archive, extracting
only the pv2 video DLL and its notices. Further builds verify and reuse `runtime/pv2`
offline, including after clearing `build`. To rebuild the engine, see the README in
[the matching pv2 sources](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-pv2-dependencies-source.zip).
A rebuild may have a different digest. Test it separately from the pinned cache.

## CMake

Dans un terminal développeur / In a developer shell

```powershell
cmake -S windows -B build -A x64
cmake --build build --config Release --target Photovisio photovisio-tests photovisio-rules --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

Pour une compilation photo seule sans téléchargement, ajoutez `-DPHOTOVISIO_VIDEO=OFF`
à la première commande et utilisez un répertoire de compilation vierge.
For an offline image-only build, configure a fresh directory with `-DPHOTOVISIO_VIDEO=OFF`.

## Sources · Source export

```powershell
.\scripts\source-archive.ps1
```

Depuis un dépôt Git, cette commande contrôle et exporte uniquement le commit courant.
Pour une publication Windows, joignez également le ZIP des sources pv2 et les empreintes.
From a Git checkout this exports the committed application sources. Include the separate
pv2 source archive and checksums with each Windows release.
