# Photovisio

Lire aussi `AGENTS.local.md` à la racine s’il existe, dès le début de la session.
Ce complément est privé. L’exclure des commits et des archives de sources.

## Développement

- Consulter [l’architecture](docs/ARCHITECTURE.md) et les [tests](docs/TESTS.md).
- Pour une règle de navigation ou de classement, vérifier les comportements Windows et Linux.
- Tester les écritures, transferts et commandes ExifTool sur des copies temporaires.
  Préserver les médias, les réglages et les applications par défaut de l’utilisateur.
- Conserver `dist/Photovisio` pour l’installation Windows locale. Utiliser
  `-TestsOnly` pour les vérifications et `-SideBySide` si l’exécutable est verrouillé.
- Employer le moteur pv2 vérifié et ses licences pour Windows. Les tests de dialogue
  nécessitent une session interactive. Réserver les essais réseau à un environnement prévu à cet effet.
- Garder les sorties de compilation, préférences et caches hors de Git. Avant une
  publication, vérifier les archives et leurs empreintes avec les instructions de [BUILD.md](BUILD.md).
