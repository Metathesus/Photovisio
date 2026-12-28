# 002 · Moteur vidéo et distribution

L’application portable Windows embarque la DLL allégée pv2. Le script
[`video-pv2.cmake`](../../windows/video-pv2.cmake) vérifie le téléchargement
initial, puis le manifeste de la DLL et des licences à chaque compilation.
Le ZIP portable embarque les fichiers explicitement sélectionnés par
[`portable.ps1`](../../windows/portable.ps1). Le script relit chaque entrée et
compare son empreinte avec le fichier source avant de remplacer le ZIP.

Pour changer de moteur, revoir ensemble les empreintes, les licences, les
sources des dépendances et les tests vidéo. Conserver l’archive des sources
pv2 parmi les pièces de la publication Windows.

## Mesures de la version 0.8.0

À sources amont identiques, la DLL passe de 40 620 032 à 28 767 744 octets
(−29,2 %). FFmpeg utilise `-Os`, les dépendances CMake utilisent `-Oz` et
les composants Meson privilégient la taille, à l’exception de dav1d.
L’éditeur de liens élimine les sections inutilisées et fusionne les sections
identiques lorsque cette opération est sûre.

La comparaison des fichiers `config_components.h` de FFmpeg donne les mêmes
514 décodeurs activés. Les listes de décodeurs et de formats exposées par mpv
ont été comparées à celles de la DLL distribuée en 0.7.1. Sur cinq vidéos
synthétiques H.264, HEVC, AV1 et VP9, les empreintes des images de référence
avec et sans sous-titres concordent sous Direct3D 11. Cette vérification
inclut deux vidéos 4K. Elle ne couvre pas toutes les combinaisons de codecs.

Linux charge la bibliothèque système avec `QLibrary` et utilise le rendu
OpenGL de mpv dans un composant Qt. Les en-têtes du dépôt complet permettent
de compiler sans extraire un paquet de développement dans le dossier Windows.
Ils ne fournissent aucune bibliothèque à l’exécution.
