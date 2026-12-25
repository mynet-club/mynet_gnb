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

# gnb_config/i18n/en.sh - OpenGNB TUI Language Pack (en)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="en"
LANG_SHORT="[L:EN]"
LANG_LABEL="English"

# Global navigation hint
T_NAV_BAR=""
T_HELP_POPUP="Tab/Arrows:Move  Enter:Exec  Esc:Unfocus  (Mouse OK)"

# Form 0
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [Stage 1]: Nodes send UDP probes to Index for NAT discovery"
T0_STAGE2_CAP=">> [Stage 2]: Index exchanges endpoints; nodes punch UDP holes"
T0_STAGE3_CAP=">> [Stage 3]: Direct P2P connected! Full wire-speed, lowest latency"
T0_BTN_HELP=$'    \033[4mH\033[24melp    '
T0_BTN_START=$'   \033[4mS\033[24mtart    '
T0_BTN_LANG=$'  \033[4mL\033[24manguage  '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m Mouse:ON  '
T0_BTN_MOUSE_OFF=$' \033[4mM\033[24m Mouse:OFF  '
T0_BTN_EXIT=$'    \033[4mQ\033[24muit    '
T0_INFO_HELP="Tip: Toggle keyboard shortcuts and operational help"
T0_INFO_START="Tip: Start wizard to configure OpenGNB peer network"
T0_INFO_LANG="Tip: Switch UI language [Now: English] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="Tip: Toggle terminal mouse tracking (press M; OFF for native copy)"
T0_INFO_EXIT="Tip: Exit wizard program"

# Form 1
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="Total Nodes (2-254):"
T1_LBL_SUBNET="Virtual Subnet:"
T1_LBL_MASK="Subnet Netmask:"
T1_INFO_NODES="Tip: 2-5 nodes recommended. Node IDs auto-assigned: 1001, 1002, 1003..."
T1_INFO_SUBNET="Tip: Virtual IP prefix (e.g. 10.1.0); nodes assigned .1, .2, .3..."
T1_INFO_MASK="Tip: Standard netmask, e.g. 255.255.255.0 (C) or 255.255.0.0 (B)"
T1_BTN_HELP=$'    \033[4mH\033[24melp    '
T1_BTN_BACK=$'    \033[4mB\033[24mack    '
T1_BTN_VI=$'  \033[4mV\033[24mi Edit   '
T1_BTN_NEXT=$'    \033[4mN\033[24mext    '
T1_BTN_EXIT=$'    \033[4mQ\033[24muit    '
T1_INFO_HELP="Tip: Toggle keyboard shortcuts and operational help"
T1_INFO_BACK="Tip: Return to previous step, inputs kept in memory"
T1_INFO_VI="Tip: Launch vi to edit route.conf (supports net-to-net & relay)"
T1_INFO_NEXT="Tip: Validate subnet plan and proceed to address setup"
T1_INFO_EXIT="Tip: Exit wizard and discard unsaved inputs"
T1_ERR_NODES="Error: Node count must be an integer between 2 and 254"
T1_ERR_SUBNET="Error: Subnet must be 3 octets (e.g. 10.1.0)"
T1_ERR_MASK="Error: Netmask is invalid (e.g. 255.255.255.0)"

# Form 2
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index Node 1 (Primary):"
T2_LBL_IDX2="Index Node 2 (Backup):"
T2_LBL_IDX3="Index Node 3 (Backup):"
T2_INFO_IDX1="Tip: Enter Primary Index IP|port or IP/port (e.g. 1.2.3.4|9001, IPv6 OK)"
T2_INFO_IDX2="Tip: (Optional) Backup Index 2 IP|port or IP/port (IPv4 / IPv6 OK)"
T2_INFO_IDX3="Tip: (Optional) Backup Index 3 IP|port or IP/port (IPv4 / IPv6 OK)"
T2_BTN_HELP=$'    \033[4mH\033[24melp    '
T2_BTN_BACK=$'    \033[4mB\033[24mack    '
T2_BTN_VI=$'  \033[4mV\033[24mi Edit   '
T2_BTN_NEXT=$'    \033[4mN\033[24mext    '
T2_BTN_EXIT=$'    \033[4mQ\033[24muit    '
T2_INFO_HELP="Tip: Toggle keyboard shortcuts and operational help"
T2_INFO_BACK="Tip: Back to previous step to adjust nodes or subnet"
T2_INFO_VI="Tip: Launch vi to edit address.conf (supports IPv6 & multi-index)"
T2_INFO_NEXT="Tip: Validate addresses and advance to node parameters (node.conf)"
T2_INFO_EXIT="Tip: Exit wizard without writing to disk"
T2_ERR_IDX="Error: Separate IP and port with | or / (e.g. 1.2.3.4|9001)"

