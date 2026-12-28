# Photovisio 0.8.0 · Paquets du 28 décembre 2026

## Préversion Linux 0.8.0

Le [paquet pour Ubuntu amd64](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-Linux-0.8.0-amd64.deb)
est accompagné des [sources Linux et du script de construction](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-Linux-0.8.0-source.tar.gz).
Les bibliothèques et outils système sont installés séparément par APT.

## Préversion Windows 0.8.0 pv2

La [préversion](https://github.com/Metathesus/Photovisio/releases/tag/v0.8.0) accompagne
le [code de Photovisio](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-0.8.0-source.zip)
d’une [archive des sources du moteur vidéo](https://github.com/Metathesus/Photovisio/releases/download/v0.8.0/Photovisio-pv2-dependencies-source.zip).
Le moteur pv2 reprend les 19 archives amont de pv1. Le paquet contient aussi leurs empreintes,
les licences et les scripts de compilation avec les options d’optimisation de pv2.
Le ZIP Windows inclut les notices dans `VIDEO-NOTICES.md` et `licences/`.
La DLL pv2 a pour SHA-256 `371d5aa7aac9b2e13df623f8e30c1cd1ed42f3dd62992b2cea4299fb04623c78`.
Le contrôle des conditions du runtime statique MSVC de l’exécutable reste ouvert.

**English summary.** The pv2 release provides the application and video engine sources
separately. The binary package includes the video notices. The historical Glance
library discussed below has been replaced by pv2 in all standard builds. The review of
the executable’s statically linked MSVC runtime remains open.

## Périmètre et preuves

| Élément | Vérifications |
| --- | --- |
| [Glance 0.6.34](https://github.com/wards999/Glance/tree/961362e7ff8cc0713328b3a4eeb6c0001af17ad2) | Licence GNU GPL v3 conservée intégralement dans [LICENSE](../LICENSE). Auteurs, historique et mentions d’origine conservés. |
| Photovisio | Adaptation Windows du 19 au 28 décembre 2026 sous la même GPL v3. Modifications décrites dans les deux README et [CHANGELOG](../CHANGELOG.md). Accès aux mentions, licence et absence de garantie dans les deux menus « À propos ». |
| En-têtes mpv | Les trois fichiers de [l’API](../Sources/CMpv/include/mpv/) conservent leurs notices ISC de 2017 et 2018. Comparaison avec le paquet de développement sans différence de contenu hors fins de ligne. Notices reproduites dans [THIRD-PARTY-NOTICES.md](../THIRD-PARTY-NOTICES.md). |
| Visuels | Origine et conditions dans [AUTHORS.md](../AUTHORS.md). PNG source et script de génération ICO inclus. Les anciens visuels de Glance restent disponibles dans l’historique Git. |
| PDFium et bibliothèques macOS | Les mentions d’origine sont conservées à titre historique. Le code PDF et le projet macOS ont été retirés en 0.4.0. Aucune de ces bibliothèques n’est empaquetée dans son ZIP local. |
| Windows | Compilation locale avec [Visual Studio Community 2026](https://visualstudio.microsoft.com/license-terms/vs2026-ga-community/), SDK Windows et runtime MSVC statique en Release. Aucun installateur de SDK ou de compilateur fourni. Vérifier les conditions de redistribution du runtime lié et la [liste Microsoft](https://learn.microsoft.com/en-us/visualstudio/releases/2026/redistribution) avant diffusion de l’exécutable. |
| Tests | FFmpeg en ligne de commande sert à produire localement des médias synthétiques. Cet outil et les médias ne sont pas inclus dans le dépôt. |
| ExifTool | Programme externe facultatif installé séparément. Ni son exécutable ni ses bibliothèques ne sont inclus dans le ZIP de Photovisio. |

## Historique de la DLL Glance des anciens paquets locaux

Avant la version 0.3.3, portable.ps1 vérifiait la provenance et l’intégrité
des fichiers. La comparaison directe avec le paquet de développement confirme que
les deux DLL sont identiques. Les empreintes SHA-256 constatées sont les suivantes.

| Fichier | SHA-256 |
| --- | --- |
| [Glance-win-v0.6.34.zip](https://github.com/wards999/Glance/releases/tag/v0.6.34) | `b5e31dcea906f773a2b1c7f619461c6785ca10e2a6a35f0c06b23c592d394683` |
| [mpv-dev-x86_64-20261021-git-e471496c56.7z](https://github.com/shinchiro/mpv-winbuild-cmake/releases/tag/20261021) | `efc719eff3dc5954b4a5efc800632808bcec01cc9034940dd14e5eb7fe9ea633` |
| libmpv-2.dll | `04e4d27dc385dc18ddd93fbe69c75e635b864f3c6ec53a9122df54c2f7842f4a` |

- [Scripts du job x86-64](https://github.com/shinchiro/mpv-winbuild-cmake/tree/1f8d2e76255abc48f0456d9be99b4cab9c6566e6) et [journal de compilation](https://github.com/shinchiro/mpv-winbuild-cmake/actions/runs/39518569492/job/118956586015).
- [mpv](https://github.com/mpv-player/mpv/tree/e471496c56f0f49c133bd88b50aed62b845f1909) et [conditions selon la configuration](https://github.com/mpv-player/mpv/blob/e471496c56f0f49c133bd88b50aed62b845f1909/Copyright).
- [FFmpeg](https://github.com/FFmpeg/FFmpeg/tree/9a861e9687d30e657d59521817cad18405995983). La révision courte apparaît dans la DLL et le journal. Le [script FFmpeg](https://github.com/shinchiro/mpv-winbuild-cmake/blob/1f8d2e76255abc48f0456d9be99b4cab9c6566e6/packages/ffmpeg.cmake) active `--enable-gpl` et `--enable-version3`. Voir les [précisions de FFmpeg](https://ffmpeg.org/legal.html).

Le paquet de développement contient la DLL, une bibliothèque d’importation et quatre
en-têtes. Les publications et le journal examinés ne suffisent pas à reconstituer
avec certitude toutes les dépendances intégrées et leurs notices. Les références
ci-dessus documentent l’origine de la DLL. Elles ne constituent pas une offre complète
de sources pour un paquet vidéo.

## Contrôles avant diffusion

Les [articles 1 et 4 à 6 de la GPL v3](https://opensource.org/license/gpl-3.0)
distinguent diffusion des sources modifiées et diffusion de code objet. Pour un
téléchargement selon l’article 6 d, prévoir un accès équivalent et sans frais
supplémentaires aux sources correspondantes, avec des indications claires depuis
la page des binaires. Maintenir cet accès aussi longtemps que requis.

1. **Sources seules** — vérifier la version finale avec `scripts/check-source.ps1`,
   relire les changements, les droits sur les visuels et les données de l’historique.
   Contrôler que les scripts et ressources nécessaires à la compilation sont présents.
2. **Avant tout binaire** — examiner le périmètre des sources correspondantes,
   y compris les bibliothèques partagées spécifiquement requises et les conditions
   de redistribution du runtime. Vérifier les fichiers réellement présents dans le ZIP.
3. **Pour le paquet vidéo** — obtenir les révisions, sources, correctifs, scripts,
   options de compilation et notices complètes des dépendances de la DLL, ou reconstruire
   le moteur depuis un ensemble de sources figées et auditées. Examiner leur compatibilité,
   les éventuels composants non redistribuables et les obligations liées aux codecs.
4. **Livraison** — compiler à partir du code archivé dans un environnement propre,
   tester, joindre les notices à jour et les sources correspondantes, puis vérifier
   les liens et les SHA-256 depuis la page de téléchargement. Les archives de sources
   Photovisio seules ne couvrent pas la DLL.
