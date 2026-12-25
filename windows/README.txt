Photovisio 0.7.1   •   Windows x64
Version modifiée de Glance 0.6.34 (wards999) sous licence GNU GPL v3.
Modified version of Glance 0.6.34 (wards999) under the GNU GPL v3.
https://github.com/wards999/Glance/tree/v0.6.34

Glance (C) 2026 wards999, simon and contributors
Photovisio (C) 2026 Metathesus and contributors
https://github.com/Metathesus/Photovisio

FRANÇAIS

Modifications Windows du 19 au 25 décembre 2026. Logiciel libre que vous
pouvez copier, modifier et redistribuer sous GNU GPL v3, sans garantie.
Voir LICENSE.txt, THIRD-PARTY-NOTICES.md, VIDEO-NOTICES.md et licences/.
Sources de Photovisio et du moteur vidéo pv1, scripts et empreintes SHA-256
https://github.com/Metathesus/Photovisio/releases

Décompressez l’archive dans un dossier de votre choix. Gardez
libmpv-2.dll à côté de Photovisio.exe pour lire les vidéos.

Lancez Photovisio.exe pour parcourir vos Images. La roue dentée permet de
choisir le dossier de démarrage ou de reprendre le dernier dossier consulté.
Elle propose également la langue, les doublons et l’affichage des noms.
Sur une petite fenêtre, ces commandes se trouvent dans le menu ⋯.
Le thème suit Windows. F9 masque ou affiche l’arborescence. Cliquez sur un
dossier du chemin pour y revenir ou sur l’espace libre pour modifier l’adresse.
Les boutons latéraux de la souris suivent l’historique dans l’explorateur
et changent de fichier en plein écran.

Ouvrez Réseau pour demander à Windows les ordinateurs visibles. F5 actualise.
Ouvrez un ordinateur pour voir ses partages. Les droits et la découverte
Windows peuvent limiter la liste. Ctrl+L accepte aussi \\serveur et
\\serveur\partage\dossier. Un chemin connu reste utilisable même si le serveur
ne publie pas ses partages. Les noms des ordinateurs utilisés sont mémorisés
dans Photovisio.ini. Les aperçus réseau privilégient les fichiers visibles.
Les dossiers distants restent sans mosaïque pour éviter les lectures inutiles.

Cliquez sur l’étoile à droite de l’adresse ou utilisez Ctrl+D pour ajouter
ou retirer le dossier courant des favoris. Le clic droit sur un dossier de
l’arborescence ou de la grille permet aussi de l’épingler. Retirer un favori
laisse les fichiers en place. Glissez un favori sur un autre pour changer
leur ordre. À gauche, un clic sur un dossier ou un favori y accède.

Dans « Écran de visionnage », le mode Automatique est activé par défaut.
Le plein écran suit la fenêtre de l’explorateur de Photovisio. À l’ouverture
d’un fichier depuis Windows, il suit le pointeur. Vous pouvez aussi choisir
l’écran principal ou un écran précis. Si ce dernier est débranché, le mode
automatique prend le relais. Ctrl+M ou le bouton à deux écrans passe à
l’écran suivant jusqu’au retour à l’explorateur.

À droite, un clic sélectionne un fichier ou un dossier. Un double-clic ou
Entrée ouvre le dossier ou affiche le média en plein écran. Double-clic
ou Échap pour revenir à l’explorateur. En plein écran, Espace passe au fichier suivant, Retour arrière
au précédent. La navigation s’arrête au dernier fichier. Cliquez sur une vidéo
pour mettre en pause ou reprendre. La fin de lecture ouvre le fichier suivant.
Amenez le pointeur au bord inférieur pour afficher la barre sur toute la
largeur. Son troisième bouton, un écran sur pied, ou la touche S lance ou
arrête le diaporama. Le bouton devient bleu en cours de diaporama.
Un clic droit sur ce bouton permet de régler la durée des photos.
La roue dentée propose aussi une durée de 1 à 300 secondes par photo.
Les vidéos se jouent jusqu’au bout.

