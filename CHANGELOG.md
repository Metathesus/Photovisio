# Historique · Changelog

## [0.8.0 · Windows et Linux · Préversion / Pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.8.0)

- Windows embarque le moteur vidéo pv2. La DLL passe de 40,62 à 28,77 Mo (−29,2 %), avec les mêmes décodeurs et la prise en charge des sous-titres.
- L’explorateur et la visionneuse Windows sont répartis en modules. Les deux plateformes partagent les filtres, les règles de diaporama et des tests de non-régression.
- Une annulation pendant la dernière comparaison de doublons écarte aussi les résultats partiels. Les tests de médias isolent les miniatures et nettoient leurs fichiers temporaires.
- Windows now ships pv2, a 29.2% smaller video DLL with the same decoder selection and subtitle support. The Windows browser and viewer have been split into modules. Windows and Linux share filtering, slideshow rules and regression tests.
- Cancelling a duplicate search during the final comparison now discards partial results. The media tests isolate thumbnails and clean up temporary files.

## [0.7.1 · Windows et Linux · Préversion / Pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.7.1)

- Première préversion Linux publique pour Ubuntu amd64, en français. Explorateur Qt 6, favoris, partages SMB, lecture vidéo intégrée, diaporama et outils photo.
- First public Linux preview for Ubuntu amd64 with a French interface, Qt 6 browser, SMB shares, embedded video, slideshows and photo tools.

- En plein écran, menus photo et vidéo simplifiés, sous-menus Édition et Affichage, et accès à Envoyer vers. Ctrl+C copie la photo en pleine résolution avec les corrections.
- E ouvre les ajustements. Maintenir B masque les corrections le temps de comparer. Les réglages mémorisés par photo se gèrent dans Paramètres → Outils.
- Streamlined full-screen menus with Send to, Edit and Display. Ctrl+C copies the adjusted image at full resolution. Press E to adjust, hold B to compare and manage saved photo adjustments in Settings → Tools.

## [0.7.0 · 2026-12-25 · Préversion Windows / Windows pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.7.0)

- Gestion des dossiers dans l’arborescence, glisser droit vers l’Explorateur Windows et menu « Envoyer vers » avec favoris et destinations récentes.
- Paramètres regroupés en neuf rubriques avec mémorisation de la dernière rubrique ouverte.
- Manage folders in the tree, right-drag to File Explorer and send media to favorite or recent folders. Settings now remembers the last of nine categories visited.

- Le diaporama peut continuer dans les dossiers voisins. Le choix du dossier de démarrage indique clairement le dossier utilisé.
- Slideshows can continue in sibling folders. Startup settings clarify which folder will open.

## 0.6.0 · Versions locales / Local builds

- Windows et Linux · Le diaporama peut continuer dans les dossiers voisins. Le libellé du dossier de démarrage précise qu’il s’agit du dossier actuellement ouvert.
- Linux · Paramètres réorganisés, choix du dossier initial et gestion des montages SMB temporaires avec historique sans mot de passe.
- Windows and Linux · Optional slideshow across sibling folders and clearer startup folder controls.
- Linux · Grouped settings, startup folder selection and temporary SMB mounts with password-free history.

## [0.5.1 · 2026-12-22 · Préversion / Pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.5.1)

- Un seul menu **EXIF** dans l’explorateur. Les métadonnées de base restent accessibles pour une photo avec Alt+Entrée. Les métadonnées complètes et les commandes par lot apparaissent si ExifTool est disponible.
- A single **EXIF** menu in the browser. Alt+Enter shows built-in metadata for a photo. Full metadata and batch commands appear when ExifTool is available.
- Cette publication inclut aussi les versions locales 0.3.4, 0.4.0 et 0.5.0 décrites ci-dessous. This release also includes the local builds listed below.

## 0.5.0 · 2026-12-22 · Version locale / Local build

- Commandes ExifTool nommées pour la sélection, lecture des métadonnées et confirmation avant exécution. ExifTool est un programme externe facultatif.
- Durée de diaporama personnalisable, menus contextuels adaptés au thème, préférences dans le profil utilisateur, collage direct et sélection des extensions proposées à Windows.
- Named ExifTool commands for selected files, read-only file information and confirmation before running commands. ExifTool is an optional external program.
- Custom slideshow interval, theme-aware menus, roaming preferences, direct paste and extension selection for Windows registration.

## 0.4.0 · 2026-12-21 · Version locale / Local build

- Photovisio partage le même code de détection des formats entre l’explorateur et la visionneuse. Le moteur et les tests sont compilés à partir d’une bibliothèque commune.
- Suppression des anciens modules PDF, de mise à jour et de visionnage en fenêtre, ainsi que du projet macOS de Glance. Les crédits et les licences sont conservés.
- The browser and viewer share format detection. The application and tests link to the same core library. Removed the legacy PDF, updater, windowed viewer and Glance macOS code, retaining credits and licences.

## 0.3.4 · 2026-12-21 · Version locale / Local build

- Le plein écran suit par défaut l’explorateur de Photovisio ou le pointeur lors d’une ouverture depuis Windows. Ctrl+M change d’écran pour la session. Le menu permet de choisir un écran fixe.
- Full screen follows the browser or the mouse pointer on a direct launch. Ctrl+M switches displays for the session. A fixed display can be selected in the menu.

## [0.3.3 · 2026-12-21 · Préversion / Pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.3)

- « Formats pris en charge » affiche les extensions reconnues sur chaque PC.
- « Ouvrir avec » dans l’explorateur et en plein écran. Les éditeurs sont configurables par type de média.
- Le moteur allégé pv1 et ses notices sont vérifiés et inclus par défaut dans les compilations Windows et les ZIP.
- Supported formats lists the extensions recognized on this PC. Open with uses a configurable list of photo and video editors in the browser and full-screen view.
- Windows builds and ZIPs now use the verified lightweight pv1 runtime and its notices by default.

## [0.3.2 · 2026-12-21 · Préversion / Pre-release](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.2)

- Mentions bilingues dans les deux menus « À propos », crédits et notices ISC.
- Compilation et tests Windows sur GitHub, export séparé du code source et empreintes SHA-256.
- Bilingual notices in both About menus, credits, Windows CI and separate checksummed source archives.
- Moteur vidéo pv1 compilé pour Windows x64 avec Direct3D 11. Sources et licences incluses dans une archive séparée.
- Custom pv1 video engine for Windows x64 with Direct3D 11. Sources and licences available separately.

## 0.3.1

- Nouvelle identité visuelle, icône Windows multirésolution et logos clair et sombre.
- New artwork, multi-size Windows icon and light/dark logos.

## 0.3.0

- Navigation réseau à la demande, noms de volumes, explorateur compact et barre multimédia commune en bas de l’écran.
- On-demand network browsing, volume labels, compact explorer and matching bottom media controls.

## 0.1.0 – 0.2.0

- Adaptation Windows de Glance 0.6.34. Explorateur, favoris, miniatures, détails, opérations sur les fichiers et plein écran.
- Windows adaptation of Glance 0.6.34 with browsing, favourites, thumbnails, details, file operations and full-screen viewing.
