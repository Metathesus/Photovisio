<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/photovisio-dark.png">
  <img src="docs/branding/photovisio-light.png" width="424" alt="Photovisio">
</picture>

# Photovisio pour Windows et Linux

[English](README.en.md) · [Guide utilisateur](windows/README.txt) · [Compilation](BUILD.md) · [Versions](CHANGELOG.md)

Photovisio est une alternative légère à XnView MP, ACDSee et IrfanView pour parcourir,
organiser et visionner des photos et vidéos. Passez de l’explorateur au
plein écran puis retrouvez votre sélection, sur le PC ou sur un partage réseau.
Le lecteur vidéo utilise l’accélération matérielle quand elle est disponible.
La version Windows suit le thème du système et propose le français et l’anglais.
La préversion Linux utilise Qt 6 et une interface sombre en français.

**[Télécharger Photovisio 0.7.1 pour Ubuntu amd64](https://github.com/Metathesus/Photovisio/releases/download/v0.7.1/Photovisio-Linux-0.7.1-amd64.deb)** · [Guide Linux](linux/README.md)

Depuis le dossier de téléchargement, exécutez `sudo apt install ./Photovisio-Linux-0.7.1-amd64.deb`.

**[Télécharger Photovisio 0.7.1 pour Windows x64](https://github.com/Metathesus/Photovisio/releases/download/v0.7.1/Photovisio-0.7.1-pv1-win64.zip)** · Préversion portable

Décompressez le ZIP et lancez `Photovisio.exe`.
Gardez `libmpv-2.dll` à côté de l’exécutable pour lire les vidéos. Le ZIP contient
le moteur vidéo. La [page de la version](https://github.com/Metathesus/Photovisio/releases/tag/v0.7.1)
regroupe aussi les sources de Photovisio, celles du moteur vidéo et les empreintes SHA-256.

## Prise en main sous Windows

En plein écran, ouvrez **Édition → Ajuster l’image** avec E. Maintenez B
pour comparer avant et après correction. Ctrl+S crée un nouveau fichier.
Les caches se trouvent dans `%LOCALAPPDATA%\Photovisio`.

| Action | Commande |
| --- | --- |
| Parcourir ses dossiers | Lancer Photovisio.exe sans argument |
| Afficher directement un média | Ouvrir le fichier avec Photovisio |
| Sélectionner dans la grille ou la liste | Un clic |
| Ouvrir la sélection | Double-clic ou Entrée |
| Copier ou déplacer la sélection | Clic droit → Envoyer vers |
| Envoyer un média à un éditeur | Clic droit → Ouvrir avec |
| Afficher les métadonnées d’une photo | Clic droit → EXIF → Métadonnées de base ou Alt+Entrée |
| Passer au moniteur suivant en plein écran | Ctrl+M |
| Avancer ou reculer en plein écran | Espace ou Retour arrière |
| Mettre une vidéo en pause ou reprendre | Clic gauche sur la vidéo |
| Démarrer ou arrêter le diaporama | S |
| Revenir à l’explorateur | Double-clic ou Échap |

Dans l’explorateur, épinglez un dossier avec **Ctrl+D**. Ouvrez **Réseau** pour trouver
les ordinateurs visibles ou saisissez un chemin avec **Ctrl+L**. Le mode Détails affiche
notamment les dates et les dimensions. Le glisser-déposer, le renommage par lot et la
recherche de doublons sont décrits dans le [guide](windows/README.txt).

Les favoris, chemins et miniatures peuvent rester sur le PC. Sur certains partages, les
suppressions sont définitives. Vérifiez la destination avant un transfert.

## Formats et éditeurs

Ouvrez **⚙ → Général → Formats pris en charge** pour voir les extensions reconnues sur votre PC.
Photovisio interroge les décodeurs d’images de Windows. La lecture dépend des codecs
installés et du contenu de chaque fichier.

| Type | Exemples selon la configuration |
| --- | --- |
| Images | JPEG, PNG, GIF animé, BMP, TIFF, ICO |
| Autres décodeurs Windows | WebP, HEIC, AVIF, JPEG XL, RAW (CR3, NEF, ARW, DNG…) |
| Vidéos avec le moteur pv1 | MP4, MOV, MKV, AVI, WebM, M2TS |

Dans **⚙ → Outils → Gérer les éditeurs**, ajoutez une application `.exe`, choisissez son nom,
son ordre et les médias concernés. Faites un clic droit sur une vignette, une ligne
ou le média en plein écran puis choisissez **Ouvrir avec**. L’éditeur reçoit
l’original. **Ctrl+R** recharge une photo après modification.

## Métadonnées et commandes ExifTool

La lecture de base est intégrée. Pour afficher les **Métadonnées complètes**
ou traiter un lot de photos et vidéos, installez [ExifTool](https://exiftool.org/)
séparément. Dans **⚙ → Outils → Commandes ExifTool**, vérifiez son emplacement et nommez
vos commandes. Sélectionnez les fichiers et ouvrez **Clic droit → EXIF**.
Vérifiez les arguments avant de confirmer. Testez les modifications sur des
copies, car Ctrl+Z ne permet pas de les annuler.

Les préférences se trouvent dans `%APPDATA%\Photovisio`. Le premier lancement
reprend les anciens INI sans écraser un profil existant.

## Compiler

Installez Visual Studio avec les outils de développement de bureau C++, le SDK Windows
et CMake. Les [instructions de compilation](BUILD.md) couvrent la compilation sans
téléchargement de DLL, la vidéo en option, les tests et l’export des sources.

## Auteurs et licence

Photovisio adapte [Glance 0.6.34](https://github.com/wards999/Glance/tree/v0.6.34)
© 2026 wards999, simon et contributeurs. Modifications Windows © 2026 Metathesus et
contributeurs, du 19 au 25 décembre 2026. L’explorateur, la navigation réseau, les
commandes multimédias et l’identité visuelle ont changé. Depuis la version 0.4.0,
les sources de Photovisio excluent le lecteur PDF et le module de mise à jour de Glance.

Vous pouvez utiliser, modifier et redistribuer Photovisio sous la
[GNU GPL version 3](LICENSE), sans garantie. Consultez les [crédits](AUTHORS.md)
et les [mentions des composants tiers](THIRD-PARTY-NOTICES.md).
