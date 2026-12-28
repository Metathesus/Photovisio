# 001 · Interfaces Win32 et Qt

Windows utilise Win32, les objets COM du Shell et les codecs WIC. Cela permet
de déléguer au système les opérations de glisser-déposer et la gestion des
associations. Linux s’appuie sur Qt 6 pour les vues, le décodage photo et les
événements du bureau. Les partages temporaires passent par rclone et FUSE.

Les listes de formats disponibles et les opérations du bureau peuvent donc
différer. Lorsqu’une règle doit être identique, partir d’un exemple commun
et le tester sur chaque plateforme. Pour un diaporama, vérifier par exemple
que Jour 2 précède Jour 10 et que les dossiers vides sont ignorés.

Le dossier `common/` regroupe ces règles indépendantes des objets Qt, des
chemins Win32 et des bibliothèques de décodage. Chaque plateforme conserve
son lecteur de fichiers et ses contrôles d’accès.
