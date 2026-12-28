# Photovisio Linux 0.8.0

Préversion en français pour Ubuntu amd64, basé sur Qt 6 Widgets et libmpv.
Le rendu vidéo utilise OpenGL dans la fenêtre de visionnage, sous Wayland ou X11.

## Installation et mise à jour

Depuis le dossier du paquet, exécuter `sudo apt install ./Photovisio-Linux-0.8.0-amd64.deb`.
Lancer Photovisio depuis le menu ou avec `photovisio [fichier-ou-dossier]`.

Le paquet 0.8.0 cible Ubuntu 26.04 amd64. APT installe notamment FUSE 3,
Python 3 et rclone avec le module SMB (version 1.60 minimum).

## Réseau

Dans **Paramètres → Réseau**, choisir **Ajouter un point de montage…**.
Indiquer par exemple `//192.168.1.20/Photos/Vacances` ou
`//PC-Salon/Images`, le nom d’utilisateur (éventuellement DOMAINE\\nom)
et le mot de passe. La même fenêtre s’ouvre depuis **Réseau ＋**.
Le montage est en lecture seule par défaut. Décocher cette case pour demander
l’écriture si le partage l’autorise. Le montage n’utilise pas de cache disque
VFS. Les écritures avec accès aléatoire peuvent être limitées.

Le point de montage est un dossier temporaire sous `/mnt/photovisio/`.
Un clic dans la rubrique **Réseau** ouvre un partage connecté (●) ou propose
de se reconnecter à une entrée précédente (○). Photovisio mémorise uniquement
le chemin distant et l’utilisateur. Le mot de passe est transmis par un tube
au processus de montage et la configuration de connexion reste en mémoire.
Aucune entrée fstab, aucun mot de passe dans le fichier INI.

Dans les paramètres, sélectionner une ou plusieurs entrées avec Ctrl ou Maj
puis **Oublier la sélection**, ou utiliser **Tout oublier**. Cette action
n’efface aucun fichier du serveur. Un partage oublié mais encore connecté
reste visible jusqu’à sa déconnexion. Les actions réseau sont immédiates.
Déconnecter depuis les paramètres de l’explorateur ou quitter Photovisio.
Un montage temporaire ne peut servir de dossier de démarrage ni de favori.

## Exploration

