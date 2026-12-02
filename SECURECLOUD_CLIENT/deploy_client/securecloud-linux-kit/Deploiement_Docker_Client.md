# Déploiement du Client SecureCloud sur Linux avec Docker

> Version 0.1 · 30 novembre 2026 · Étape 1 (image + conteneur + tests) · Public : l'équipe SecureCloud
> Se lit avec `User_Guide_Modes_Client.md` (les modes) et `CMakeLists.txt` (les options).

## 1. Ce que fait le kit

Il transforme votre dépôt `SecureCloud-Client` en une **image Docker Ubuntu 24.04** qui compile le Client, **lance les tests**, et ne garde que le nécessaire pour l'exécuter. Un seul script, `deploy/sc-deploy.sh`, porte le « switch » de mode.

| Fichier | Rôle |
|---|---|
| `Dockerfile` | 2 stages : `build` (compile + `ctest`) puis `runtime` (petite image, utilisateur non-root) |
| `.dockerignore` | exclut du contexte de build : clés, `.pem`, dossiers `build/`, `.git` |
| `deploy/sc-deploy.sh` | commandes `build`, `verify`, `deploy`, `run`, `smoke`, `status`, `clean` |
| `deploy/env/*.env.example` | réglages par mode (copiés en `*.env` au premier `deploy`) |

### 1.1 Le switch : mode → réglages

| Mode | Image | Variables au lancement | Quand l'utiliser |
|---|---|---|---|
| `production` | `securecloud-client:release` | `SC_GATEWAY_URL` (https). **Jamais** `SC_DEV_CA` | livraison, vraie Gateway |
| `development` | `securecloud-client:release` (**la même**) | `SC_GATEWAY_URL` + `SC_DEV_CA` (via `--dev-ca`) | Gateway de l'équipe sur votre poste |
| `demo` | `securecloud-client:demo` (`SC_DEMO_GATEWAY=ON`) | aucune | présentation sans serveur. **Jamais livré** |
| tests automatiques | (étape `build`) | aucune | `ctest` s'exécute à chaque build |

**Pourquoi seulement deux images ?** `SC_DEMO_GATEWAY` est une option de *compilation* : il faut deux binaires. En revanche `SC_GATEWAY_URL` et `SC_DEV_CA` sont lues au *démarrage* : Production et Développement partagent le même binaire, et seul l'environnement du conteneur change.

### 1.2 Ce que « idempotent » veut dire ici

Relancer la même commande plusieurs fois donne le même état final, sans erreur ni doublon :

| Commande | 1ʳᵉ exécution | Exécutions suivantes |
|---|---|---|
| `deploy` | crée `*.env`, le volume, l'image | ne recrée rien : volume « already there », build entièrement en cache, **même ID d'image** |
| `run` | démarre le conteneur `sc-client-<mode>` | si déjà actif : « nothing to do » ; sinon supprime le conteneur arrêté et en crée un neuf |
| `clean` | supprime conteneur et image | silencieux s'ils n'existent plus ; **le volume de données est conservé** |

Un fichier `*.env` existant n'est **jamais** écrasé.

### 1.3 Garde-fous de sécurité (tirés de votre User Guide §6)

Le script **refuse** de continuer si : `SC_DEV_CA` est dans `production.env` ; `--dev-ca` est donné en production ; `SC_GATEWAY_URL` n'est pas en `https://`. `verify` contrôle l'image : flag de démo conforme au mode, aucun `SC_DEV_CA` dans l'environnement de l'image, aucun `.pem/.key/.p12` dans `/opt /home /data`, exécution en non-root.

## 2. Pré-requis : Ubuntu + Docker Engine

Sur Ubuntu 24.04 (poste, VM, ou **WSL2** sous Windows) :

```bash
sudo apt-get update && sudo apt-get install -y ca-certificates curl git
sudo install -m 0755 -d /etc/apt/keyrings
sudo curl -fsSL https://download.docker.com/linux/ubuntu/gpg -o /etc/apt/keyrings/docker.asc
sudo chmod a+r /etc/apt/keyrings/docker.asc
echo "deb [arch=$(dpkg --print-architecture) signed-by=/etc/apt/keyrings/docker.asc] https://download.docker.com/linux/ubuntu $(. /etc/os-release && echo "$VERSION_CODENAME") stable" | sudo tee /etc/apt/sources.list.d/docker.list >/dev/null
sudo apt-get update
sudo apt-get install -y docker-ce docker-ce-cli containerd.io docker-buildx-plugin docker-compose-plugin
sudo usermod -aG docker "$USER"      # puis fermer et rouvrir la session
docker run --rm hello-world           # doit afficher "Hello from Docker!"
```

