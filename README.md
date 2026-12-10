# TP_ProgSys

## Environnement de développement et configuration mise en place ordinateur SACHAU:

### 1. Environnement système et réseau (VM Linux)
* **Système cible :** Machine virtuelle Linux (`StudentLab` sous VirtualBox) fournissant l'environnement POSIX nécessaire à la compilation (`gcc -Wall -Wextra`) et à l'utilisation des appels système Unix (`fork`, `execvp`, `wait4`, `clock_gettime`, etc.).
* **Accès SSH local :** Activation du service OpenSSH dans la VM (`systemctl enable --now ssh`) et configuration d'une règle de redirection de ports (*Port Forwarding*) dans VirtualBox en mode NAT :
  * **Protocole :** `TCP`
  * **Hôte (Windows) :** `127.0.0.1`, port `2222`
  * **Invité (VM Linux) :** port `22`

### 2. Éditeur de code (VS Code)
* **Édition distante :** Utilisation de **Visual Studio Code** sous Windows avec l'extension **SSH FS**, permettant de monter directement le répertoire `/home/ensea` de la VM dans l'explorateur de fichiers et de synchroniser chaque sauvegarde.
* **Compilation et exécution :** Utilisation du terminal intégré de VS Code connecté en SSH à la VM (`ssh -p 2222 ensea@127.0.0.1`) pour compiler et tester le micro-shell `enseash`.

### 3. Gestion de version et collaboration (Git & GitHub)
* **Dépôt GitHub :** Dépôt public [`TP_ProgSys`](https://github.com/sudest114/TP_ProgSys) initialisé avec un fichier `README.md` et un `.gitignore` adapté au langage C, partagé en collaboration avec le binôme.
* **Authentification SSH :** Génération d'une paire de clés Ed25519 dans la VM (`ssh-keygen -t ed25519`), ajout à l'agent SSH (`ssh-agent`) et enregistrement de la clé publique sur GitHub pour cloner et synchroniser le dépôt via SSH (`git@github.com:sudest114/TP_ProgSys.git`).
* **Workflow Git :** Configuration locale de l'identité Git (`user.name` et `user.email`) et enregistrement de l'avancement par commits réguliers à la validation de chaque question.