# Form 3
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="Base Listen Port:"
T3_LBL_MTU="Packet MTU Size:"
T3_LBL_PASSCODE="Network Passcode:"
T3_LBL_MULTI_SOCK="Multi-Socket Probing:"
T3_LBL_UNIFIED_FWD="Unified Forwarding:"
T3_LBL_CRYPTO="Crypto Algorithm:"
T3_LBL_ZIP="Data Compression:"
T3_INFO_PORT="Tip: Base UDP listen port (default 9001); peers use 9002, 9003..."
T3_INFO_MTU="Tip: Virtual TUN MTU size (default 1400, recommended 1280 - 1500)"
T3_INFO_PASSCODE="Tip: Set a unique 32-bit hex passcode (e.g. 0x1a2b3c4d); empty=default"
T3_INFO_MULTI_SOCK="Tip: Parallel multi-socket probing improves NAT traversal success"
T3_INFO_UNIFIED_FWD="Tip: Relay mode: auto(assisted) / off(disabled) / force(forced relay)"
T3_INFO_CRYPTO="Tip: Peer transmission cipher: xor(lightweight) / arc4 / none(plaintext)"
T3_INFO_ZIP="Tip: Compression: off(save CPU) / auto(adaptive) / force(always on)"
T3_BTN_HELP=$'    \033[4mH\033[24melp    '
T3_BTN_BACK=$'    \033[4mB\033[24mack    '
T3_BTN_NEXT=$'    \033[4mN\033[24mext    '
T3_BTN_EXIT=$'    \033[4mQ\033[24muit    '
T3_INFO_HELP="Tip: Toggle keyboard shortcuts and operational help"
T3_INFO_BACK="Tip: Return to previous step to modify address.conf"
T3_INFO_NEXT="Tip: Save node settings and proceed to review & commit"
T3_INFO_EXIT="Tip: Exit wizard"
T3_ERR_PORT="Error: Port must be an integer between 1024 and 65535"
T3_ERR_MTU="Error: MTU must be an integer between 576 and 1500"
T3_ERR_PASSCODE="Error: Passcode must be 1-8 hex digits (e.g. 0x1a2b3c4d) or empty"

# Form 4
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ Configuration Review & Summary ]"
T4_LBL_ROUTE_INFO="Topology (route.conf):"
T4_LBL_ADDR_INFO="Index Addr (address.conf):"
T4_LBL_NODE_INFO="Node Conf (node.conf):"
T4_LBL_KEYS_DIR="Keys Dir:"
T4_LBL_KEYS_STATUS="Keys Status:"
T4_LBL_KEYS_HINT="Action:"
T4_LBL_KEYS_BAK="Last Backup:"
T4_KEY_STAT_NONE="No keys found (0 / %d nodes)"
T4_KEY_STAT_LESS="Found %d (matched %d/%d, missing %d)"
T4_KEY_STAT_MATCH="Ready (%d / %d nodes matched)"
T4_KEY_STAT_MORE="Found %d (planned %d nodes, using first %d)"
T4_KEY_HINT_NONE="Import existing keys to above dir, or press [K:New Keys] to create"
T4_KEY_HINT_LESS="Press [A:Add Keys] to keep existing; [K:Rebuild] backs up & recreates"
T4_KEY_HINT_READY="Press [G] to generate with current keys, or [K] to backup & rebuild"
T4_BTN_HELP=$'    \033[4mH\033[24melp    '
T4_BTN_BACK=$'    \033[4mB\033[24mack    '
T4_BTN_KEY_CREATE=$' \033[4mK\033[24m:New Keys '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m:Rebuild  '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m:Add Keys '
T4_BTN_GEN=$'  \033[4mG\033[24menerate  '
T4_BTN_EXIT=$'    \033[4mQ\033[24muit    '
T4_INFO_HELP="Tip: Toggle keyboard shortcuts and operational help"
T4_INFO_BACK="Tip: Back to previous step to adjust node parameters"
T4_INFO_KEY_CREATE="Tip: Create fresh keys for all planned nodes in <CONF>/staging/keys/"
T4_INFO_KEY_REBUILD="Tip: Backup existing keys to timestamped dir, then create fresh keys"
T4_INFO_KEY_FILL="Tip: Keep existing keys intact and generate only missing node keys"
T4_INFO_GEN="Tip: Re-scan keys dir and output node packs + OpenGNB_DEPLOY.md"
T4_INFO_EXIT="Tip: Exit wizard (prints full output paths if generated)"
T4_ERR_NO_KEYS="No keys (0/%d): import to <CONF>/staging/keys/ or press K"
T4_ERR_LESS_KEYS="Need keys (%d/%d, -%d): import, press A or K"
T4_ERR_NO_CRYPTO="gnb_crypto not found: build OpenGNB or set GNB_BIN_DIR=<dir>"
T4_ERR_KEY_FAIL="Key generation failed: check gnb_crypto and dir permissions"
T4_MSG_KEY_CREATED="Created %d key pair(s) in <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="Backup: %s (%d keys rebuilt)"
T4_MSG_KEY_FILLED="Kept existing keys; added %d missing key pair(s)"
T4_OUTPUT_NODES=">> [OK] Output: <CONF>/1001~%d/ & OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="Done! Full output paths will be printed after exit."
T4_PROG_KEY="Creating key: node %d (%d/%d)..."
T4_PROG_NODE="Generating config: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[SECURITY] <CONF>/staging/ holds all private keys. Safeguard/clean!"
T_EXIT_SEC_TITLE="[SECURITY NOTICE]"
T_EXIT_SEC_LINE1="%s/staging/ holds ALL node private keys (and any timestamped backups)."
T_EXIT_SEC_LINE2="After distributing node packs, move it to safe offline storage or remove it; never commit to Git."
