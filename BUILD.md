# Compilation Windows x64 · Windows x64 build

Pour reproduire la [préversion 0.3.2 pv1](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.2),
compilez le [code de l’application](https://github.com/Metathesus/Photovisio/tree/90ddbfbd4539a9146ed0b884c7643f47f1c1748c)
avec CMake comme ci-dessous. Le moteur vidéo pv1 se compile séparément selon le README
de [l’archive des dépendances](https://github.com/Metathesus/Photovisio/releases/download/v0.3.2/Photovisio-0.3.2-dependencies-source.zip).
Placez `work/libmpv-2.dll` à côté de l’exécutable avec `VIDEO-NOTICES.md` et `licences/`.
Le script `portable.ps1` utilise l’ancienne DLL de Glance pour les tests locaux.

To rebuild [0.3.2 pv1](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.2),
use CMake below on the tagged application source. Follow the dependency archive’s README
to build the video engine separately. Copy `work/libmpv-2.dll`, `VIDEO-NOTICES.md`
and `licences/` beside the executable. The local `portable.ps1` workflow uses the older Glance DLL.

Visual Studio 2022 ou plus récent avec **Développement Desktop en C++**, SDK Windows,
CMake et PowerShell. Utilisez un terminal développeur depuis la racine du dépôt.
Les commandes CMake ci-dessous ne téléchargent aucune DLL.

Use Visual Studio 2022 or newer with **Desktop development with C++**, Windows SDK,
CMake and PowerShell. Run the following in a developer shell at the repository root.
This build does not download the optional video library.

```powershell
cmake -S windows -B build -A x64
cmake --build build --config Release --target Photovisio glance-tests photovisio-tests --parallel 4
ctest --test-dir build -C Release --output-on-failure
```

Le programme se trouve dans `build/Release/Photovisio.exe`. Utilisez un répertoire
de compilation neuf pour tester sans DLL déjà présente. Les sources macOS, les
anciens outils Glance et le script historique `windows/build.sh` ne font pas partie
de cette procédure. Les cibles Windows sont définies dans [CMakeLists.txt](windows/CMakeLists.txt).

The executable is in `build/Release/Photovisio.exe`. Use a clean build directory for
a test without an existing video DLL. Legacy Glance tools, Mac files and the old
`windows/build.sh` script are outside the Photovisio build.

## Vidéo et tests locaux · Local video and tests

```powershell
.\windows\portable.ps1 -MediaTests
```

Ajoutez FFmpeg au PATH pour générer les médias d’essai, ou omettez `-MediaTests` pour
les tests de base. Le script télécharge le ZIP de Glance 0.6.34 si nécessaire et vérifie
les empreintes de l’archive téléchargée et de libmpv. Il crée le dossier
`dist/Photovisio`, un ZIP local et une somme SHA-256. Seuls cinq fichiers sont archivés.
L’option séparée `build\Release\photovisio-tests.exe --network` teste la découverte
Windows sur le réseau local. Elle est exclue des essais automatiques.

Put FFmpeg on PATH to generate test media or omit `-MediaTests` for basic tests.
Both modes prepare a local build with video, fetching Glance 0.6.34 if needed and
verifying the download and DLL. Local archives include the video DLL. Please review
[the outstanding source and licence checks](docs/LICENCES.md) before distribution.

## Sources · Source export

```powershell
.\scripts\source-archive.ps1
```

Depuis un dépôt Git, cette commande contrôle et exporte uniquement le commit courant.
Les fichiers non validés, le cache et le contenu local de `dist` sont exclus. Le nom
du ZIP reprend la version et le début du SHA du commit. Le fichier `.sha256` voisin
permet la vérification avec `Get-FileHash`.

From a Git checkout this exports the committed tree with a SHA-256 sidecar. It
does not include uncommitted changes or the source of the external video engine.
The archive itself can be built with the CMake commands above without Git.
