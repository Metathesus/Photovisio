Photovisio 0.3.3   •   Windows x64   •   21 décembre 2026
Version modifiée de Glance 0.6.34 (wards999) sous licence GNU GPL v3.
Modified version of Glance 0.6.34 (wards999) under the GNU GPL v3.
https://github.com/wards999/Glance/tree/v0.6.34

Glance (C) 2026 wards999, simon and contributors
Photovisio (C) 2026 Metathesus and contributors
https://github.com/Metathesus/Photovisio

FRANÇAIS

Modifications Windows du 19 au 21 décembre 2026. Logiciel libre que vous
pouvez copier, modifier et redistribuer sous GNU GPL v3, sans garantie.
Voir LICENSE.txt, THIRD-PARTY-NOTICES.md, VIDEO-NOTICES.md et licences/.
Sources de Photovisio et du moteur vidéo pv1, scripts et empreintes SHA-256
https://github.com/Metathesus/Photovisio/releases/tag/v0.3.3

Décompressez l’archive dans un dossier accessible en écriture. Gardez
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

À droite, un clic sélectionne un fichier ou un dossier. Un double-clic ou
Entrée ouvre le dossier ou affiche le média en plein écran. Double-clic
ou Échap pour revenir à l’explorateur. En plein écran, Espace passe au fichier suivant, Retour arrière
au précédent. La navigation s’arrête au dernier fichier. Cliquez sur une vidéo
pour mettre en pause ou reprendre. La fin de lecture ouvre le fichier suivant.
Amenez le pointeur au bord inférieur pour afficher la barre sur toute la
largeur. Son troisième bouton, un écran sur pied, ou la touche S lance ou
arrête le diaporama. Le bouton devient bleu en cours de diaporama.
Un clic droit sur ce bouton permet de régler la durée des photos.
Les vidéos se jouent jusqu’au bout.

E ouvre les réglages de l’affichage. Réinitialiser restaure les valeurs
neutres. Les réglages mémorisés restent séparés de la photo. Ctrl+S
exporte une copie sous un nouveau nom. Aucun fichier existant ne peut
être remplacé par cet export.

Ouvrir une photo avec Photovisio depuis Windows lance le plein écran.
Choisissez les extensions souhaitées via la roue dentée puis Applications
par défaut. Aucune association n’est imposée.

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
En général, Windows déplace sur le même volume et copie entre volumes.
Maintenez Ctrl pour copier ou Maj pour déplacer. Échap annule le geste.

Ctrl+Z tente d’annuler la dernière opération identifiable, notamment un
renommage, une création de dossier vide ou un transfert local. Certains
transferts et suppressions dépendent de l’historique partagé de Windows.
Vérifiez les confirmations. Sans corbeille, notamment sur certains partages,
une suppression peut être définitive.

Les préférences (Photovisio.ini), les favoris, les réglages d’images et les
caches restent près de l’application si son dossier est accessible en écriture.
Sinon le repli est %APPDATA%\Photovisio. Les miniatures, y compris celles de
fichiers réseau, peuvent persister dans Cache. Fermez l’application avant de
vider ce dossier. Ne partagez pas le dossier contenant vos données locales.

ENGLISH

Windows changes made on 19–21 December 2026. You may copy, modify and
redistribute this software under the GNU GPL v3, without warranty.
See LICENSE.txt, THIRD-PARTY-NOTICES.md, VIDEO-NOTICES.md and licences/.
Photovisio and pv1 video engine sources, build scripts and SHA-256 checksums
https://github.com/Metathesus/Photovisio/releases/tag/v0.3.3

Extract into a writable folder and keep libmpv-2.dll next to Photovisio.exe.
Launch without a file for the browser. The gear menu chooses the startup
folder, language, file names and Windows default apps. Windows controls the
theme. Ctrl+L accepts a UNC path. Toggle favorites with the star or Ctrl+D.
Right-click folders to pin or unpin them. Unpinning keeps your files intact.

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

Drag favorites to reorder them. Click a folder on the left to navigate.
On the right, click to select a file or folder. Double-click or press Enter
to open a folder or view media full screen. Opening media from Windows also
starts full screen. Double-click or Escape returns to the browser. Space advances,
Backspace goes back. Click video to pause or resume. Playback advances at the
end of a video and stops at the last file. S toggles slideshow. Right-click
for timing and other commands. Ctrl+wheel changes thumbnail size.

Move the pointer to the bottom edge to reveal the full-width toolbar.
The third button, a projection screen, turns blue during a slideshow.
Right-click this button to choose the photo interval. Videos play to the end.
E opens display adjustments. Reset restores neutral values. Saved adjustments
stay separate from the image. Ctrl+S exports a new copy. Existing files are
protected against replacement by this command.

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
Click empty space to deselect. Ctrl+Shift+N creates a folder. F2 renames
one item or previews numbered names for multiple files, keeping extensions.
Ctrl+C/X/V copies, cuts or pastes. Drop on a folder or favorite. Windows
usually moves within a volume and copies across volumes. Hold Ctrl to copy
or Shift to move. Escape cancels dragging. Ctrl+Z attempts to undo the last
recognized operation. Some transfers and deletions depend on Windows shared
undo history. Check prompts carefully, especially on shares without a recycle bin.

Preferences and cached previews, including network images, stay beside the
application or in %APPDATA%\Photovisio if necessary. Close the app before
clearing Cache. Do not share the folder containing your local data.
