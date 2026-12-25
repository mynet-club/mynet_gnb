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

# gnb_config/i18n/it.sh - OpenGNB TUI Language Pack (it)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="it"
LANG_SHORT="[L:IT]"
LANG_LABEL="Italiano"

# Aiuto globale
T_NAV_BAR=""
T_HELP_POPUP="Tab/Frecce:Sposta  Invio:Esegui  Esc:Esci  (Mouse OK)"

# Form 0 (Benvenuto)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [Fase 1]: I nodi inviano sonde UDP a Index per mappare il NAT"
T0_STAGE2_CAP=">> [Fase 2]: Index scambia gli indirizzi; NAT traversal multi-socket"
T0_STAGE3_CAP=">> [Fase 3]: Connessione P2P diretta attiva! Nessun server di rilancio"
T0_BTN_HELP=$'  \033[4mH\033[24m Aiuto   '
T0_BTN_START=$'  \033[4mS\033[24m Avvia   '
T0_BTN_LANG=$'  \033[4mL\033[24m Lingua  '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m Mouse:ON  '
T0_BTN_MOUSE_OFF=$'  \033[4mM\033[24m Mouse:OFF '
T0_BTN_EXIT=$'   \033[4mQ\033[24m Esci   '
T0_INFO_HELP="Info: Mostra o nascondi scorciatoie e aiuto operativo"
T0_INFO_START="Info: Avvia la procedura guidata per la rete OpenGNB"
T0_INFO_LANG="Info: Cambia lingua [Attuale: Italiano] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="Info: Attiva/disattiva mouse (tasto M; OFF per copia nativa)"
T0_INFO_EXIT="Info: Esci dalla procedura guidata"

# Form 1 (route.conf)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="Numero di nodi (2-254):"
T1_LBL_SUBNET="Sottorete virtuale:"
T1_LBL_MASK="Maschera di sottorete:"
T1_INFO_NODES="Suggerimento: Consigliati 2-5 nodi (ID automatici 1001, 1002, 1003...)"
T1_INFO_SUBNET="Suggerimento: Prefisso IP privato (es. 10.1.0); nodi .1, .2, .3..."
T1_INFO_MASK="Suggerimento: Maschera standard, es. 255.255.255.0 (C) o 255.255.0.0"
T1_BTN_HELP=$'  \033[4mH\033[24m Aiuto   '
T1_BTN_BACK=$' \033[4mB\033[24m Indietro '
T1_BTN_VI=$'  \033[4mV\033[24mi Modif. '
T1_BTN_NEXT=$'  \033[4mN\033[24m Avanti  '
T1_BTN_EXIT=$'   \033[4mQ\033[24m Esci   '
T1_INFO_HELP="Info: Mostra o nascondi scorciatoie e aiuto operativo"
T1_INFO_BACK="Info: Torna al passaggio precedente (dati mantenuti in memoria)"
T1_INFO_VI="Info: Apri vi per modificare route.conf (net-to-net e relay)"
T1_INFO_NEXT="Info: Verifica la sottorete e passa agli indirizzi Index"
T1_INFO_EXIT="Info: Esci dalla procedura e annulla i dati non salvati"
T1_ERR_NODES="Errore: Il numero di nodi deve essere un intero tra 2 e 254"
T1_ERR_SUBNET="Errore: La sottorete richiede 3 ottetti (es. 10.1.0, 0-255)"
T1_ERR_MASK="Errore: Maschera non valida (es. 255.255.255.0 o 255.255.0.0)"

# Form 2 (address.conf)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Nodo Index 1 (Princ.):"
T2_LBL_IDX2="Nodo Index 2 (Riser.):"
T2_LBL_IDX3="Nodo Index 3 (Riser.):"
T2_INFO_IDX1="Suggerimento: Index principale IP|porta o IP/porta (es. 1.2.3.4|9001)"
T2_INFO_IDX2="Suggerimento: (Opzionale) Index riserva 2: IP|porta o IP/porta (v4/v6)"
T2_INFO_IDX3="Suggerimento: (Opzionale) Index riserva 3: IP|porta o IP/porta (v4/v6)"
T2_BTN_HELP=$'  \033[4mH\033[24m Aiuto   '
T2_BTN_BACK=$' \033[4mB\033[24m Indietro '
T2_BTN_VI=$'  \033[4mV\033[24mi Modif. '
T2_BTN_NEXT=$'  \033[4mN\033[24m Avanti  '
T2_BTN_EXIT=$'   \033[4mQ\033[24m Esci   '
T2_INFO_HELP="Info: Mostra o nascondi scorciatoie e aiuto operativo"
T2_INFO_BACK="Info: Torna indietro per modificare nodi e sottorete"
T2_INFO_VI="Info: Apri vi per personalizzare address.conf (IPv6 e multi-Index)"
T2_INFO_NEXT="Info: Verifica gli indirizzi Index e passa a node.conf"
T2_INFO_EXIT="Info: Esci dalla procedura senza scrivere su disco"
T2_ERR_IDX="Errore: Separa IP e porta con | o / (es. 1.2.3.4|9001)"

