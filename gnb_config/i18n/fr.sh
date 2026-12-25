#!/usr/bin/env bash

# Copyright (C) gnbdev
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <http://www.gnu.org/licenses/>.

# gnb_config/i18n/fr.sh - OpenGNB TUI Language Pack (fr)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="fr"
LANG_SHORT="[L:FR]"
LANG_LABEL="Français"

# Aide globale
T_NAV_BAR=""
T_HELP_POPUP="Tab/Flèches:Nav.  Entrée:Exéc.  Échap:Quitter  (Souris)"

# Form 0 (Accueil)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [Phase 1]: Sondes UDP vers Index pour découvrir les adresses NAT"
T0_STAGE2_CAP=">> [Phase 2]: Index échange les points; perçage UDP multi-sockets"
T0_STAGE3_CAP=">> [Phase 3]: Lien P2P direct établi ! Débit maximal sans relais"
T0_BTN_HELP=$'   \033[4mH\033[24m Aide   '
T0_BTN_START=$' \033[4mS\033[24m Démarrer '
T0_BTN_LANG=$'  \033[4mL\033[24m Langue  '
T0_BTN_MOUSE_ON=$' \033[4mM\033[24m Souris:ON  '
T0_BTN_MOUSE_OFF=$' \033[4mM\033[24m Souris:OFF '
T0_BTN_EXIT=$'  \033[4mQ\033[24m Quitter '
T0_INFO_HELP="Info: Afficher ou masquer les raccourcis et l'aide"
T0_INFO_START="Info: Lancer l'assistant de configuration du réseau OpenGNB"
T0_INFO_LANG="Info: Changer la langue [Actuel: Français] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="Info: Activer/désactiver la souris (touche M; OFF pour copier)"
T0_INFO_EXIT="Info: Quitter l'assistant de configuration"

# Form 1 (route.conf)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="Nombre de nœuds (2-254):"
T1_LBL_SUBNET="Sous-réseau virtuel:"
T1_LBL_MASK="Masque de sous-réseau:"
T1_INFO_NODES="Conseil: 2 à 5 nœuds recommandés (IDs automatiques 1001, 1002, 1003...)"
T1_INFO_SUBNET="Conseil: Préfixe IP privé (ex. 10.1.0); nœuds en .1, .2, .3..."
T1_INFO_MASK="Conseil: Masque standard, ex. 255.255.255.0 (C) ou 255.255.0.0 (B)"
T1_BTN_HELP=$'   \033[4mH\033[24m Aide   '
T1_BTN_BACK=$'  \033[4mB\033[24m Retour  '
T1_BTN_VI=$'  \033[4mV\033[24m Éditer  '
T1_BTN_NEXT=$'  \033[4mN\033[24m Suiv.   '
T1_BTN_EXIT=$'  \033[4mQ\033[24m Quitter '
T1_INFO_HELP="Info: Afficher ou masquer les raccourcis et l'aide"
T1_INFO_BACK="Info: Revenir à l'étape précédente (saisie conservée en mémoire)"
T1_INFO_VI="Info: Ouvrir vi pour éditer route.conf (net-to-net et relais)"
T1_INFO_NEXT="Info: Valider le sous-réseau et passer aux adresses Index"
T1_INFO_EXIT="Info: Quitter l'assistant sans enregistrer les saisies"
T1_ERR_NODES="Erreur: Le nombre de nœuds doit être un entier entre 2 et 254"
T1_ERR_SUBNET="Erreur: Sous-réseau en 3 octets requis (ex. 10.1.0, 0-255)"
T1_ERR_MASK="Erreur: Masque invalide (ex. 255.255.255.0 ou 255.255.0.0)"

# Form 2 (address.conf)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Nœud Index 1 (Princ.):"
T2_LBL_IDX2="Nœud Index 2 (Sec.):"
T2_LBL_IDX3="Nœud Index 3 (Sec.):"
T2_INFO_IDX1="Conseil: Index principal en IP|port ou IP/port (ex. 1.2.3.4|9001)"
T2_INFO_IDX2="Conseil: (Optionnel) Index secours 2: IP|port ou IP/port (IPv4/IPv6)"
T2_INFO_IDX3="Conseil: (Optionnel) Index secours 3: IP|port ou IP/port (IPv4/IPv6)"
T2_BTN_HELP=$'   \033[4mH\033[24m Aide   '
T2_BTN_BACK=$'  \033[4mB\033[24m Retour  '
T2_BTN_VI=$'  \033[4mV\033[24m Éditer  '
T2_BTN_NEXT=$'  \033[4mN\033[24m Suiv.   '
T2_BTN_EXIT=$'  \033[4mQ\033[24m Quitter '
T2_INFO_HELP="Info: Afficher ou masquer les raccourcis et l'aide"
T2_INFO_BACK="Info: Revenir ajuster le nombre de nœuds et le sous-réseau"
T2_INFO_VI="Info: Ouvrir vi pour éditer address.conf (IPv6 et multi-Index)"
T2_INFO_NEXT="Info: Valider les adresses Index et passer à node.conf"
T2_INFO_EXIT="Info: Quitter l'assistant sans écrire sur le disque"
T2_ERR_IDX="Erreur: Séparez IP et port par | ou / (ex. 1.2.3.4|9001)"

