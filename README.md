<<<<<<< HEAD
# SecureCloud — Client

> Application cliente de bureau de **SecureCloud**, plateforme de communications professionnelles sécurisées.
> Fait partie du prototype d'école **SECURECLOUD[SKELETON]** (voir le dépôt global).

Le client est une application native en **C++20 et Qt 6 (Widgets)**, organisée en couches pour que les règles métier restent indépendantes de l'interface, du réseau et du stockage.

## Fonctionnalités visées

| Fonction | Description |
|---|---|
| Connexion / déconnexion | Authentification auprès du serveur, gestion de session |
| Messagerie 1-to-1 | Envoi et réception, priorités (normal, haute, critique), historique |
| Pièces jointes | Envoi et téléchargement de fichiers, transfert chiffré par blocs |
| Alertes | Émission vers un groupe d'alerte, réception, acquittement |
| Recherche locale | Recherche dans l'historique, côté client uniquement |
| Hors-ligne | Les messages sont mis en file locale puis renvoyés au retour du réseau |

Le contenu des messages est chiffré **côté client** avant l'envoi : le serveur ne peut pas le lire.

## Architecture

```
            ┌───────────────────────────┐
            │            UI             │   Qt Widgets, aucune règle métier
            └─────────────┬─────────────┘
                          ▼   DTO
            ┌───────────────────────────┐
            │        Application        │   cas d'usage, session, ports
            └──────┬─────────────▲──────┘
                   ▼             │ implémente les ports
            ┌─────────────┐  ┌───────────────────┐
            │   Domain    │  │  Infrastructure   │   réseau, crypto, stockage
            └─────────────┘  └───────────────────┘
                     Shared : types et utilitaires communs
```

| Couche | Rôle |
|---|---|
| **Domain** | Entités (`User`, `Message`, `Conversation`...), objets-valeur, interfaces de repositories, règles métier pures. C++ standard uniquement : aucune dépendance à Qt, au réseau ou à une base de données. |
| **Application** | Un cas d'usage par classe (`LoginUserUseCase`, `SendMessageUseCase`...), gestion de session, DTO, et **ports** (`ITransport`, `ICryptoProvider`, `ILocalStorage`, `ISessionGateway`). |
| **Infrastructure** | Implémentations concrètes des ports : WebSocket/HTTPS, libsodium, SQLite. |
| **UI** | Fenêtres Qt. Communique uniquement avec l'Application, par DTO. |
| **Shared** | Constantes, types d'erreur et utilitaires transverses. |

Règle de dépendance : le Domain ne connaît aucune autre couche. L'Infrastructure est remplaçable (inversion de dépendance), ce qui permet de passer d'un mock à une implémentation réelle sans toucher au reste.

## Choix techniques

| Élément | Choix |
|---|---|
| Langage | C++20 |
| Interface | Qt 6.8.3 LTS, Qt Widgets |
| Build | CMake, Ninja |
| Compilateur de référence | MSVC 2022 64-bit (Windows) ; Linux pris en charge |
| Réseau | HTTPS et WebSocket vers l'API Gateway |
| Cryptographie | libsodium (aucune primitive écrite « maison ») |
| Stockage local | En mémoire pour les premières itérations, SQLite ensuite |
| Tests | Tests unitaires du domaine, exécutés avec CTest |

## Arborescence

```
SecureCloud-Client/
├── CMakeLists.txt
├── docs/            spécifications, ADR, domaine, architecture, tests
├── assets/          icônes, images, feuilles de style
├── tests/           tests du domaine, de l'application, d'intégration
└── src/
    ├── main.cpp
    ├── domain/          modèle, repositories (interfaces), services
    ├── application/     cas d'usage, DTO, ports, session
    ├── infrastructure/  implémentations des ports
    ├── shared/          types et utilitaires communs
    └── ui/              fenêtres Qt
```

## Compiler et tester

**Prérequis** : Qt 6.8.3, CMake 3.21 ou plus, Ninja, un compilateur C++20 (MSVC 2022 ou GCC/Clang récent).

```bash
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=<chemin vers le kit Qt>
cmake --build build
ctest --test-dir build --output-on-failure
```

Le modèle du domaine ne dépend pas de Qt : ses tests peuvent aussi être compilés avec un simple compilateur C++20.

## État d'avancement