Sous Windows : soit Docker Desktop avec l'intégration WSL2 activée, soit Docker Engine installé dans la distribution Ubuntu de WSL2 (les commandes ci-dessus). Travaillez **dans le système de fichiers Linux** (`~/securecloud`), pas dans `/mnt/c/...` : les builds y sont beaucoup plus rapides.

## 3. Installer le kit dans le dépôt

À la racine de `SecureCloud-Client/` (là où se trouve `CMakeLists.txt`) :

```bash
cp <kit>/Dockerfile <kit>/.dockerignore .
cp -r <kit>/deploy .
chmod +x deploy/sc-deploy.sh
printf '\n# Docker deployment: local settings and secrets\ndeploy/env/*.env\n*.pem\n*.key\n' >> .gitignore
git add Dockerfile .dockerignore deploy .gitignore && git status
```

Les fichiers `*.env.example` sont versionnés ; les `*.env` ne le sont pas (ils peuvent contenir des adresses internes).

## 4. Procédure pas à pas (dans cet ordre)

### Étape 4.1 : TP `wordstat` (une seule fois)
Faites d'abord `tp-wordstat/TP_wordstat.md`. Vous y manipulez images, couches, volumes et modes sur 100 lignes de C++.

### Étape 4.2 : mode DÉMO (premier succès, aucun serveur)

```bash
deploy/sc-deploy.sh deploy --mode demo     # build + tests + verify (la 1re fois : plusieurs minutes)
deploy/sc-deploy.sh smoke  --mode demo     # démarre 6 s sans écran : attendu "SMOKE OK"
deploy/sc-deploy.sh run    --mode demo     # ouvre la vraie fenêtre (voir 4.5)
```
Dans la fenêtre : `alice` / `azerty` → connexion réussie. Le bandeau « DEMO backend: no network… » doit être visible.

### Étape 4.3 : mode DÉVELOPPEMENT (Gateway locale + CA maison)

```bash
deploy/sc-deploy.sh deploy --mode development
deploy/sc-deploy.sh run    --mode development --dev-ca ~/certs/dev-ca.pem
```
La Gateway tourne sur la machine hôte, port 8443 ; depuis le conteneur elle s'appelle `host.docker.internal` (déjà dans `development.env`). **Son certificat doit avoir `host.docker.internal` dans son SAN**, en plus de `localhost` : le Client vérifie le nom du serveur et on ne contourne jamais cette vérification (User Guide §3.2). Seule la partie **publique** `dev-ca.pem` est montée, en lecture seule.

### Étape 4.4 : mode PRODUCTION

```bash
$EDITOR deploy/env/production.env          # SC_GATEWAY_URL=https://<vraie-gateway>/auth/login
deploy/sc-deploy.sh deploy --mode production
deploy/sc-deploy.sh run    --mode production
```
Checklist du User Guide §2 : ① `SC_DEMO_GATEWAY=OFF` (affiché par `verify`) ② pas de `SC_DEV_CA` ③ URL en https ④ aucun `.pem` dans l'image (affiché par `verify`) ⑤ la fenêtre de connexion s'ouvre sans « Configuration invalide ».

### Étape 4.5 : afficher la fenêtre

| Où tourne Docker | Commande | Remarque |
|---|---|---|
| WSL2 (Windows 11, WSLg) | `run --mode demo` (détection auto) | rien d'autre à installer |
| Ubuntu avec écran X11 | `xhost +local:` puis `run --mode demo` | `xhost -local:` après usage |
| Serveur sans écran / CI | `run --display offscreen` ou `smoke` | pas de fenêtre : sert au test de démarrage |

### Étape 4.6 : recette d'acceptation (à cocher)

