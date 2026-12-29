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

# gnb_config/i18n/de.sh - OpenGNB TUI Language Pack (de)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="de"
LANG_SHORT="[L:DE]"
LANG_LABEL="Deutsch"

# Globale Navigationshinweise
T_NAV_BAR=""
T_HELP_POPUP="Tab/Pfeile:Wahl  Enter:Ausf.  Esc:Fokus aus  (Maus aktiv)"

# Form 0 (Startseite)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [Phase 1]: Knoten senden UDP-Signale an Index zur NAT-Erkennung"
T0_STAGE2_CAP=">> [Phase 2]: Index tauscht Adressen; Multi-Socket-UDP-Hole-Punching"
T0_STAGE3_CAP=">> [Phase 3]: Direkte P2P-Verbindung aktiv! Volle Geschwindigkeit"
T0_BTN_HELP=$'   \033[4mH\033[24milfe    '
T0_BTN_START=$'   \033[4mS\033[24mtart    '
T0_BTN_LANG=$'  \033[4mL\033[24m:Sprache '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m Maus:AN   '
T0_BTN_MOUSE_OFF=$'  \033[4mM\033[24m Maus:AUS  '
T0_BTN_EXIT=$'   \033[4mQ\033[24m Ende   '
T0_INFO_HELP="Hinweis: Tastenkombinationen und Bedienungshilfe umschalten"
T0_INFO_START="Hinweis: Assistent starten und OpenGNB-Netzwerk planen"
T0_INFO_LANG="Hinweis: Sprache wechseln [Aktuell: Deutsch] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="Hinweis: Mausverfolgung umschalten (M-Taste; AUS für Terminal-Kopie)"
T0_INFO_EXIT="Hinweis: Konfigurationsassistent beenden"

# Form 1 (route.conf)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="Knotenanzahl (2-254):"
T1_LBL_SUBNET="Virtuelles Subnetz:"
T1_LBL_MASK="Subnetzmaske (A/B/C):"
T1_INFO_NODES="Tipp: Für kleine Netze 2-5 Knoten empfohlen (IDs 1001, 1002, 1003...)"
T1_INFO_SUBNET="Tipp: Privates IP-Präfix (z.B. 10.1.0), Knoten erhalten .1, .2, .3..."
T1_INFO_MASK="Tipp: Standard-Netzmaske, z.B. 255.255.255.0 (C) oder 255.255.0.0 (B)"
T1_BTN_HELP=$'   \033[4mH\033[24milfe    '
T1_BTN_BACK=$'  \033[4mB\033[24m Zurück  '
T1_BTN_VI=$'  \033[4mV\033[24mi-Edit   '
T1_BTN_NEXT=$'  \033[4mN\033[24m Weiter  '
T1_BTN_EXIT=$'   \033[4mQ\033[24m Ende   '
T1_INFO_HELP="Hinweis: Tastenkombinationen und Bedienungshilfe umschalten"
T1_INFO_BACK="Hinweis: Zum vorherigen Schritt (Eingaben bleiben im Speicher)"
T1_INFO_VI="Hinweis: route.conf mit vi bearbeiten (net-to-net & Relay möglich)"
T1_INFO_NEXT="Hinweis: Subnetz prüfen und zur Adresskonfiguration wechseln"
T1_INFO_EXIT="Hinweis: Assistent beenden und ungespeicherte Eingaben verwerfen"
T1_ERR_NODES="Fehler: Knotenanzahl muss eine Ganzzahl zwischen 2 und 254 sein"
T1_ERR_SUBNET="Fehler: Subnetz muss 3 Oktette haben (z.B. 10.1.0, je 0-255)"
T1_ERR_MASK="Fehler: Ungültige Maske (z.B. 255.255.255.0 oder 255.255.0.0)"