Dans les paramètres, « Utiliser le dossier actuel au démarrage » enregistre
le dossier ouvert. L’option « Diaporama : continuer dans le dossier suivant »
parcourt les dossiers de même niveau par nom (Jour 2 avant Jour 10), ignore
les dossiers sans média du type choisi et s’arrête au dernier. Désactivée
par défaut, elle ne change pas la navigation manuelle.

En plein écran, clic droit → Édition → Ajuster l’image (E). Maintenez B
pour comparer sans corrections, à cadrage identique. F4 applique les réglages
aux photos suivantes, sauf si elles ont leurs propres réglages mémorisés.
Mémoriser pour cette photo enregistre les corrections par chemin dans
%APPDATA%\Photovisio\Parameters.ini. Les rotations et recadrages sont exclus.
Réinitialiser remet les curseurs à zéro. Rétablir l’image originale annule
aussi rotation et recadrage pour cet affichage. Oublier les réglages efface
la mémorisation. Dans Paramètres → Outils, gérez les réglages mémorisés.
Ctrl+S enregistre sous un nouveau nom, sans remplacer de fichier existant.
Ctrl+C copie l’image corrigée en pleine résolution. Envoyer vers transfère
le fichier lui-même, sans appliquer les corrections d’affichage.

Ouvrir une photo avec Photovisio depuis Windows lance le plein écran.
Dans la roue dentée, ouvrez « Applications par défaut ». Cochez les extensions,
enregistrez puis confirmez vos choix dans Windows. Décocher une extension
ne change pas l’application déjà choisie dans Windows.

