# Tests de régression

Lancer les commandes à la racine du dépôt. Les deux workflows GitHub Actions
se déclenchent sur les demandes de fusion, les envois vers `main` et à la
demande. Ils vérifient les paquets sans les publier.

Le test `shared-rules` s’exécute sur les deux plateformes. Il couvre les filtres,
les extensions vidéo, les limites du diaporama et l’annulation de la recherche
de doublons pendant une comparaison.

## Windows

Choisir la commande selon la modification. Toutes les lignes de ce tableau
laissent `dist` intact.

| Portée | Commande PowerShell |
|---|---|
| Menus EXIF avec et sans outil, orientation, écrans, navigation | `.\windows\portable.ps1 -TestsOnly` |
| Médias, miniatures, transferts, annulations, doublons et préférences | `.\windows\portable.ps1 -TestsOnly -MediaTests` |
| Suite média et commandes ExifTool sur des copies | `.\windows\portable.ps1 -TestsOnly -ExifTests` |
| Suite média et boîtes de dialogue dans une session interactive | `.\windows\portable.ps1 -TestsOnly -DialogTests` |

Les trois dernières commandes nécessitent FFmpeg. Pour les commandes EXIF
réelles, rendre aussi `exiftool.exe` accessible. Le script crée un dossier
`build/test-<GUID>/` par exécution. Il y regroupe médias synthétiques,
miniatures, profils et transferts puis le supprime, même en cas d’erreur.
Pour tester le ZIP lui-même, utiliser une copie de travail isolée et omettre
`-TestsOnly`. Le script installe alors le résultat dans `dist`.

Le contrôle vidéo ouvre un MP4 H.264 généré avec une piste AAC silencieuse
et un sous-titre intégré. Il utilise la DLL placée à côté du programme de test
et vérifie que le texte « Photovisio » est disponible à 0,25 seconde.

**Contrôle manuel du glisser droit**. Préparer deux dossiers temporaires avec
des copies de photos. Faire glisser une copie avec le bouton droit depuis
Photovisio vers l’Explorateur Windows. Vérifier successivement Annuler,
Copier puis Déplacer, en revenant au même état initial entre les essais.
Contrôler la présence des fichiers à la source et à destination. Les tests de
glisser gauche avec Ctrl et Maj ne couvrent pas ce menu.

## Linux

Installer les [dépendances de compilation](../linux/README.md#compilation-sous-ubuntu-depuis-la-racine-des-sources).
Pour vérifier le catalogue, les corrections et les erreurs SMB sans bureau ni serveur,
exécuter les commandes suivantes.

```sh
cmake -S linux -B build/linux -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/linux -j2
ctest --test-dir build/linux --output-on-failure --no-tests=error
```

Le test graphique utilise FFmpeg, Xvfb et xauth. Il crée un album et un profil
temporaires pour vérifier les corrections, la copie, les préférences et le
passage au dossier suivant. Garder la compilation instrumentée dans un dossier distinct.

```sh
cmake -S linux -B build/linux-test -DCMAKE_CXX_FLAGS=-DPV_SMOKE -DBUILD_TESTING=OFF
cmake --build build/linux-test -j2
xvfb-run -a bash linux/test_gui.sh build/linux-test/photovisio
```

Avec rclone et son module SMB, `python3 -B linux/test_mount.py "$(command -v rclone)" --config-only`
contrôle la configuration en mémoire. Sur une machine autorisant FUSE 3,
retirer `--config-only` pour monter un dossier temporaire local, lire un fichier
et vérifier le démontage. Aucun serveur distant n’est nécessaire.

## Paquets

Le workflow Windows relit chaque entrée du ZIP et vérifie le fichier SHA-256.
Sous Linux, `bash linux/package.sh` crée le DEB, les sources et un fichier
d’empreintes. Le workflow extrait le DEB sans l’installer, contrôle son
exécutable et son script SMB, puis vérifie l’archive source.
Les instructions de publication se trouvent dans [BUILD.md](../BUILD.md).