# Form 2 (address.conf)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index-Knoten 1 (Prim):"
T2_LBL_IDX2="Index-Knoten 2 (Res.):"
T2_LBL_IDX3="Index-Knoten 3 (Res.):"
T2_INFO_IDX1="Tipp: Primärer Index als IP|Port oder IP/Port (z.B. 1.2.3.4|9001)"
T2_INFO_IDX2="Tipp: (Optional) Reserve-Index 2 als IP|Port oder IP/Port (IPv4/IPv6)"
T2_INFO_IDX3="Tipp: (Optional) Reserve-Index 3 als IP|Port oder IP/Port (IPv4/IPv6)"
T2_BTN_HELP=$'   \033[4mH\033[24milfe    '
T2_BTN_BACK=$'  \033[4mB\033[24m Zurück  '
T2_BTN_VI=$'  \033[4mV\033[24mi-Edit   '
T2_BTN_NEXT=$'  \033[4mN\033[24m Weiter  '
T2_BTN_EXIT=$'   \033[4mQ\033[24m Ende   '
T2_INFO_HELP="Hinweis: Tastenkombinationen und Bedienungshilfe umschalten"
T2_INFO_BACK="Hinweis: Zurück zu Knotenanzahl und Subnetz"
T2_INFO_VI="Hinweis: address.conf mit vi bearbeiten (IPv6 & mehrere Index-Knoten)"
T2_INFO_NEXT="Hinweis: Index-Adressen prüfen und zu node.conf wechseln"
T2_INFO_EXIT="Hinweis: Assistent beenden, ohne auf die Festplatte zu schreiben"
T2_ERR_IDX="Fehler: IP und Port mit | oder / trennen (z.B. 1.2.3.4|9001)"

# Form 3 (node.conf)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="Basis-UDP-Port (Base Port):"
T3_LBL_MTU="MTU-Paketgröße (MTU):"
T3_LBL_PASSCODE="Netzwerk-Passcode:"
T3_LBL_MULTI_SOCK="Multi-Socket-Erkennung:"
T3_LBL_UNIFIED_FWD="Unified Forwarding:"
T3_LBL_CRYPTO="Verschlüsselung (Crypto):"
T3_LBL_ZIP="Datenkompression (Zip):"
T3_INFO_PORT="Tipp: Basis-UDP-Port (Standard 9001), weitere Knoten 9002, 9003..."
T3_INFO_MTU="Tipp: Virtuelle TUN-MTU-Größe (Standard 1400, empfohlen 1280-1500)"
T3_INFO_PASSCODE="Tipp: 32-Bit-Hex-Passcode empfohlen (z.B. 0x1a2b3c4d); leer=Standard"
T3_INFO_MULTI_SOCK="Tipp: Parallele Sockets verbessern NAT-Traversal erheblich"
T3_INFO_UNIFIED_FWD="Tipp: Weiterleitung: auto(automatisch) / off(aus) / force(erzwungen)"
T3_INFO_CRYPTO="Tipp: Verschlüsselung: xor(leicht/schnell) / arc4 / none(Klartext)"
T3_INFO_ZIP="Tipp: Kompression: off(CPU sparen) / auto(adaptiv) / force(immer)"
T3_BTN_HELP=$'   \033[4mH\033[24milfe    '
T3_BTN_BACK=$'  \033[4mB\033[24m Zurück  '
T3_BTN_NEXT=$'  \033[4mN\033[24m Weiter  '
T3_BTN_EXIT=$'   \033[4mQ\033[24m Ende   '
T3_INFO_HELP="Hinweis: Tastenkombinationen und Bedienungshilfe umschalten"
T3_INFO_BACK="Hinweis: Zurück zur Bearbeitung von address.conf"
T3_INFO_NEXT="Hinweis: Knotenparameter übernehmen und zur Übersicht wechseln"
T3_INFO_EXIT="Hinweis: Assistent beenden und ungespeicherte Werte verwerfen"
T3_ERR_PORT="Fehler: Port muss eine Ganzzahl zwischen 1024 und 65535 sein"
T3_ERR_MTU="Fehler: MTU muss eine Ganzzahl zwischen 576 und 1500 sein"
T3_ERR_PASSCODE="Fehler: Passcode 1-8 Hex-Zeichen (z.B. 0x1a2b3c4d) oder leer"