| # | Test | Commande | Attendu |
|---|---|---|---|
| 1 | Les tests unitaires passent dans le build | `deploy/sc-deploy.sh build --mode demo` | le build réussit (sinon pas d'image) |
| 2 | L'image est conforme | `verify --mode <mode>` | 4 lignes `OK`, « verification passed » |
| 3 | Démarrage sans écran | `smoke --mode demo` | « SMOKE OK » |
| 4 | Idempotence du déploiement | `deploy` deux fois de suite | 2ᵉ fois : « volume already there », build en cache |
| 5 | Idempotence du lancement | `run` pendant qu'il tourne | « already running: nothing to do » |
| 6 | Refus d'une config dangereuse | ajouter `SC_DEV_CA=x` dans `production.env` puis `deploy --mode production` | `ERROR: SC_DEV_CA is forbidden in production` |
| 7 | Persistance | se connecter, `clean`, `deploy`, `run` | `docker volume ls` montre encore `securecloud-data-<mode>` |
| 8 | Login réel en développement | `run --mode development --dev-ca …` puis `alice` | le journal `[gateway] login … status= 200` ou `401` (jamais `0`) |

## 5. Dépannage

| Symptôme | Cause probable | Solution |
|---|---|---|
| `permission denied … docker.sock` | pas dans le groupe `docker` | `sudo usermod -aG docker $USER`, rouvrir la session |
| Erreur de compilation Qt (`no member named …`) | Ubuntu 24.04 fournit Qt **6.4.2**, vous développez en 6.8 | corriger l'API utilisée, ou installer Qt 6.8 dans le stage `build` (`aqtinstall`) |
| `Could not load the Qt platform plugin "xcb"` | pas d'écran X11, ou `libxcb-cursor0` absent | `--display offscreen`, ou vérifier `DISPLAY` / `xhost` |
| Fenêtre noire ou sans texte | polices absentes | déjà couvert par `fonts-dejavu-core` ; sinon ajouter `fonts-noto-core` |
| `cannot open … read-only file system` | durcissement `--read-only` | `SC_HARDEN=0 deploy/sc-deploy.sh run …` pour diagnostiquer, puis déclarer le dossier en `--tmpfs` |
| « Serveur inaccessible » en développement | `host.docker.internal` absent du SAN, mauvais port, Gateway arrêtée | User Guide §5.4 ; testez avec `curl --cacert dev-ca.pem https://host.docker.internal:8443/…` |
| `ctest` échoue dans le build | un vrai test échoue (ou DLL/plugin Qt manquant) | `docker build --target build --progress=plain .` et lire la sortie |
| Un test (étape S2) ne trouve pas son `.pem` dans le build | `.dockerignore` exclut tous les `*.pem` | générer le certificat pendant le test (prévu en S2), ou ajouter `!tests/**/*.pem` pour un certificat de **test** uniquement |
| `ERROR: unknown mode` / option | faute de frappe | `deploy/sc-deploy.sh help` |

## 6. Ce qui a été vérifié, et ce qui ne l'a pas été

**Vérifié** (sur un vrai démon Docker, avec un projet factice qui reproduit l'interface de votre CMake) : le Dockerfile à deux stages, les arguments de build, la porte qualité `ctest`, l'utilisateur non-root, tous les contrôles de `verify` (y compris la détection d'un `.pem` glissé dans l'image), les trois modes, les refus de sécurité, l'idempotence de `deploy` (même ID d'image) et de `run`, et le TP `wordstat` complet.

**Non vérifié, à valider chez vous** : la compilation de **votre vrai code Qt** sous Ubuntu 24.04 (Qt 6.4.2, GCC 13), l'installation des paquets `apt` (réseau bloqué dans mon environnement), l'affichage graphique (WSLg/X11) et le login contre la vraie Gateway. Le premier `build` réel est donc le vrai test ; collez-moi les erreurs éventuelles.

## 7. Incohérences relevées dans la documentation (à corriger)

- `User_Guide_Modes_Client.md` §3.3 cite `run_tests`, mais le `CMakeLists.txt` définit **`run_domain_tests`**.
- Le même tableau omet `run_chat_read_model_tests` (rapport `chat_read_model_report.txt`), présent dans le CMake.
- Les tests ne sont déclarés qu'avec `add_test` : `ctest` les exécute tous d'un coup, ce que le Dockerfile utilise.

## 8. Suite : étape 2 (CI/CD)

Le même `Dockerfile` servira à GitHub Actions : le job `docker build --target build` joue le rôle de « CI » (compile + tests), puis la publication de l'image sur GHCR sera le « CD ». En CI on réactive la provenance (`--provenance=true`) puisque l'ID d'image n'a plus besoin d'être stable.
