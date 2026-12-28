# Architecture de Photovisio

Les deux applications parcourent un dossier, construisent une liste de lecture
et ouvrent le média sélectionné. Les commandes de fichiers s’appliquent aux
originaux. Les corrections photo restent en mémoire ou dans le profil avant
l’export vers un nouveau fichier.

| Fonction | Windows | Linux |
|---|---|---|
| Explorateur et sélection | `Browser.cpp`, `BrowserCatalog.inc`, `BrowserTree.inc`, `BrowserView.inc` | `main.cpp`, `Explorer.inc`, `Catalog.h` |
| Visionneuse et diaporama | `Viewer.cpp`, `ViewerNavigation.cpp`, `Navigator.cpp`, `MediaBar.h` | `Viewer.inc`, `Controls.h` |
| Photo | `ViewerGraphics.cpp`, `ViewerEditing.cpp`, `Decoder.cpp`, `Editing.cpp`, `ParameterStore.cpp` | `Editing.inc`, `Corrections.h` |
| Vidéo | `Video.cpp`, `windows/thumbnails/VideoThumbnail.cpp` | `Player.h`, `VideoStats.h` |
| Transferts et réseau | `BrowserCommands.inc`, `BrowserDrag.inc`, `FileCommands.cpp`, `ShellActions.cpp`, `Network.cpp` | `FileActions.inc`, `Network.h`, `smb.py` |
| Réglages et EXIF | `Settings.cpp`, `PreferencePages.inc`, `ExifTool.cpp` | `Preferences.inc`, `Exif.h` |

Les chemins courts partent de `windows/src/` ou de `linux/`. Les fichiers
`.inc` font partie de la classe ou du fichier qui les inclut.

## Règles communes

Le dossier [common](../common/) contient du C++17 indépendant de Qt et de Win32.
Les deux compilations exécutent le même programme de test, `RulesTest.cpp`.

- `MediaRules.h` associe un type de fichier à chaque filtre et distingue les
  lignes visibles des médias lisibles. Un dossier apparaît dans la grille mais
  reste hors de la liste de lecture. Le tableau des extensions vidéo indique
  celles qui restent propres à Windows.
- `Slideshow.h` borne la durée des photos et parcourt les dossiers voisins déjà
  triés. Chaque application applique ses propres règles d’accès et de tri.
- `Duplicates.h` regroupe les candidats par taille puis par égalité de contenu.
  Windows fournit le lecteur de fichiers dans `Catalog.cpp`. La préversion Linux
  teste l’algorithme sans encore proposer cette recherche dans l’interface.

## Profils et sorties de compilation

Windows lit les préférences dans `%APPDATA%\Photovisio` et crée ses caches
dans `%LOCALAPPDATA%\Photovisio`. La migration des anciens INI portables
préserve un profil existant. Linux utilise les répertoires XDG de configuration
et de cache. Le processus `smb.py` reçoit les identifiants par un tube et
conserve la configuration rclone en mémoire pendant la session.

Les compilations vont dans `build/`. Le cache vérifié `runtime/pv2/` sert
aux reconstructions Windows hors ligne. `dist/` peut contenir une installation
active, des données personnelles anciennes et des archives de publication.
Pour une sauvegarde, conserver aussi les fichiers locaux absents d’un export Git.

## Décisions techniques

- [Interfaces Win32 et Qt](decisions/001-win32-et-qt.md)
- [Distribution de libmpv et contrôle de pv2](decisions/002-moteur-video-pv2.md)
- [Vérifications avant publication](TESTS.md)