# Form 4 (Uebersicht, Schluesselverwaltung & Ausgabe)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ Konfigurationsübersicht / Review Summary ]"
T4_LBL_ROUTE_INFO="Topologie (route.conf):"
T4_LBL_ADDR_INFO="Index-Adr (address.conf):"
T4_LBL_NODE_INFO="Parameter (node.conf):"
T4_LBL_KEYS_DIR="Schlüsselverzeichnis:"
T4_LBL_KEYS_STATUS="Schlüsselstatus:"
T4_LBL_KEYS_HINT="Aktion:"
T4_LBL_KEYS_BAK="Letzte Sicherung:"
T4_KEY_STAT_NONE="Keine Schlüssel gefunden (0 / %d Knoten)"
T4_KEY_STAT_LESS="Vorhanden: %d (%d/%d passend, %d fehlen)"
T4_KEY_STAT_MATCH="Bereit (%d / %d Knoten vollständig)"
T4_KEY_STAT_MORE="Vorhanden: %d (geplant %d, nutze erste %d)"
T4_KEY_HINT_NONE="Schlüssel oben ablegen oder [K:Neu] zum Erzeugen drücken"
T4_KEY_HINT_LESS="[A:Ergänzen] behält alte Schlüssel; [K:Neu] sichert & erstellt neu"
T4_KEY_HINT_READY="[G:Erzeugen] für Ausgabe oder [K:Neu] für Sicherung & Neuerstellung"
T4_BTN_HELP=$'   \033[4mH\033[24milfe    '
T4_BTN_BACK=$'  \033[4mB\033[24m Zurück  '
T4_BTN_KEY_CREATE=$' \033[4mK\033[24m:Neu Key  '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m:Neu Bau  '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m:Ergänzen '
T4_BTN_GEN=$' \033[4mG\033[24m:Erzeugen '
T4_BTN_EXIT=$'   \033[4mQ\033[24m Ende   '
T4_INFO_HELP="Hinweis: Tastenkombinationen und Bedienungshilfe umschalten"
T4_INFO_BACK="Hinweis: Zurück zu den node.conf-Parametern"
T4_INFO_KEY_CREATE="Hinweis: Neue Schlüssel für alle Knoten in <CONF>/staging/keys/"
T4_INFO_KEY_REBUILD="Hinweis: Alte Schlüssel mit Zeitstempel sichern, dann neu erzeugen"
T4_INFO_KEY_FILL="Hinweis: Alte Schlüssel behalten, nur fehlende Knoten ergänzen"
T4_INFO_GEN="Hinweis: Schlüssel prüfen, Knotenpakete & OpenGNB_DEPLOY.md erstellen"
T4_INFO_EXIT="Hinweis: Beenden (zeigt nach Ausgabe die vollständigen Pfade an)"
T4_ERR_NO_KEYS="Keine Keys (0/%d): in <CONF>/staging/keys/ kopieren oder K"
T4_ERR_LESS_KEYS="Keys fehlen (%d/%d, -%d): kopieren, A ergänzen oder K neu"
T4_ERR_NO_CRYPTO="gnb_crypto nicht gefunden: bauen oder GNB_BIN_DIR setzen"
T4_ERR_KEY_FAIL="Schlüsselerzeugung fehlgeschlagen: gnb_crypto/Rechte prüfen"
T4_MSG_KEY_CREATED="%d Schlüsselpaar(e) in <CONF>/staging/keys/ erstellt"
T4_MSG_KEY_REBUILT="Backup: %s (%d Keys neu)"
T4_MSG_KEY_FILLED="Alte Keys behalten; %d fehlende Schlüssel ergänzt"
T4_OUTPUT_NODES=">> [OK] Ausgabe: <CONF>/1001~%d/ & OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="Fertig! Vollständige Pfade werden nach dem Beenden angezeigt."
T4_PROG_KEY="Erzeuge Schlüssel: node %d (%d/%d)..."
T4_PROG_NODE="Erzeuge Konfiguration: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[SICHERHEIT] <CONF>/staging/ enthält alle Privatschlüssel. Sichern!"
T_EXIT_SEC_TITLE="[SICHERHEITSHINWEIS]"
T_EXIT_SEC_LINE1="%s/staging/ enthält ALLE privaten Knotenschlüssel (inkl. Sicherungen)."
T_EXIT_SEC_LINE2="Nach dem Verteilen offline sichern oder löschen; niemals in Git einchecken."