# Form 3 (node.conf)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="Port UDP de base (Base Port):"
T3_LBL_MTU="Taille MTU (MTU):"
T3_LBL_PASSCODE="Code réseau (Passcode):"
T3_LBL_MULTI_SOCK="Sondage Multi-Socket:"
T3_LBL_UNIFIED_FWD="Relais unifié (Unified Fwd):"
T3_LBL_CRYPTO="Chiffrement (Crypto):"
T3_LBL_ZIP="Compression (Zip):"
T3_INFO_PORT="Conseil: Port UDP initial (défaut 9001); nœuds suivants 9002, 9003..."
T3_INFO_MTU="Conseil: Taille MTU TUN virtuelle (défaut 1400, rec. 1280 - 1500)"
T3_INFO_PASSCODE="Conseil: Code hex 32 bits conseillé (ex. 0x1a2b3c4d); vide=défaut"
T3_INFO_MULTI_SOCK="Conseil: Le sondage parallèle améliore la traversée des NAT stricts"
T3_INFO_UNIFIED_FWD="Conseil: Relais: auto(assisté) / off(inactif) / force(relais forcé)"
T3_INFO_CRYPTO="Conseil: Chiffrement: xor(léger/rapide) / arc4 / none(en clair)"
T3_INFO_ZIP="Conseil: Compression: off(éco CPU) / auto(adaptative) / force(toujours)"
T3_BTN_HELP=$'   \033[4mH\033[24m Aide   '
T3_BTN_BACK=$'  \033[4mB\033[24m Retour  '
T3_BTN_NEXT=$'  \033[4mN\033[24m Suiv.   '
T3_BTN_EXIT=$'  \033[4mQ\033[24m Quitter '
T3_INFO_HELP="Info: Afficher ou masquer les raccourcis et l'aide"
T3_INFO_BACK="Info: Revenir modifier address.conf"
T3_INFO_NEXT="Info: Enregistrer les paramètres et passer au résumé"
T3_INFO_EXIT="Info: Quitter l'assistant et ignorer les modifications"
T3_ERR_PORT="Erreur: Le port doit être un entier entre 1024 et 65535"
T3_ERR_MTU="Erreur: Le MTU doit être un entier entre 576 et 1500"
T3_ERR_PASSCODE="Erreur: Passcode 1-8 chiffres hex (ex. 0x1a2b3c4d) ou vide"

# Form 4 (Résumé, Clés et Génération)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ Résumé et validation / Review Summary ]"
T4_LBL_ROUTE_INFO="Topologie (route.conf):"
T4_LBL_ADDR_INFO="Adr. Index (address.conf):"
T4_LBL_NODE_INFO="Paramètres (node.conf):"
T4_LBL_KEYS_DIR="Dossier des clés:"
T4_LBL_KEYS_STATUS="État des clés:"
T4_LBL_KEYS_HINT="Action:"
T4_LBL_KEYS_BAK="Dernière sauv.:"
T4_KEY_STAT_NONE="Aucune clé détectée (0 / %d nœuds)"
T4_KEY_STAT_LESS="%d trouvées (%d/%d ok, %d manquantes)"
T4_KEY_STAT_MATCH="Prêtes (%d / %d nœuds complets)"
T4_KEY_STAT_MORE="%d trouvées (%d prévus, %d utilisées)"
T4_KEY_HINT_NONE="Importez vos clés ci-dessus ou appuyez sur [K:Créer]"
T4_KEY_HINT_LESS="[A:Compléter] garde les clés; [K:Refaire] sauvegarde puis recrée"
T4_KEY_HINT_READY="Appuyez sur [G:Générer] ou [K:Refaire] après sauvegarde"
T4_BTN_HELP=$'   \033[4mH\033[24m Aide   '
T4_BTN_BACK=$'  \033[4mB\033[24m Retour  '
T4_BTN_KEY_CREATE=$'  \033[4mK\033[24m:Créer   '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m:Refaire  '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m:Ajouter  '
T4_BTN_GEN=$' \033[4mG\033[24m:Générer  '
T4_BTN_EXIT=$'  \033[4mQ\033[24m Quitter '
T4_INFO_HELP="Info: Afficher ou masquer les raccourcis et l'aide"
T4_INFO_BACK="Info: Revenir ajuster les paramètres de node.conf"
T4_INFO_KEY_CREATE="Info: Créer de nouvelles clés dans <CONF>/staging/keys/"
T4_INFO_KEY_REBUILD="Info: Sauvegarder avec horodatage puis recréer toutes les clés"
T4_INFO_KEY_FILL="Info: Conserver les clés existantes et créer les manquantes"
T4_INFO_GEN="Info: Vérifier les clés et générer paquets + OpenGNB_DEPLOY.md"
T4_INFO_EXIT="Info: Quitter (affiche les chemins complets après génération)"
T4_ERR_NO_KEYS="Aucune clé (0/%d): importez dans <CONF>/staging/keys/ ou K"
T4_ERR_LESS_KEYS="Clés manquantes (%d/%d, -%d): importez, A ou K"
T4_ERR_NO_CRYPTO="gnb_crypto introuvable: compilez ou définissez GNB_BIN_DIR"
T4_ERR_KEY_FAIL="Échec création clés: vérifiez gnb_crypto et permissions"
T4_MSG_KEY_CREATED="%d paire(s) de clés créée(s) dans <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="Sauv.: %s (%d clés)"
T4_MSG_KEY_FILLED="Clés conservées; %d clé(s) manquante(s) ajoutée(s)"
T4_OUTPUT_NODES=">> [OK] Sortie: <CONF>/1001~%d/ et OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="Terminé ! Les chemins complets s'afficheront à la sortie."
T4_PROG_KEY="Création clé: node %d (%d/%d)..."
T4_PROG_NODE="Génération config: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[SÉCURITÉ] <CONF>/staging/ contient toutes les clés privées. Protéger!"
T_EXIT_SEC_TITLE="[AVIS DE SÉCURITÉ]"
T_EXIT_SEC_LINE1="%s/staging/ contient TOUTES les clés privées (sauvegardes incluses)."
T_EXIT_SEC_LINE2="Après déploiement, archivez-le hors ligne ou supprimez-le; jamais dans Git."
