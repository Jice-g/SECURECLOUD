# TP 1 : mon premier conteneur avec `wordstat`

> Durée : 1 h 30 · Niveau : débutant DevOps (Bachelor IT B3) · Prérequis : Docker installé (`docker run --rm hello-world` fonctionne)

## Objectif

Comprendre, **sur un programme de 100 lignes**, les idées que vous réutiliserez pour déployer le Client SecureCloud :

| Idée | Où la voir dans le TP | Où la retrouver pour le Client |
|---|---|---|
| Image **multi-stage** (compiler ≠ exécuter) | `Dockerfile`, 2 `FROM` | `Dockerfile` du Client |
| **Test dans le build** (porte qualité) | `RUN /wordstat --selftest` | `RUN ctest ...` |
| **Mode** test / production par variable d'environnement | `APP_MODE` | `SC_GATEWAY_URL`, `SC_DEV_CA` |
| Utilisateur **non-root** | `USER appuser` | `USER scuser` |
| **Volume** (les données survivent au conteneur) | `-v wordstat-data:/data` | base SQLite locale |
| **Idempotence** (relancer = même résultat) | `--out`, `docker volume create` | `sc-deploy.sh deploy` |

## Vocabulaire (à connaître avant de commencer)

- **Image** : un modèle en lecture seule (le « moule »). Construite par `docker build` à partir d'un `Dockerfile`.
- **Conteneur** : une instance en cours d'exécution d'une image (le « gâteau »). On en crée autant qu'on veut à partir d'une même image.
- **Couche (layer)** : chaque instruction du Dockerfile ajoute une couche. Une couche inchangée est réutilisée depuis le **cache** : c'est ce qui rend un second `build` quasi instantané.
- **Volume** : un dossier géré par Docker, qui survit à la suppression du conteneur.
- **Idempotent** : exécuter l'opération 1 fois ou 10 fois laisse le système dans le même état final.

## Partie A : le programme (10 min)

Lisez `src/wordstat.cpp`. Répondez par écrit :

1. Quelle variable d'environnement choisit le mode ? Que se passe-t-il si sa valeur est `staging` ?
2. Pourquoi le mode `production` refuse-t-il une entrée vide, alors que le mode `test` utilise un texte d'exemple ?
3. Pourquoi `std::ofstream` est-il ouvert avec `std::ios::trunc` ? (indice : idempotence)

## Partie B : le construire à la main, sans Docker (5 min)

```bash
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -o wordstat src/wordstat.cpp
./wordstat --selftest
echo "Docker docker DOCKER image image container" | ./wordstat --top 2
```

Résultat attendu : `3 docker` puis `2 image`. Essayez : `echo "" | ./wordstat` puis `echo "" | APP_MODE=test ./wordstat`.

## Partie C : l'image Docker (20 min)

```bash
docker build -t wordstat:1.0 .
docker images wordstat           # note la taille
echo "Docker docker image" | docker run --rm -i wordstat:1.0
```

Observez la sortie du build : les lignes `PASS ...` viennent de `RUN /wordstat --selftest`. **Cassez un test volontairement** (changez `== 3` en `== 4` dans `selfTest()`), relancez `docker build` : le build **échoue**, aucune image n'est produite. Remettez la bonne valeur.

Relancez `docker build -t wordstat:1.0 .` sans rien changer : chaque étape affiche `CACHED`. C'est l'idempotence du build.

## Partie D : le switch test / production (15 min)

```bash
echo "" | docker run --rm -i wordstat:1.0                       # production : erreur, code 1
echo "" | docker run --rm -i -e APP_MODE=test wordstat:1.0       # test : texte d'exemple + diagnostics
echo "x" | docker run --rm -i -e APP_MODE=staging wordstat:1.0   # valeur inconnue : refus, code 2
echo $?                                                          # relisez le code de sortie
```

**Règle à retenir** : *la même image* sert dans les deux modes ; seul l'environnement change. Pour le Client SecureCloud, c'est exactement le cas entre Production et Développement (seul le mode Démo exige une image différente, car c'est une option de *compilation*).

## Partie E : volumes et idempotence (20 min)

```bash
docker volume create wordstat-data
for i in 1 2 3; do echo "x y x" | docker run --rm -i -v wordstat-data:/data wordstat:1.0 --out /data/report.txt > /dev/null; done
docker run --rm -v wordstat-data:/data --entrypoint cat wordstat:1.0 /data/report.txt
```

Le fichier contient le même rapport après 1 ou 3 exécutions : l'opération est **idempotente**. Le conteneur n'existe plus (`--rm`), mais `report.txt` est toujours là. Vérifiez : `docker ps -a` (aucun conteneur) et `docker volume ls` (le volume est là).

Ensuite : `docker volume rm wordstat-data` supprime les données. Pourquoi Docker ne le fait-il jamais tout seul ?

## Partie F : image petite, image sûre (15 min)

1. Qui exécute le programme ? `docker run --rm --entrypoint id wordstat:1.0` (réponse attendue : `appuser`, pas `root`).
2. Le compilateur est-il dans l'image finale ? `docker run --rm --entrypoint sh wordstat:1.0 -c "which g++ || echo absent"`.
3. Inspectez les couches : `docker history wordstat:1.0`.
4. **Défi** : écrivez une variante `Dockerfile.single` à un seul `FROM` (compilateur inclus dans l'image finale). Comparez les tailles avec `docker images`. Qu'en concluez-vous ?

## Corrigé court (pour l'enseignant)

- A1 : `APP_MODE` ; toute autre valeur que `production`/`test` est refusée (code 2). A2 : la production ne doit jamais « inventer » des données ; le test doit toujours pouvoir tourner. A3 : sans `trunc`, un second lancement ajouterait à la suite du fichier.
- F2 : `absent`. F4 : l'image à un seul stage est plusieurs fois plus grosse et contient un compilateur inutile en production (surface d'attaque plus grande).

## Nettoyage

```bash
docker rmi wordstat:1.0
docker volume rm wordstat-data
```
