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

# gnb_deploy_doc.sh - OpenGNB Deployment Guide Generator (OpenGNB_DEPLOY.md)
# Languages (9): en, de, es, fr, it, ja, ko, zh_CN, zh_TW
# Supports macOS (Bash 3.2+), Linux, *BSD, and Windows.

# 生成实用部署文档 <conf_dir>/OpenGNB_DEPLOY.md (自动跟随 CURRENT_LANG)
gnb_generate_deploy_doc() {
    local conf_dir="${1:-${GNB_CONF_DIR:-${PWD}/conf}}"
    local doc_file="${conf_dir}/OpenGNB_DEPLOY.md"

    local n_count="${GNB_CFG_NODE_NUM:-3}"
    local subnet="${GNB_CFG_SUBNET:-10.1.0}"
    local mask="${GNB_CFG_MASK:-255.255.255.0}"
    local idx1="${GNB_CFG_IDX1:-}"
    local idx2="${GNB_CFG_IDX2:-}"
    local idx3="${GNB_CFG_IDX3:-}"
    local base_port="${GNB_CFG_LISTEN_BASE:-9001}"
    local mtu="${GNB_CFG_MTU:-1400}"
    local passcode_disp="${GNB_CFG_PASSCODE:-default}"
    local multi_sock="${GNB_CFG_MULTI_SOCKET:-on}"
    local unified_fwd="${GNB_CFG_UNIFIED_FWD:-auto}"
    local crypto="${GNB_CFG_CRYPTO:-xor}"
    local zip="${GNB_CFG_ZIP:-off}"
    local gen_time
    gen_time="$(date '+%Y-%m-%d %H:%M:%S')"
    local max_id=$(( 1000 + n_count ))

    local idx_summary=""
    local v
    for v in "$idx1" "$idx2" "$idx3"; do
        if [ -n "$v" ]; then
            if [ -n "$idx_summary" ]; then
                idx_summary="${idx_summary}, ${v}"
            else
                idx_summary="${v}"
            fi
        fi
    done
    [ -z "$idx_summary" ] && idx_summary="(none)"

    local lang="${CURRENT_LANG:-en}"
    local i nodeid port role

    case "$lang" in
        zh_TW*|zh_HK*|zh_MO*|ZH_TW*|ZH_HK*|ZH_MO*|zh-TW*|zh-HK*|zh-Hant*|tw|TW|hk|HK)
            {
                cat <<EOF
# OpenGNB 網路部署指南

> 產生時間：\`${gen_time}\`<br>
> 設定目錄：\`${conf_dir}\`

## 1. 本次網路規劃總覽

| 項目 | 參數值 |
| :--- | :--- |
| 規劃節點數 | ${n_count}（\`1001/\` ~ \`${max_id}/\`） |
| 虛擬私網網段 | \`${subnet}.x\` / \`${mask}\` |
| Index 尋址位址 | \`${idx_summary}\` |
| 起始監聽連接埠 | UDP \`${base_port}\`（依序遞增） |
| 節點執行參數 | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. 節點分配清單

| NodeID | 虛擬私網 IP | UDP 監聽連接埠 | 角色 | 設定包目錄 |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index 節點"
                    else
                        role="Peer 節點"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. 快速部署步驟

### 步驟 1：分發各節點獨立設定包
將對應的 \`<ID>/\` 目錄及目標平台編譯好的 \`gnb\`、\`gnb_ctl\` 上傳至各台目標主機（切勿將某節點的 \`security/*.private\` 分發給其他節點，並保持權限 \`600\`）：

\`\`\`bash
# 以節點 1001 為例（其餘節點將 1001 替換為對應編號）
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### 步驟 2：防火牆與連接埠放行
- **Index 節點（\`1001\`）**：需在公網伺服器防火牆 / 安全群組放行入站 **UDP \`${base_port}\`**；
- **Peer 節點（\`1002\` ~ \`${max_id}\`）**：需允許 UDP 出站存取 Index 節點；如節點本身具備公網 IP，亦可放行對應 UDP 連接埠。
- 若產生時未填寫 Index 位址，請先編輯各 Peer 節點的 \`address.conf\` 填入真實公網 \`IP|連接埠\`。

### 步驟 3：啟動節點
首次驗證建議前景加 \`-V\` 觀察日誌，確認正常後改用 \`-d\` 背景守護執行（需要 \`root\` / 管理員權限建立虛擬網卡）：

\`\`\`bash
# 前景偵錯啟動（以節點 1001 為例）
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# 背景守護行程啟動
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### 步驟 4：檢查狀態與連通性驗證
\`\`\`bash
# 檢視共享記憶體控制區塊中的節點連線狀態（出現 Direct Point to Point 表示 P2P 直連成功）
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# 僅列出已直連的線上對端
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# 在節點 1002 上測試連通節點 1001
ping -c 4 ${subnet}.1
\`\`\`

## 4. 金鑰安全與後續擴容
- 全網母版與公私鑰保存在 \`${conf_dir}/staging/keys/\`，**請妥善離線備份，切勿提交至公開 Git 儲存庫**。
- 後續增加節點時，請保留 \`staging/keys/\` 目錄，在設定精靈 Step 4 中使用 **[A 補齊金鑰]** 僅產生新增節點金鑰，避免重新分發既有節點的私鑰與公鑰。
EOF
            } > "$doc_file"
            ;;

        zh*|ZH*|cn|CN)
            {
                cat <<EOF
# OpenGNB 网络部署指南

> 生成时间：\`${gen_time}\`<br>
> 配置目录：\`${conf_dir}\`

## 1. 本次网络规划总览

| 项目 | 参数值 |
| :--- | :--- |
| 规划节点数 | ${n_count}（\`1001/\` ~ \`${max_id}/\`） |
| 虚拟私网网段 | \`${subnet}.x\` / \`${mask}\` |
| Index 寻址地址 | \`${idx_summary}\` |
| 起始监听端口 | UDP \`${base_port}\`（依次递增） |
| 节点运行参数 | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. 节点分配清单

| NodeID | 虚拟私网 IP | UDP 监听端口 | 角色 | 配置包目录 |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index 节点"
                    else
                        role="Peer 节点"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. 快速部署步骤

### 步骤 1：分发各节点独立配置包
将对应的 \`<ID>/\` 目录及目标平台编译好的 \`gnb\`、\`gnb_ctl\` 上传至各台目标主机（切勿将某节点的 \`security/*.private\` 分发给其他节点，并保持权限 \`600\`）：

\`\`\`bash
# 以节点 1001 为例（其余节点将 1001 替换为对应编号）
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### 步骤 2：防火墙与端口放行
- **Index 节点（\`1001\`）**：需在公网服务器防火墙 / 安全组放行入站 **UDP \`${base_port}\`**；
- **Peer 节点（\`1002\` ~ \`${max_id}\`）**：需允许 UDP 出站访问 Index 节点；如节点本身有公网 IP，也可放行对应 UDP 端口。
- 若生成时未填写 Index 地址，请先编辑各 Peer 节点的 \`address.conf\` 填入真实公网 \`IP|端口\`。

### 步骤 3：启动节点
首次验证建议前台加 \`-V\` 观察日志，确认正常后改用 \`-d\` 后台守护运行（需要 \`root\` / 管理员权限创建虚拟网卡）：

\`\`\`bash
# 前台调试启动（以节点 1001 为例）
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# 后台守护进程启动
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### 步骤 4：检查状态与连通性验证
\`\`\`bash
# 查看共享内存控制块中的节点连接状态（出现 Direct Point to Point 表示 P2P 直连成功）
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# 仅列出已直连的在线对端
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# 在节点 1002 上测试连通节点 1001
ping -c 4 ${subnet}.1
\`\`\`

## 4. 密钥安全与后续扩容
- 全网母版与公私钥保存在 \`${conf_dir}/staging/keys/\`，**请妥善离线备份，切勿提交到公开 Git 仓库**。
- 后续增加节点时，请保留 \`staging/keys/\` 目录，在向导 Step 4 中使用 **[A 补齐密钥]** 仅生成新增节点密钥，避免重新分发已有节点的私钥与公钥。
EOF
            } > "$doc_file"
            ;;

        de*|DE*)
            {
                cat <<EOF
# OpenGNB Bereitstellungsanleitung

> Erstellt am: \`${gen_time}\`<br>
> Konfigurationsverzeichnis: \`${conf_dir}\`

## 1. Netzwerkübersicht

| Eintrag | Wert |
| :--- | :--- |
| Knotenanzahl | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| Virtuelles Subnetz | \`${subnet}.x\` / \`${mask}\` |
| Index-Adressen | \`${idx_summary}\` |
| Basis-UDP-Port | UDP \`${base_port}\` (fortlaufend pro Knoten) |
| Knotenparameter | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. Knotenzuweisung

| NodeID | Virtuelle IP | UDP-Port | Rolle | Paketverzeichnis |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index-Knoten"
                    else
                        role="Peer-Knoten"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. Schnellbereitstellung

### Schritt 1: Knotenpakete verteilen
Kopieren Sie das jeweilige Verzeichnis \`<ID>/\` zusammen mit den für die Zielplattform kompilierten Binärdateien \`gnb\` und \`gnb_ctl\` auf den zugehörigen Host (geben Sie \`security/*.private\` niemals an andere Knoten weiter und behalten Sie Berechtigung \`600\` bei):

\`\`\`bash
# Beispiel für Knoten 1001 (für andere Knoten 1001 entsprechend ersetzen)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### Schritt 2: Firewall und UDP-Ports
- **Index-Knoten (\`1001\`)**: Eingehenden **UDP-Port \`${base_port}\`** in der Firewall / Sicherheitsgruppe des öffentlichen Servers freigeben.
- **Peer-Knoten (\`1002\` ~ \`${max_id}\`)**: Ausgehenden UDP-Verkehr zum Index-Knoten erlauben. Falls keine Index-Adresse angegeben wurde, zuerst \`address.conf\` auf jedem Peer-Knoten ergänzen.

### Schritt 3: Knoten starten
Zur ersten Prüfung im Vordergrund mit \`-V\` starten, danach im Hintergrund als Daemon mit \`-d\` ausführen (erfordert \`root\`- bzw. Administratorrechte für das TUN-Gerät):

\`\`\`bash
# Vordergrund-Start zur Diagnose (Beispiel: Knoten 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# Hintergrund-Start als Daemon
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### Schritt 4: Status und Erreichbarkeit prüfen
\`\`\`bash
# Verbindungsstatus über Shared-Memory-Map prüfen ("Direct Point to Point" zeigt direkte P2P-Verbindung an)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# Nur direkt verbundene Online-Peers anzeigen
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# Verbindung von Knoten 1002 zu Knoten 1001 testen
ping -c 4 ${subnet}.1
\`\`\`

## 4. Schlüsselsicherheit und Erweiterung
- Alle Masterschlüssel liegen in \`${conf_dir}/staging/keys/\`. **Bewahren Sie private Schlüssel sicher offline auf und übertragen Sie sie niemals in öffentliche Git-Repositories.**
- Zum späteren Hinzufügen weiterer Knoten behalten Sie \`staging/keys/\` bei und verwenden Sie in Step 4 **[A:Ergänzen]**, damit bestehende Knotenschlüssel unverändert bleiben.
EOF
            } > "$doc_file"
            ;;

        es*|ES*)
            {
                cat <<EOF
# Guía de despliegue de OpenGNB

> Generado el: \`${gen_time}\`<br>
> Directorio de configuración: \`${conf_dir}\`

## 1. Resumen de red

| Concepto | Valor |
| :--- | :--- |
| Total de nodos | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| Subred virtual | \`${subnet}.x\` / \`${mask}\` |
| Direcciones Index | \`${idx_summary}\` |
| Puerto base UDP | UDP \`${base_port}\` (incremental por nodo) |
| Parámetros del nodo | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. Tabla de asignación de nodos

| NodeID | IP virtual | Puerto UDP | Rol | Directorio |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Nodo Index"
                    else
                        role="Nodo Peer"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. Pasos rápidos de despliegue

### Paso 1: Distribuir paquetes por nodo
Copie cada directorio \`<ID>/\` junto con los binarios \`gnb\` y \`gnb_ctl\` compilados para la plataforma de destino en el host correspondiente (nunca comparta \`security/*.private\` entre nodos y mantenga permisos \`600\`):

\`\`\`bash
# Ejemplo para el nodo 1001 (reemplace 1001 para los demás nodos)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### Paso 2: Cortafuegos y puertos UDP
- **Nodo Index (\`1001\`)**: Permita tráfico entrante **UDP \`${base_port}\`** en el cortafuegos o grupo de seguridad del servidor público.
- **Nodos Peer (\`1002\` ~ \`${max_id}\`)**: Permita tráfico UDP saliente hacia el nodo Index. Si la dirección Index se dejó vacía, edite \`address.conf\` en cada nodo Peer antes de iniciar.

### Paso 3: Iniciar los nodos
Inicie primero en primer plano con \`-V\` para comprobar los registros y luego use \`-d\` en modo demonio (requiere privilegios de \`root\` / administrador para la interfaz TUN):

\`\`\`bash
# Ejecución en primer plano para diagnóstico (ejemplo: nodo 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# Ejecución en segundo plano (demonio)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### Paso 4: Verificar estado y conectividad
\`\`\`bash
# Consultar estado de pares en memoria compartida ("Direct Point to Point" indica enlace P2P directo)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# Mostrar únicamente pares directos en línea
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# Probar conectividad del nodo 1002 al nodo 1001
ping -c 4 ${subnet}.1
\`\`\`

## 4. Seguridad de claves y ampliación
- Las claves maestras se guardan en \`${conf_dir}/staging/keys/\`. **Conserve las claves privadas fuera de línea y nunca las publique en repositorios Git.**
- Para añadir nodos más adelante, conserve \`staging/keys/\` y utilice **[A:Añadir]** en el paso 4 para generar solo las claves faltantes sin modificar las existentes.
EOF
            } > "$doc_file"
            ;;

        fr*|FR*)
            {
                cat <<EOF
# Guide de déploiement OpenGNB

> Généré le : \`${gen_time}\`<br>
> Répertoire de configuration : \`${conf_dir}\`

## 1. Synthèse du réseau

| Élément | Valeur |
| :--- | :--- |
| Nombre de nœuds | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| Sous-réseau virtuel | \`${subnet}.x\` / \`${mask}\` |
| Adresses Index | \`${idx_summary}\` |
| Port UDP de base | UDP \`${base_port}\` (incrémenté par nœud) |
| Paramètres des nœuds | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. Table d'attribution des nœuds

| NodeID | IP virtuelle | Port UDP | Rôle | Répertoire |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Nœud Index"
                    else
                        role="Nœud Peer"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. Étapes de déploiement rapide

### Étape 1 : Distribuer les paquets de chaque nœud
Copiez chaque répertoire \`<ID>/\` ainsi que les binaires \`gnb\` et \`gnb_ctl\` compilés pour la plateforme cible sur l'hôte correspondant (ne partagez jamais \`security/*.private\` entre nœuds et conservez les permissions \`600\`) :

\`\`\`bash
# Exemple pour le nœud 1001 (remplacez 1001 pour les autres nœuds)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### Étape 2 : Pare-feu et ports UDP
- **Nœud Index (\`1001\`)** : Autorisez le trafic entrant **UDP \`${base_port}\`** sur le pare-feu ou le groupe de sécurité du serveur public.
- **Nœuds Peer (\`1002\` ~ \`${max_id}\`)** : Autorisez le trafic UDP sortant vers le nœud Index. Si l'adresse Index a été laissée vide, complétez \`address.conf\` sur chaque nœud Peer avant le démarrage.

### Étape 3 : Démarrer les nœuds
Lancez d'abord au premier plan avec \`-V\` pour vérifier les journaux, puis passez en démon avec \`-d\` (nécessite les privilèges \`root\` / administrateur pour l'interface TUN) :

\`\`\`bash
# Démarrage au premier plan pour diagnostic (exemple : nœud 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# Démarrage en arrière-plan (démon)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### Étape 4 : Vérifier l'état et la connectivité
\`\`\`bash
# Consulter l'état des pairs via la mémoire partagée ("Direct Point to Point" confirme le lien P2P direct)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# Afficher uniquement les pairs directs en ligne
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# Tester la connectivité du nœud 1002 vers le nœud 1001
ping -c 4 ${subnet}.1
\`\`\`

## 4. Sécurité des clés et extension
- Les clés maîtresses sont stockées dans \`${conf_dir}/staging/keys/\`. **Archivez les clés privées hors ligne et ne les publiez jamais dans un dépôt Git.**
- Pour ajouter des nœuds ultérieurement, conservez \`staging/keys/\` et utilisez **[A:Ajouter]** à l'étape 4 afin de ne générer que les clés manquantes sans altérer les clés existantes.
EOF
            } > "$doc_file"
            ;;

        it*|IT*)
            {
                cat <<EOF
# Guida alla distribuzione di OpenGNB

> Generato il: \`${gen_time}\`<br>
> Directory di configurazione: \`${conf_dir}\`

## 1. Riepilogo della rete

| Voce | Valore |
| :--- | :--- |
| Numero di nodi | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| Sottorete virtuale | \`${subnet}.x\` / \`${mask}\` |
| Indirizzi Index | \`${idx_summary}\` |
| Porta UDP base | UDP \`${base_port}\` (incrementata per nodo) |
| Parametri dei nodi | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. Tabella di assegnazione dei nodi

| NodeID | IP virtuale | Porta UDP | Ruolo | Directory |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Nodo Index"
                    else
                        role="Nodo Peer"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. Passaggi rapidi di distribuzione

### Passaggio 1: Distribuire i pacchetti dei nodi
Copia ciascuna directory \`<ID>/\` insieme ai binari \`gnb\` e \`gnb_ctl\` compilati per la piattaforma di destinazione sull'host corrispondente (non condividere mai \`security/*.private\` tra nodi diversi e mantieni i permessi \`600\`):

\`\`\`bash
# Esempio per il nodo 1001 (sostituire 1001 per gli altri nodi)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### Passaggio 2: Firewall e porte UDP
- **Nodo Index (\`1001\`)**: Consenti traffico in ingresso **UDP \`${base_port}\`** nel firewall o gruppo di sicurezza del server pubblico.
- **Nodi Peer (\`1002\` ~ \`${max_id}\`)**: Consenti traffico UDP in uscita verso il nodo Index. Se l'indirizzo Index non è stato compilato, aggiorna \`address.conf\` su ciascun nodo Peer prima dell'avvio.

### Passaggio 3: Avviare i nodi
Avvia inizialmente in primo piano con \`-V\` per verificare i log, quindi passa in modalità demone con \`-d\` (richiede privilegi \`root\` / amministratore per l'interfaccia TUN):

\`\`\`bash
# Avvio in primo piano per diagnostica (esempio: nodo 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# Avvio in background come demone
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### Passaggio 4: Verificare stato e connettività
\`\`\`bash
# Verifica lo stato dei peer tramite memoria condivisa ("Direct Point to Point" indica connessione P2P diretta)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# Mostra solo i peer diretti online
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# Verifica la raggiungibilità dal nodo 1002 al nodo 1001
ping -c 4 ${subnet}.1
\`\`\`

## 4. Sicurezza delle chiavi ed espansione
- Le chiavi master sono salvate in \`${conf_dir}/staging/keys/\`. **Conserva le chiavi private offline e non caricarle mai su repository Git pubblici.**
- Per aggiungere altri nodi in seguito, mantieni intatta la directory \`staging/keys/\` e usa **[A:Aggiungi]** nello Step 4 per generare solo le chiavi mancanti.
EOF
            } > "$doc_file"
            ;;

        ja*|JA*)
            {
                cat <<EOF
# OpenGNB ネットワーク配備ガイド

> 生成日時: \`${gen_time}\`<br>
> 設定ディレクトリ: \`${conf_dir}\`

## 1. ネットワーク構成概要

| 項目 | 設定値 |
| :--- | :--- |
| ノード数 | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| 仮想サブネット | \`${subnet}.x\` / \`${mask}\` |
| Index アドレス | \`${idx_summary}\` |
| 開始待受ポート | UDP \`${base_port}\` (連番割当) |
| ノード設定 | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. ノード割当一覧

| NodeID | 仮想 IP | UDP ポート | 役割 | 設定ディレクトリ |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index ノード"
                    else
                        role="Peer ノード"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. 配備手順

### 手順 1: 各ノード用設定パッケージの配布
対応する \`<ID>/\` フォルダと対象環境向け \`gnb\`・\`gnb_ctl\` を各ホストへ配置します（\`security/*.private\` は他ノードへ配布せず、権限 \`600\` を維持してください）：

\`\`\`bash
# 例: ノード 1001
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### 手順 2: ファイアウォール設定
- **Index ノード (\`1001\`)**: 公開サーバーのファイアウォールで **UDP \`${base_port}\`** の受信を許可してください。
- **Peer ノード (\`1002\` ~ \`${max_id}\`)**: Index ノードへの UDP 送信を許可してください。Index 未設定の場合は各 Peer の \`address.conf\` を編集してください。

### 手順 3: ノード起動
初回は \`-V\` でフォアグラウンド確認し、問題なければ \`-d\` でデーモン起動します（\`root\` 権限が必要）：

\`\`\`bash
# デバッグ起動 (例: 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# デーモン起動
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### 手順 4: 接続確認
\`\`\`bash
# ノード接続状態を確認 (Direct Point to Point で P2P 直結完了)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# 直結オンラインノードのみ表示
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# ノード 1002 から 1001 へ疎通確認
ping -c 4 ${subnet}.1
\`\`\`

## 4. 鍵管理とノード増設
- マスター鍵は \`${conf_dir}/staging/keys/\` に保存されています。**公開リポジトリへ絶対にコミットしないでください。**
- ノードを増設する際は \`staging/keys/\` を保持したまま Step 4 の **[A 鍵を補完]** を使用すると、既存鍵を壊さずに追加分のみ生成できます。
EOF
            } > "$doc_file"
            ;;

        ko*|KO*)
            {
                cat <<EOF
# OpenGNB 네트워크 배포 가이드

> 생성 일시: \`${gen_time}\`<br>
> 설정 디렉터리: \`${conf_dir}\`

## 1. 네트워크 구성 요약

| 항목 | 설정값 |
| :--- | :--- |
| 총 노드 수 | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| 가상 서브넷 | \`${subnet}.x\` / \`${mask}\` |
| Index 주소 | \`${idx_summary}\` |
| 기준 수신 포트 | UDP \`${base_port}\` (노드별 순차 증가) |
| 노드 매개변수 | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. 노드 할당 목록

| NodeID | 가상 IP | UDP 포트 | 역할 | 설정 디렉터리 |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index 노드"
                    else
                        role="Peer 노드"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. 빠른 배포 절차

### 단계 1: 노드별 설정 패키지 배포
해당하는 \`<ID>/\` 디렉터리와 대상 플랫폼용 \`gnb\`, \`gnb_ctl\` 바이너리를 각 호스트로 복사합니다 (\`security/*.private\` 파일은 다른 노드에 공유하지 말고 권한 \`600\`을 유지하세요):

\`\`\`bash
# 예: 노드 1001 (나머지 노드는 1001을 해당 번호로 변경)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### 단계 2: 방화벽 및 UDP 포트 설정
- **Index 노드 (\`1001\`)**: 공용 서버 방화벽 / 보안 그룹에서 인바운드 **UDP \`${base_port}\`** 포트를 허용합니다.
- **Peer 노드 (\`1002\` ~ \`${max_id}\`)**: Index 노드로의 아웃바운드 UDP 통신을 허용합니다. 생성 시 Index 주소를 비워 둔 경우 각 Peer 노드의 \`address.conf\`를 먼저 편집하세요.

### 단계 3: 노드 실행
최초 검증 시 \`-V\` 옵션으로 포그라운드 로그를 확인한 뒤, 정상 동작하면 \`-d\` 데몬 모드로 실행합니다 (가상 TUN 인터페이스 생성을 위해 \`root\` / 관리자 권한 필요):

\`\`\`bash
# 포그라운드 디버그 실행 (예: 노드 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# 백그라운드 데몬 실행
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### 단계 4: 연결 상태 및 통신 확인
\`\`\`bash
# 공유 메모리 제어 블록에서 피어 상태 확인 ("Direct Point to Point" 표시 시 P2P 직결 완료)
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# 직결 온라인 피어만 표시
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# 노드 1002에서 노드 1001로 통신 확인
ping -c 4 ${subnet}.1
\`\`\`

## 4. 키 보안 및 노드 확장
- 전체 마스터 키는 \`${conf_dir}/staging/keys/\`에 보관됩니다. **개인키는 오프라인에 안전하게 백업하고 공개 Git 저장소에 절대 올리지 마세요.**
- 추후 노드를 추가할 때는 \`staging/keys/\`를 유지한 상태에서 Step 4의 **[A 키보완]**을 사용하면 기존 노드 키를 유지한 채 신규 노드 키만 생성할 수 있습니다.
EOF
            } > "$doc_file"
            ;;

        *)
            {
                cat <<EOF
# OpenGNB Deployment Guide

> Generated at: \`${gen_time}\`<br>
> Config Dir: \`${conf_dir}\`

## 1. Network Summary

| Item | Value |
| :--- | :--- |
| Total Nodes | ${n_count} (\`1001/\` ~ \`${max_id}/\`) |
| Virtual Subnet | \`${subnet}.x\` / \`${mask}\` |
| Index Addresses | \`${idx_summary}\` |
| Base Listen Port | UDP \`${base_port}\` (incremented per node) |
| Node Parameters | passcode=\`${passcode_disp}\`, MTU=\`${mtu}\`, multi-socket=\`${multi_sock}\`, unified-forwarding=\`${unified_fwd}\`, crypto=\`${crypto}\`, zip=\`${zip}\` |

## 2. Node Allocation Table

| NodeID | Virtual IP | UDP Port | Role | Package Dir |
| :--- | :--- | :--- | :--- | :--- |
EOF
                for ((i=1; i<=n_count; i++)); do
                    nodeid=$(( 1000 + i ))
                    port=$(( base_port + i - 1 ))
                    if (( i == 1 )); then
                        role="Index Node"
                    else
                        role="Peer Node"
                    fi
                    printf "| \`%d\` | \`%s.%d\` | \`%d\` | %s | \`%d/\` |\n" \
                        "$nodeid" "$subnet" "$i" "$port" "$role" "$nodeid"
                done
                cat <<EOF

## 3. Quick Deployment Steps

### Step 1: Distribute Per-Node Packages
Copy each \`<ID>/\` directory together with the target platform \`gnb\` and \`gnb_ctl\` binaries to the corresponding host (never share \`security/*.private\` across nodes; keep permissions \`600\`):

\`\`\`bash
# Example for node 1001 (replace 1001 for other nodes)
ssh root@<HOST_IP> "mkdir -p /opt/gnb/bin /opt/gnb/conf"
scp -r "${conf_dir}/1001" root@<HOST_IP>:/opt/gnb/conf/
\`\`\`

### Step 2: Firewall & UDP Ports
- **Index Node (\`1001\`)**: Allow inbound **UDP \`${base_port}\`** in your public server firewall / security group.
- **Peer Nodes (\`1002\` ~ \`${max_id}\`)**: Allow outbound UDP to the Index node. If Index addresses were left empty during generation, edit \`address.conf\` on each peer node first.

### Step 3: Start Nodes
Start in foreground with \`-V\` first to verify logs, then switch to \`-d\` for daemon mode (requires \`root\` / Administrator privileges for TUN device):

\`\`\`bash
# Foreground debug run (example: node 1001)
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -V

# Background daemon run
sudo /opt/gnb/bin/gnb -c /opt/gnb/conf/1001 -d
\`\`\`

### Step 4: Verify Status & Connectivity
\`\`\`bash
# Inspect live peer status via shared memory map (look for "Direct Point to Point")
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s

# Show online direct peers only
/opt/gnb/bin/gnb_ctl -b /tmp/gnb.1002.map -s -o

# Ping node 1001 from node 1002
ping -c 4 ${subnet}.1
\`\`\`

## 4. Key Security & Scaling Up
- Master keys are stored in \`${conf_dir}/staging/keys/\`. **Keep private keys offline and never commit them to public Git repositories.**
- To add more nodes later, keep \`staging/keys/\` intact and use **[A:Add Keys]** in Step 4 so existing node keys remain unchanged.
EOF
            } > "$doc_file"
            ;;
    esac

    return 0
}