# Form 3 (node.conf)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="Porta UDP base (Base Port):"
T3_LBL_MTU="Dimensione MTU (MTU):"
T3_LBL_PASSCODE="Codice di rete (Passcode):"
T3_LBL_MULTI_SOCK="Sondaggio Multi-Socket:"
T3_LBL_UNIFIED_FWD="Inoltro unificato:"
T3_LBL_CRYPTO="Algoritmo crittografico:"
T3_LBL_ZIP="Compressione dati (Zip):"
T3_INFO_PORT="Suggerimento: Porta UDP iniziale (default 9001), poi 9002, 9003..."
T3_INFO_MTU="Suggerimento: MTU interfaccia TUN (default 1400, cons. 1280 - 1500)"
T3_INFO_PASSCODE="Suggerimento: Hex 32-bit univoco (es. 0x1a2b3c4d); vuoto=predefinito"
T3_INFO_MULTI_SOCK="Suggerimento: Sonde parallele migliorano l'attraversamento NAT"
T3_INFO_UNIFIED_FWD="Suggerimento: Inoltro: auto(assistito) / off(spento) / force(forzato)"
T3_INFO_CRYPTO="Suggerimento: Cifratura: xor(veloce/leggero) / arc4 / none(in chiaro)"
T3_INFO_ZIP="Suggerimento: Compressione: off(meno CPU) / auto(adatt.) / force(sempre)"
T3_BTN_HELP=$'  \033[4mH\033[24m Aiuto   '
T3_BTN_BACK=$' \033[4mB\033[24m Indietro '
T3_BTN_NEXT=$'  \033[4mN\033[24m Avanti  '
T3_BTN_EXIT=$'   \033[4mQ\033[24m Esci   '
T3_INFO_HELP="Info: Mostra o nascondi scorciatoie e aiuto operativo"
T3_INFO_BACK="Info: Torna indietro per modificare address.conf"
T3_INFO_NEXT="Info: Salva i parametri del nodo e vai al riepilogo"
T3_INFO_EXIT="Info: Esci dalla procedura e annulla le modifiche"
T3_ERR_PORT="Errore: La porta deve essere un intero tra 1024 e 65535"
T3_ERR_MTU="Errore: Il valore MTU deve essere un intero tra 576 e 1500"
T3_ERR_PASSCODE="Errore: Passcode di 1-8 cifre hex (es. 0x1a2b3c4d) o vuoto"

# Form 4 (Riepilogo, Chiavi e Generazione)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ Riepilogo e conferma / Review Summary ]"
T4_LBL_ROUTE_INFO="Topologia (route.conf):"
T4_LBL_ADDR_INFO="Ind. Index (address.conf):"
T4_LBL_NODE_INFO="Parametri (node.conf):"
T4_LBL_KEYS_DIR="Directory chiavi:"
T4_LBL_KEYS_STATUS="Stato chiavi:"
T4_LBL_KEYS_HINT="Azione:"
T4_LBL_KEYS_BAK="Ultimo backup:"
T4_KEY_STAT_NONE="Nessuna chiave trovata (0 / %d nodi)"
T4_KEY_STAT_LESS="Trovate %d (%d/%d ok, mancano %d)"
T4_KEY_STAT_MATCH="Pronte (%d / %d nodi completi)"
T4_KEY_STAT_MORE="Trovate %d (piano %d, usa prime %d)"
T4_KEY_HINT_NONE="Importa le chiavi sopra o premi [K:Crea] per generarle"
T4_KEY_HINT_LESS="[A:Completa] mantiene le chiavi; [K:Ricrea] fa backup e rigenera"
T4_KEY_HINT_READY="Premi [G:Genera] con le chiavi attuali o [K:Ricrea] con backup"
T4_BTN_HELP=$'  \033[4mH\033[24m Aiuto   '
T4_BTN_BACK=$' \033[4mB\033[24m Indietro '
T4_BTN_KEY_CREATE=$'   \033[4mK\033[24m:Crea   '
T4_BTN_KEY_REBUILD=$'  \033[4mK\033[24m:Ricrea  '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m:Aggiungi '
T4_BTN_GEN=$'  \033[4mG\033[24m:Genera  '
T4_BTN_EXIT=$'   \033[4mQ\033[24m Esci   '
T4_INFO_HELP="Info: Mostra o nascondi scorciatoie e aiuto operativo"
T4_INFO_BACK="Info: Torna indietro per regolare i parametri di node.conf"
T4_INFO_KEY_CREATE="Info: Crea nuove chiavi per tutti i nodi in <CONF>/staging/keys/"
T4_INFO_KEY_REBUILD="Info: Esegue backup con timestamp e ricrea tutte le chiavi"
T4_INFO_KEY_FILL="Info: Mantiene le chiavi esistenti e crea solo quelle mancanti"
T4_INFO_GEN="Info: Controlla le chiavi e genera i pacchetti + OpenGNB_DEPLOY.md"
T4_INFO_EXIT="Info: Esci (mostra i percorsi completi dopo la generazione)"
T4_ERR_NO_KEYS="Nessuna chiave (0/%d): importa in <CONF>/staging/keys/ o K"
T4_ERR_LESS_KEYS="Chiavi insufficienti (%d/%d, -%d): importa, A o K"
T4_ERR_NO_CRYPTO="gnb_crypto non trovato: compila o imposta GNB_BIN_DIR"
T4_ERR_KEY_FAIL="Errore creazione chiavi: verifica gnb_crypto e permessi"
T4_MSG_KEY_CREATED="Create %d coppie di chiavi in <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="Backup: %s (%d chiavi)"
T4_MSG_KEY_FILLED="Chiavi conservate; aggiunte %d chiavi mancanti"
T4_OUTPUT_NODES=">> [OK] Output: <CONF>/1001~%d/ e OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="Completato! I percorsi completi appariranno dopo l'uscita."
T4_PROG_KEY="Creazione chiave: node %d (%d/%d)..."
T4_PROG_NODE="Generazione config: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[SICUREZZA] <CONF>/staging/ contiene tutte le chiavi private. Proteggi!"
T_EXIT_SEC_TITLE="[AVVISO DI SICUREZZA]"
T_EXIT_SEC_LINE1="%s/staging/ contiene TUTTE le chiavi private dei nodi (backup inclusi)."
T_EXIT_SEC_LINE2="Dopo la distribuzione, archivialo offline o rimuovilo; non caricarlo su Git."
