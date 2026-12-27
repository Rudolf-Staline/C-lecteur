# ONDE Studio

Lecteur de musique local pour Linux, écrit en C11 avec GTK 3 et GStreamer 1.0. Cette version de bureau reprend le mode Studio du prototype ONDE. Elle fonctionne sans navigateur et sans compte.

![Fenêtre native du lecteur ONDE Studio](preview.png)

## Compiler sur Ubuntu ou Debian

```sh
sudo apt update
sudo apt install git build-essential pkg-config libgtk-3-dev libgstreamer1.0-dev \
  gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-pulseaudio \
  gstreamer1.0-libav gstreamer1.0-plugins-bad adwaita-icon-theme
git clone https://github.com/Rudolf-Staline/C-lecteur.git
cd C-lecteur
make
make test
./onde-studio
```

Pour une machine utilisant ALSA directement, installer gstreamer1.0-alsa. Les formats lus dépendent des greffons GStreamer installés. Le test de lecture utilise un MP3 et une sortie simulée. Il ne nécessite ni écran ni carte son.

## Installer sur un système amd64

Depuis le dossier des sources, pour construire et installer le paquet local avec les dépendances du système, utiliser les commandes suivantes.

```sh
make deb
sudo apt install ./onde-studio_1.0.0_amd64.deb
onde-studio
```

Si le paquet a déjà été téléchargé, exécuter uniquement les deux dernières lignes dans son dossier. La commande `sudo apt remove onde-studio` retire l'application. Les fichiers musicaux restent à leur emplacement.

## Prise en main

- Choisir **Fichiers +** ou **Dossier +** pour importer de la musique. Les sous-dossiers sont parcourus en arrière-plan. Les liens symboliques et les entrées cachées sont ignorés lors du parcours. Chaque chemin absolu est ajouté une seule fois.
- Double-cliquer sur un titre pour le lire. Le cœur à côté du morceau l'ajoute aux favoris. Celui du panneau latéral filtre la liste.
- Dans **File d’attente**, sélectionner une piste puis utiliser les flèches pour la déplacer. Le bouton moins retire la piste de la file. Dans **Bibliothèque**, il demande confirmation avant de retirer la référence du catalogue. Il ne supprime jamais le fichier audio.
- Déplacer les huit curseurs de 31 Hz à 4 kHz pour enregistrer le profil **Personnel**. Les cinq autres profils sont Acoustique, Neutre, Basses profondes, Voix et Électro. La courbe est une illustration des réglages. Le moteur applique des filtres GStreamer et atténue le niveau selon le gain maximal.
- Pour ouvrir une piste depuis un terminal, utiliser `onde-studio "/chemin/mon morceau.mp3"`.

| Raccourci | Fonction |
|---|---|
| Espace | Lecture ou pause hors du champ de recherche |
| Ctrl + O | Choisir des fichiers |
| Ctrl + F | Rechercher dans la liste affichée |
| Ctrl + ← ou → | Précédent ou suivant |
| Ctrl + Q | Enregistrer puis fermer |

## Stockage local

La bibliothèque, la file, les favoris, le titre en pause, la position et les préférences sont enregistrés à la fermeture normale dans `~/.config/onde-studio/library.ini`. Les pochettes intégrées sont mises en cache dans `~/.cache/onde-studio/`. Les variables XDG correspondantes sont respectées. Les fichiers originaux ne sont ni déplacés ni envoyés. Les métadonnées sont enrichies à la première ouverture de chaque morceau. Les images cover.jpg, cover.png, folder.jpg et Folder.jpg sont aussi reconnues.

Au premier lancement, huit extraits de 16 secondes illustrent la lecture et les transitions. Ils sont issus d'une même composition instrumentale originale générée pour le prototype. Les pochettes sont des images de démonstration générées pour ONDE. Les noms de scène et titres sont fictifs.

## Développement

| Fichier | Responsabilité |
|---|---|
| src/main.c | Fenêtre GTK, événements, import, commandes, navigation et gestion du bus |
| src/audio.c | Pipeline playbin, filtres et volume |
| src/catalog.c | Catalogue, dédoublonnage et sauvegarde avec GKeyFile |
| assets/studio.css | Thème de l’application GTK |
| tests/test.c | Tests de persistance et de décodage avec recherche temporelle et fin de flux |
| packaging | Lanceur de bureau et métadonnées Debian |

Utiliser `make clean` pour effacer les produits de compilation. La variable ONDE_TEST_SILENT active une sortie simulée pour les tests graphiques. La laisser absente pour écouter la musique.

### Limites de la version 1.0

Une seule file de lecture. Les modes aléatoire et répétition s'appliquent à cette file. Ouvrir une seule instance à la fois pour éviter de remplacer une session plus récente. L'import repose sur les extensions, un fichier corrompu peut donc apparaître avant d'être signalé à la lecture. Les fichiers déplacés doivent être réimportés. La version actuelle vise le bureau Linux. Aucun client mobile, catalogue en ligne, lecteur vidéo ou agrégateur de podcasts n'est inclus.
