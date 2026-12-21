<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/branding/photovisio-dark.png">
  <img src="docs/branding/photovisio-light.png" width="424" alt="Photovisio">
</picture>

# Photovisio pour Windows x64

[English](README.en.md) · [Guide utilisateur](windows/README.txt) · [Compilation](BUILD.md) · [Versions](CHANGELOG.md)

Photovisio réunit un explorateur de dossiers et une visionneuse plein écran. Parcourez
vos photos et vidéos sur le PC ou sur un partage réseau, puis revenez au même dossier
sans perdre votre sélection. L’interface suit le thème de Windows et propose le français
et l’anglais.

**[Télécharger Photovisio 0.3.2 pour Windows x64](https://github.com/Metathesus/Photovisio/releases/download/v0.3.2/Photovisio-0.3.2-pv1-win64.zip)** · Préversion portable, 18,5 Mo

Décompressez le ZIP dans un dossier accessible en écriture et lancez `Photovisio.exe`.
Gardez `libmpv-2.dll` à côté de l’exécutable pour lire les vidéos. Le ZIP contient
déjà tout le nécessaire. La [page de la version](https://github.com/Metathesus/Photovisio/releases/tag/v0.3.2)
regroupe aussi les sources de Photovisio, celles du moteur vidéo et les empreintes SHA-256.

## Prise en main

| Action | Commande |
| --- | --- |
| Parcourir ses dossiers | Lancer Photovisio.exe sans argument |
| Afficher directement un média | Ouvrir le fichier avec Photovisio |
| Sélectionner dans la grille ou la liste | Un clic |
| Ouvrir la sélection | Double-clic ou Entrée |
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

## Compiler

Installez Visual Studio avec les outils de développement de bureau C++, le SDK Windows
et CMake. Les [instructions de compilation](BUILD.md) couvrent la compilation sans
téléchargement de DLL, la vidéo en option, les tests et l’export des sources.

## Auteurs et licence

Photovisio adapte [Glance 0.6.34](https://github.com/wards999/Glance/tree/v0.6.34)
© 2026 wards999, simon et contributeurs. Modifications Windows © 2026 Metathesus et
contributeurs, du 19 au 21 décembre 2026. L’explorateur, la navigation réseau, les
commandes multimédias et l’identité visuelle ont changé. La prise en charge PDF et
la mise à jour automatique de Glance sont désactivées.

Vous pouvez utiliser, modifier et redistribuer Photovisio sous la
[GNU GPL version 3](LICENSE), sans garantie. Consultez les [crédits](AUTHORS.md)
et les [mentions des composants tiers](THIRD-PARTY-NOTICES.md).