L’explorateur démarre dans le dossier personnel. Déplier **Racine /** sous
l’arborescence pour parcourir le reste du système avec les droits de la session.
F9 masque ou réaffiche le volet de gauche. Ctrl+L sélectionne l’adresse.
Alt+← et Alt+→ suivent l’historique, F5 recharge le dossier. La roue dentée
(Ctrl+,) propose dans Démarrage le dossier actuel, un dossier à choisir
ou le dernier dossier permanent consulté. Accueil revient au dossier personnel.
Les partages SMB déjà montés dans ce dossier s’ouvrent comme les autres dossiers.
Les liens symboliques sont masqués dans l’arborescence et la grille.
Le bouton Accueil revient à la racine du dossier personnel.

L’étoile près de l’adresse (Ctrl+D) ajoute ou retire le dossier courant des favoris.
Un clic sur un favori ouvre le dossier. Le clic droit permet de le retirer même
si le montage est déconnecté. La liste est enregistrée par défaut dans
`~/.config/Photovisio/Photovisio.ini`.

**Détails** et **Miniatures** partagent le tri et la sélection. En vue Détails,
cliquer sur un titre pour trier, puis à nouveau pour inverser le sens.
La date de création reste vide ou affiche un tiret si le système de fichiers
ne la fournit pas. Les dimensions des photos sont lues en arrière-plan.
Un tri par résolution lit les en-têtes de toutes les photos filtrées.
Ctrl+molette redimensionne les vignettes.

Le filtre conserve les dossiers et propose les photos et vidéos ensemble,
les photos seules, les vidéos seules ou tous les fichiers. Ctrl+F recherche
dans les noms du dossier courant. Échap efface la recherche. Les fichiers
hors visionneuse sont ignorés en plein écran. Pour y accéder, utiliser le
menu contextuel « Ouvrir le dossier dans Fichiers ».

## Fichiers et corrections

F2 renomme un dossier sélectionné. Ctrl+Maj+N crée un sous-dossier.
Ctrl+C, Ctrl+X et Ctrl+V copient, coupent et collent. Suppr demande une mise
à la corbeille. Maj+Suppr est réservé aux fichiers et dossiers vides, après confirmation.
Le glisser vers le gestionnaire de fichiers suit les conventions du bureau Linux.
Le menu **Envoyer vers** copie ou déplace les originaux vers les favoris,
les destinations récentes ou un autre dossier, sans écraser un fichier existant.

En plein écran, **Édition** regroupe rotation, recadrage, correction automatique
(F5) et ajustements (E). Maintenir B masque les corrections sans changer le cadrage.
F4 applique les réglages aux photos suivantes sauf si elles ont leurs propres
réglages. Ctrl+C copie l’image corrigée en pleine résolution. Ctrl+S crée un
nouveau fichier. « Modifier la date du fichier » agit sur l’original.

Les réglages par photo sont associés au chemin dans `~/.config/Photovisio/Parameters.ini`.
Les rotations et recadrages sont temporaires. Les montages SMB temporaires
sont exclus de la mémorisation. **Paramètres → Outils** gère les réglages
mémorisés, les éditeurs et les destinations récentes. Le nettoyage des références
absentes se limite à certains systèmes de fichiers locaux sous le dossier personnel.
Les miniatures restent en mémoire. Le cache des shaders vidéo utilise
`$XDG_CACHE_HOME/Photovisio/mpv-cache`, par défaut `~/.cache/Photovisio/mpv-cache`.

## Visionnage

Un clic sélectionne dans la grille. Double-clic ou Entrée ouvre le média ou le dossier.
En plein écran, la molette vers le bas, Espace ou → avance. La molette vers le haut,
← ou Retour arrière recule. Un clic sur la vidéo active ou désactive la pause,
ou relance la vidéo terminée. Échap ou double-clic revient à la grille.

Amener la souris au bord inférieur pour afficher la barre de commandes.
Les boutons de navigation et de diaporama occupent la même position pour les
photos et les vidéos. La rotation (R) ne modifie pas le fichier. Ctrl+R
recharge le média. Ctrl+M demande l’écran suivant si plusieurs sont présents.
Le gestionnaire de fenêtres peut décider du placement sous Wayland.

**S** lance ou arrête le diaporama dans l’explorateur ou en plein écran.
Le troisième bouton de la barre devient bleu. Clic droit sur ce bouton ou
roue dentée pour régler la durée de 1 à 300 secondes (4 secondes par défaut).
Les vidéos se jouent en entier. Dans **Paramètres → Diaporama**, activer
« Passer automatiquement au dossier suivant » pour parcourir les dossiers
voisins par nom (Jour 2 avant Jour 10), sans descendre dans les sous-dossiers.
Le filtre photo/vidéo reste actif. La recherche par nom est réinitialisée.
Les dossiers sans média correspondant sont ignorés. Arrêt au dernier dossier.
Cette option est désactivée par défaut.
Hors diaporama, l’avance automatique après une vidéo est facultative.

## EXIF et ExifTool

APT installe `libimage-exiftool-perl` avec Photovisio. Clic droit sur un média
pour ouvrir EXIF ou Alt+Entrée pour les informations de base. Le menu
Métadonnées complètes lit les fichiers sélectionnés. Dans les paramètres,
ouvrir Outils → Commandes ExifTool et saisir un nom et les arguments sans écrire
le programme ni les chemins. Les exemples sont facultatifs. Sous Linux,
l’exemple de réglage des dates ne tente pas de changer la date de création
du système de fichiers.

Dans l’explorateur, sélectionner avec Ctrl ou Maj puis choisir la commande
dans EXIF. Vérifier les fichiers et les arguments avant de confirmer.
Les arguments sont transmis directement à ExifTool, sans shell. N’utiliser
que des commandes de confiance. Certaines modifient les originaux et ne
créent pas de sauvegarde. Tester sur des copies avant tout traitement en lot.

Les formats photo dépendent des modules Qt installés. Les vidéos ont une icône de lecture.

## Décodage et statistiques

Dans **Paramètres → Vidéo**, choisir le mode pour la prochaine
ouverture. Le choix et l’option **Rendu léger** sont conservés dans le fichier
INI avec les favoris.

- **Automatique** (par défaut) laisse mpv choisir le décodeur.
- **VA-API** demande le décodage matériel avec transfert direct des images vers le rendu.
- **VA-API Copy** utilise le décodage matériel avec copie en mémoire système.
  Ce mode peut aider si le transfert direct échoue. Il consomme plus de bande passante mémoire.
- **Logiciel** désactive le décodage matériel pour comparer les performances.

Le rendu léger, activé par défaut, privilégie la mise à l’échelle bilinéaire
et désactive plusieurs effets de traitement. Le désactiver pour revenir aux
réglages de rendu de mpv. Le rendu OpenGL est indépendant du décodage.

**F2** affiche ou masque les statistiques de la vidéo en plein écran.
La ligne « Décodage actif » vient de la propriété hwdec-current de libmpv.
Si elle indique « Logiciel » malgré une demande de VA-API, la vidéo est
décodée par le processeur. Les compteurs de pertes au décodage et à l’affichage
sont distincts. Un tiret indique une valeur indisponible. Si le débit vidéo
instantané manque, le panneau précise quand il affiche la valeur de la piste
ou le débit moyen du fichier entier (audio compris). Pour isoler
l’effet du réseau, comparer le même passage depuis le partage et une copie locale.

## Compilation sous Ubuntu depuis la racine des sources

```sh
sudo apt install g++ make cmake python3 qt6-base-dev libqt6opengl6-dev libgl-dev qt6-qpa-plugins libimage-exiftool-perl libmpv-dev
bash linux/package.sh
ctest --test-dir build/linux --output-on-failure --no-tests=error
(cd dist && sha256sum -c Photovisio-Linux-0.8.0-amd64.sha256)
```

Le paquet, les sources et leurs empreintes sont produits dans `dist/`.
Dans le dépôt et l’archive source, CMake peut utiliser les en-têtes de `Sources/CMpv/include`
si ceux du système sont absents. Cela évite d’extraire des liens symboliques Linux
dans un dossier partagé avec Windows. La lecture vidéo utilise la bibliothèque système
libmpv1 ou libmpv2.

## Test graphique ciblé

Dans un dossier personnel temporaire réservé au test, préparer Album/01.jpg,
Album/02.mov, Album/03.mp4 (H.264) et Album/04.mp4 (H.265). Utiliser des
vidéos d’une seconde avec une image finale non noire.

```sh
cmake -S linux -B build/linux-test -DCMAKE_CXX_FLAGS=-DPV_SMOKE
cmake --build build/linux-test -j2
test_home="$(realpath build/linux-home)"
HOME="$test_home" PV_TEST_HOME="$test_home" build/linux-test/photovisio "$test_home/Album"
```

Avec PV_FEATURES=1 et ExifTool installé, le test complémentaire vérifie une
écriture sur une copie temporaire de 01.jpg et la transition du diaporama.
Le dossier de test doit être réservé à cet usage et contenir les quatre médias
indiqués. Les captures de contrôle sont enregistrées dans ce dossier personnel temporaire.

Le test vérifie les quatre modes et le panneau F2. Pour le test 4K, remplacer
02.mov dans le dossier de test par un MOV H.264 de 3840 × 2160 d’environ
deux secondes et lancer la même commande avec PV_TEST_4K=1.