Pour une photo, clic droit → EXIF → Métadonnées de base ou Alt+Entrée
affiche les informations intégrées, même sans ExifTool.
ExifTool est facultatif et s’installe séparément (https://exiftool.org/).
Dans « Commandes ExifTool », vérifiez l’emplacement d’exiftool.exe, nommez
chaque commande et indiquez ses arguments. Les fichiers sont ajoutés
automatiquement. Les deux exemples utilisent la date de prise de vue pour
renommer les fichiers ou le nom du fichier pour régler ses dates.
Avec ExifTool, sélectionnez une ou plusieurs photos ou vidéos et faites
un clic droit → EXIF → Métadonnées complètes. Les commandes personnalisées
s’exécutent après confirmation. Vérifiez le résultat affiché pour chaque lot.
Les modifications ne s’annulent pas avec Ctrl+Z. Utilisez des commandes de
confiance et testez-les sur des copies. Conservez les sauvegardes _original
quand ExifTool en crée. Un changement de nom seul ne crée pas de sauvegarde.

La roue dentée puis « Formats pris en charge » affiche les extensions des
décodeurs Windows et celles des vidéos si libmpv-2.dll est présente.
Dans « Gérer les éditeurs », ajoutez un programme .exe, choisissez son nom,
son ordre et son utilisation pour les photos, les vidéos ou les deux.
Enregistrez, puis faites un clic droit sur un seul média ou en plein écran
et choisissez « Ouvrir avec ». L’éditeur reçoit le fichier original.
Pour voir les modifications en plein écran, rechargez la photo avec Ctrl+R.

Les boutons Miniatures et Détails conservent la sélection. Ctrl+molette
change la taille des vignettes. Dans Détails, cliquez sur le nom d’une
colonne pour trier, puis à nouveau pour inverser l’ordre. Glissez le bord
pour régler la largeur. La vue, les largeurs et la fenêtre sont mémorisées.
La résolution est lue en arrière-plan. Le tri par résolution peut prendre
du temps sur un partage. Alt+Entrée affiche les données EXIF disponibles.

Tapez le début d’un nom pour sélectionner un élément. Ctrl+F recherche
dans le dossier courant. Le filtre propose photos, vidéos ou tous les
fichiers. Ouvrir un autre type le sélectionne dans l’Explorateur Windows.
La commande Rechercher les doublons, dans les paramètres, compare les
fichiers de la liste filtrée octet par octet, sans
parcourir les sous-dossiers ni rien effacer. Échap interrompt l’analyse,
ferme les résultats ou efface la recherche. Hors de ces modes, Échap
ferme l’explorateur. F5 actualise si le serveur ne signale pas les changements.

Ctrl+clic, Maj+clic et le rectangle de sélection permettent de grouper les
éléments. Cliquez dans le vide pour tout désélectionner. Ctrl+Maj+N crée
un dossier. F2 renomme la sélection. Pour plusieurs fichiers, vérifiez
l’aperçu des noms numérotés avant de valider. Les extensions sont conservées.
Ctrl+C/X/V copie, coupe ou colle. Déposez sur un dossier ou un favori.
Dans l’arborescence, ces raccourcis et F2 ciblent le dossier sélectionné.
Ctrl+Maj+N y crée un sous-dossier. Suppr utilise la corbeille si disponible.
Maj+Suppr supprime définitivement après confirmation.
Glissez vers l’Explorateur Windows avec le bouton droit pour choisir l’action.
Le menu « Envoyer vers » copie ou déplace les médias vers un favori, un
dossier récent ou un dossier au choix. Ctrl+virgule ouvre les paramètres.
La rubrique Outils permet d’effacer les destinations récentes.
En général, Windows déplace sur le même volume et copie entre volumes.
Maintenez Ctrl pour copier ou Maj pour déplacer. Échap annule le geste.

Ctrl+Z tente d’annuler la dernière opération identifiable, notamment un
renommage, une création de dossier vide ou un transfert local. Certains
transferts et suppressions dépendent de l’historique partagé de Windows.
Vérifiez les confirmations. Sans corbeille, notamment sur certains partages,
une suppression peut être définitive.

Les fichiers INI sont stockés dans %APPDATA%\Photovisio. Au premier lancement,
Photovisio reprend les anciens Photovisio.ini et Parameters.ini à côté de
l’exécutable si les fichiers correspondants sont absents du profil. Les
originaux sont conservés. Les commandes sont dans ExifTool.ini. Les caches
sont dans %LOCALAPPDATA%\Photovisio, y compris les aperçus réseau.

ENGLISH

Windows changes made on 19–25 December 2026. You may copy, modify and
redistribute this software under the GNU GPL v3, without warranty.
See LICENSE.txt, THIRD-PARTY-NOTICES.md, VIDEO-NOTICES.md and licences/.
Photovisio and pv1 video engine sources, build scripts and SHA-256 checksums
https://github.com/Metathesus/Photovisio/releases

Extract the archive and keep libmpv-2.dll next to Photovisio.exe.
Launch without a file for the browser. The gear menu chooses the startup
folder, language, file names and Windows default apps. Windows controls the
theme. Ctrl+L accepts a UNC path. Toggle favorites with the star or Ctrl+D.
Right-click folders to pin or unpin them. Unpinning keeps your files intact.
The gear menu lets you set the slideshow interval from 1 to 300 seconds per
photo. Under Default apps, select the extensions to register. Confirm your
choices in Windows Settings. Unchecking a type leaves existing defaults intact.

For a single photo, right-click → EXIF → Basic metadata or press Alt+Enter.
This works even without ExifTool.
ExifTool is optional and installed separately (https://exiftool.org/).
Open ExifTool commands to select exiftool.exe and save named arguments.
Photovisio adds the selected files automatically. The two examples rename
files by capture date or update dates from file names. With ExifTool, select
photos or videos and right-click → EXIF → Full metadata. Custom commands
require confirmation. Review the results for each batch. Use trusted commands,
test on copies and keep any _original backups. Renaming alone creates no
backup. Ctrl+Z cannot undo ExifTool changes.

Use the gear menu and Supported formats to list Windows image extensions
and video extensions when libmpv-2.dll is present. In Manage editors, add
an .exe, set its menu name and order, and choose photos, videos or both.
Save, then right-click a single media file or the full-screen view and
select Open with. The editor receives the original file. Press Ctrl+R
in the viewer to reload a photo after editing.

F9 toggles the navigation pane. Click a folder in the address bar to go
there. Click empty address space or press Ctrl+L to edit the path. Mouse
side buttons navigate browser history or switch files in full screen.
Settings (⋯ in narrow windows) can reopen the last folder at startup.

Open Network to discover computers through Windows. F5 refreshes the list.
Open a computer to see shared folders. Ctrl+L also accepts \\server and
\\server\share\folder if discovery or share listing is restricted. Photovisio.ini
remembers computers you use. Network previews prioritize visible files
and skip folder mosaics to limit reads.

Viewing display defaults to Automatic. Full screen follows the Photovisio
browser window or, when opening a file from Windows, the mouse pointer.
You can select the primary display or a specific display. Automatic takes
over if that display is disconnected. Ctrl+M or the two-monitor button
switches to the next display until you return to the browser.

Drag favorites to reorder them. Click a folder on the left to navigate.
On the right, click to select a file or folder. Double-click or press Enter
to open a folder or view media full screen. Opening media from Windows also
starts full screen. Double-click or Escape returns to the browser. Space advances,
Backspace goes back. Click video to pause or resume. Playback advances at the
end of a video and stops at the last file. S toggles slideshow. Right-click
for timing and other commands. Ctrl+wheel changes thumbnail size.

Move the pointer to the bottom edge to reveal the full-width toolbar.
The third button, a projection screen, turns blue during a slideshow.
Enable “Slideshow: continue in the next folder” in Settings to visit sibling
folders in natural name order, skipping folders without matching media.
The slideshow stops at the last folder. Manual navigation is unchanged.
Right-click this button to choose the photo interval. Videos play to the end.
Right-click → Edit → Adjust image (E). Hold B to compare without corrections
at the same framing. F4 carries adjustments to subsequent photos unless they
have saved adjustments. Save for this photo stores corrections by path in
%APPDATA%\Photovisio\Parameters.ini, excluding crops and rotations.
Reset clears sliders. Restore original image also undoes crops and rotations
for this view. Forget removes the saved entry. Manage entries in Settings →
Tools. Ctrl+S saves to a new file only. Ctrl+C copies the adjusted image at
full resolution. Send to transfers the file without applying display edits.

Switch between Thumbnails and Details without losing the selection. Click
column headings to sort or reverse the order. Drag column borders to resize.
Window placement, column widths and view mode are saved. Dimensions load in
the background. Sorting by resolution can take time on network shares.
Alt+Enter shows available photo EXIF data.

Type the start of a name to select an item. Ctrl+F searches this folder.
Filter by media type or show all files. Opening a non-media file reveals it
in File Explorer. Find duplicates in Settings compares files byte for byte,
without scanning subfolders or deleting anything. Escape cancels the scan,
closes results, clears search or exits the browser. F5 refreshes manually.

Ctrl/Shift+click or drag a selection rectangle to select several items.
In the folder tree, F2 and Ctrl+C/X/V target the selected folder.
Ctrl+Shift+N creates a subfolder. Delete uses the Recycle Bin if available.
Shift+Delete permanently deletes after confirmation. Right-drag into File
Explorer to choose an action. Send to copies or moves media to a favorite,
a recent destination or another folder. Ctrl+comma opens Settings.
Clear recent destinations under Tools.

Click empty space to deselect. Ctrl+Shift+N creates a folder. F2 renames
one item or previews numbered names for multiple files, keeping extensions.
Ctrl+C/X/V copies, cuts or pastes. Drop on a folder or favorite. Windows
usually moves within a volume and copies across volumes. Hold Ctrl to copy
or Shift to move. Escape cancels dragging. Ctrl+Z attempts to undo the last
recognized operation. Some transfers and deletions depend on Windows shared
undo history. Check prompts carefully, especially on shares without a recycle bin.

Preferences and ExifTool.ini are stored in %APPDATA%\Photovisio. Legacy
Photovisio.ini and Parameters.ini beside the executable are copied once if
missing in the user profile. Originals are preserved. Cached previews,
including network images, are stored in %LOCALAPPDATA%\Photovisio.