| Élément | État |
|---|---|
| Modèle du domaine (entités, objets-valeur) et tests unitaires | Réalisé |
| Interfaces de repositories et services de domaine | En cours |
| Connexion (cas d'usage, session, contrat avec la Gateway) | À venir |
| Messagerie, pièces jointes, alertes | À venir |
| Infrastructure réelle (réseau, crypto, SQLite) | À venir |
| Interface Qt | Squelette |

## Méthode de travail

Le code découle de spécifications validées : **exigence → analyse → décision → spécification → implémentation → test**. Chaque cas d'usage est documenté (séquences, algorithmes) avant d'être codé, et le domaine est testé isolément.

## Documentation

Le dossier `docs/` regroupe la vision du projet, les spécifications et leurs décisions (ADR), le modèle du domaine, l'architecture et la stratégie de tests.

## Licence

Voir le fichier `LICENSE`.
=======
# SecureCloud

> Plateforme de communications professionnelles sécurisées pour organisations humanitaires.
> Prototype d'école : **SECURECLOUD[SKELETON]**.

Projet réalisé par une équipe de trois dans le cadre du Bachelor IT « Développeur logiciel / DevOps » (B3, La Plateforme), en six semaines effectives. Il s'appuie sur le référentiel du titre professionnel *Concepteur développeur d'applications* (RNCP 37873). Cas d'usage de référence : Médecins Sans Frontières (client fictif).

## Vision

Offrir aux équipes de terrain une messagerie et un partage de fichiers où **le serveur ne voit jamais le contenu** des échanges :

- messagerie instantanée chiffrée de bout en bout ;
- partage de fichiers sécurisé, avec journal d'audit des actions (jamais du contenu) ;
- alertes prioritaires diffusées à un groupe, avec suivi d'acquittement ;
- infrastructure auto-hébergée et déploiement automatisé.

## Périmètre de la version SKELETON

Le cahier des charges décrit une ambition industrielle. SKELETON en retient le cœur, démontrable en six semaines :

| Domaine | Réalisé dans le prototype |
|---|---|
| Authentification | Connexion, jetons d'accès courts et rafraîchissement, révocation, rôles (utilisateur, coordinateur, administrateur) |
| Messagerie | Conversations 1-to-1, priorités (normal, haute, critique), historique et recherche locale |
| Alertes | Émission vers un groupe d'alerte, suivi des acquittements |
| Fichiers | Transfert chiffré par blocs, reprise simple après coupure, sauvegarde locale hors-ligne puis synchronisation |
| Audit | Journal des événements de sécurité et d'administration |
| Déploiement | Pipeline CI/CD (build, tests, images Docker, déploiement de démonstration, vérification) |

Prévu pour la suite : groupes de discussion, permissions plus fines, haute disponibilité de la base de données.

## Architecture

```
  Client Qt (Windows / Linux)
        │   HTTPS  +  WebSocket sécurisé
        ▼
   API Gateway   (validation des jetons, routage)
        │   gRPC
        ├── auth-service        authentification, sessions, rôles
        ├── messaging-service   messages, alertes, présence
        ├── files-service       transfert de fichiers par blocs
        └── audit-service       journal d'audit (asynchrone)
                 │
                 ▼
            PostgreSQL
```

Le chiffrement de bout en bout se fait **dans le client** : les services backend ne manipulent que des données opaques et les métadonnées nécessaires au routage.

## Choix techniques

| Élément | Choix |
|---|---|
| Services | C++, communication interne en gRPC |
| Client | C++20, Qt 6 (Widgets), architecture en couches |
| Cryptographie | Bibliothèques éprouvées (libsodium, OpenSSL). Aucune primitive écrite « maison » |
| Authentification | Jetons JWT via une bibliothèque standard, hachage de mots de passe standard |
| Données | PostgreSQL |
| Déploiement | Docker et Docker Compose, pipeline CI/CD |

## Démarche

Chaque exigence suit la chaîne **exigence → analyse → décision → spécification → implémentation → test → preuve**. Les décisions sont consignées sous forme d'ADR et chaque spécification est classée :

- **SK** : réalisée dans le prototype ;
- **RM** : reportée en roadmap ;
- **DS** : écartée, avec la limite documentée.

Les exigences absolues du cahier des charges (« inviolable », « zéro panne ») sont remplacées par des propriétés vérifiables : modèle de menace, objectifs mesurables, benchmarks reproductibles.

## Dépôts et documentation

| Élément | Contenu |
|---|---|
| `SecureCloud-Client` | Client Qt : domaine, application, infrastructure, interface, tests |
| Dépôt(s) serveur | API Gateway et microservices, Docker Compose, pipeline CI/CD |
| `docs/` de chaque dépôt | Spécifications, ADR, modèle du domaine, architecture, stratégie de tests |

## Limites assumées

- Aucun audit de sécurité externe n'a été réalisé : la revue cryptographique est interne et documentée.
- Les objectifs de performance (débit, latence) sont mesurés en environnement de démonstration et publiés tels quels.
- Les conditions physiques extrêmes décrites dans le sujet (chaleur, poussière) ne sont pas reproductibles ; seul le réseau dégradé est simulé.

## Équipe

Abdelrahmane Amiri · Sana Bouchal · Jean-Christophe Gerace


>>>>>>> jice
