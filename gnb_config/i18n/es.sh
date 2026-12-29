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

# gnb_config/i18n/es.sh - OpenGNB TUI Language Pack (es)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="es"
LANG_SHORT="[L:ES]"
LANG_LABEL="Español"

# Barra de ayuda global
T_NAV_BAR=""
T_HELP_POPUP="Tab/Flechas:Mover  Enter:Ejec.  Esc:Salir foco  (Ratón)"

# Form 0 (Bienvenida)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [Fase 1]: Nodos envían sondas UDP al Index para detectar NAT"
T0_STAGE2_CAP=">> [Fase 2]: Index intercambia direcciones; perforación UDP paralela"
T0_STAGE3_CAP=">> [Fase 3]: ¡P2P directo establecido! Tráfico sin relevo a máxima tasa"
T0_BTN_HELP=$'   \033[4mH\033[24m Ayuda  '
T0_BTN_START=$'  \033[4mS\033[24m Iniciar '
T0_BTN_LANG=$'  \033[4mL\033[24m Idioma  '
T0_BTN_MOUSE_ON=$'  \033[4mM\033[24m Ratón:SI  '
T0_BTN_MOUSE_OFF=$'  \033[4mM\033[24m Ratón:NO  '
T0_BTN_EXIT=$'   \033[4mQ\033[24m Salir  '
T0_INFO_HELP="Info: Mostrar u ocultar atajos y ayuda de manejo"
T0_INFO_START="Info: Iniciar el asistente para planificar la red OpenGNB"
T0_INFO_LANG="Info: Cambiar idioma [Actual: Español] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="Info: Activar/desactivar ratón (tecla M; NO permite copia nativa)"
T0_INFO_EXIT="Info: Salir del asistente de configuración"

# Form 1 (route.conf)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="Total de nodos (2-254):"
T1_LBL_SUBNET="Subred virtual:"
T1_LBL_MASK="Máscara de subred:"
T1_INFO_NODES="Consejo: Se recomiendan 2-5 nodos (IDs automáticos 1001, 1002, 1003...)"
T1_INFO_SUBNET="Consejo: Prefijo IP privado (ej. 10.1.0); nodos asignados .1, .2, .3..."
T1_INFO_MASK="Consejo: Máscara estándar, ej. 255.255.255.0 (C) o 255.255.0.0 (B)"
T1_BTN_HELP=$'   \033[4mH\033[24m Ayuda  '
T1_BTN_BACK=$'   \033[4mB\033[24m Atrás  '
T1_BTN_VI=$'  \033[4mV\033[24m Editar  '
T1_BTN_NEXT=$'   \033[4mN\033[24m Sig.   '
T1_BTN_EXIT=$'   \033[4mQ\033[24m Salir  '
T1_INFO_HELP="Info: Mostrar u ocultar atajos y ayuda de manejo"
T1_INFO_BACK="Info: Volver al paso anterior (datos conservados en memoria)"
T1_INFO_VI="Info: Abrir vi para editar route.conf (soporta net-to-net y relay)"
T1_INFO_NEXT="Info: Validar subred y continuar a la configuración de direcciones"
T1_INFO_EXIT="Info: Salir del asistente y descartar los datos sin guardar"
T1_ERR_NODES="Error: El número de nodos debe ser un entero entre 2 y 254"
T1_ERR_SUBNET="Error: La subred debe tener 3 octetos (ej. 10.1.0, cada uno 0-255)"
T1_ERR_MASK="Error: Máscara no válida (ej. 255.255.255.0 o 255.255.0.0)"

# Form 2 (address.conf)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Nodo Index 1 (Princ.):"
T2_LBL_IDX2="Nodo Index 2 (Resp.):"
T2_LBL_IDX3="Nodo Index 3 (Resp.):"
T2_INFO_IDX1="Consejo: Index principal como IP|puerto o IP/puerto (ej. 1.2.3.4|9001)"
T2_INFO_IDX2="Consejo: (Opcional) Index respaldo 2: IP|puerto o IP/puerto (IPv4/IPv6)"
T2_INFO_IDX3="Consejo: (Opcional) Index respaldo 3: IP|puerto o IP/puerto (IPv4/IPv6)"
T2_BTN_HELP=$'   \033[4mH\033[24m Ayuda  '
T2_BTN_BACK=$'   \033[4mB\033[24m Atrás  '
T2_BTN_VI=$'  \033[4mV\033[24m Editar  '
T2_BTN_NEXT=$'   \033[4mN\033[24m Sig.   '
T2_BTN_EXIT=$'   \033[4mQ\033[24m Salir  '
T2_INFO_HELP="Info: Mostrar u ocultar atajos y ayuda de manejo"
T2_INFO_BACK="Info: Volver al paso anterior para ajustar nodos y subred"
T2_INFO_VI="Info: Abrir vi para personalizar address.conf (IPv6 y multi-Index)"
T2_INFO_NEXT="Info: Validar direcciones Index y pasar a parámetros (node.conf)"
T2_INFO_EXIT="Info: Salir del asistente sin escribir archivos en disco"
T2_ERR_IDX="Error: Separe IP y puerto con | o / (ej. 1.2.3.4|9001)"

# Form 3 (node.conf)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="Puerto base UDP (Base Port):"
T3_LBL_MTU="Tamaño MTU (MTU):"
T3_LBL_PASSCODE="Código de red (Passcode):"
T3_LBL_MULTI_SOCK="Sondeo Multi-Socket:"
T3_LBL_UNIFIED_FWD="Reenvío unificado:"
T3_LBL_CRYPTO="Algoritmo de cifrado:"
T3_LBL_ZIP="Compresión de datos (Zip):"
T3_INFO_PORT="Consejo: Puerto UDP base (defecto 9001); siguientes nodos 9002, 9003..."
T3_INFO_MTU="Consejo: MTU de interfaz TUN virtual (defecto 1400, rec. 1280 - 1500)"
T3_INFO_PASSCODE="Consejo: Use código hex 32-bit propio (ej. 0x1a2b3c4d); vacío=defecto"
T3_INFO_MULTI_SOCK="Consejo: Sondeo paralelo mejora la travesía NAT en redes estrictas"
T3_INFO_UNIFIED_FWD="Consejo: Reenvío: auto(asistido) / off(inactivo) / force(forzado)"
T3_INFO_CRYPTO="Consejo: Cifrado de tráfico: xor(ligero/rápido) / arc4 / none(plano)"
T3_INFO_ZIP="Consejo: Compresión: off(ahorra CPU) / auto(adaptativa) / force(siempre)"
T3_BTN_HELP=$'   \033[4mH\033[24m Ayuda  '
T3_BTN_BACK=$'   \033[4mB\033[24m Atrás  '
T3_BTN_NEXT=$'   \033[4mN\033[24m Sig.   '
T3_BTN_EXIT=$'   \033[4mQ\033[24m Salir  '
T3_INFO_HELP="Info: Mostrar u ocultar atajos y ayuda de manejo"
T3_INFO_BACK="Info: Volver al paso anterior para modificar address.conf"
T3_INFO_NEXT="Info: Guardar parámetros del nodo e ir al resumen y generación"
T3_INFO_EXIT="Info: Salir del asistente y descartar cambios no guardados"
T3_ERR_PORT="Error: El puerto debe ser un entero entre 1024 y 65535"
T3_ERR_MTU="Error: El MTU debe ser un entero entre 576 y 1500"
T3_ERR_PASSCODE="Error: Passcode debe ser 1-8 dígitos hex (ej. 0x1a2b3c4d) o vacío"

# Form 4 (Resumen, Claves y Generación)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ Resumen y confirmación / Review Summary ]"
T4_LBL_ROUTE_INFO="Topología (route.conf):"
T4_LBL_ADDR_INFO="Dir. Index (address.conf):"
T4_LBL_NODE_INFO="Parámetros (node.conf):"
T4_LBL_KEYS_DIR="Dir. de claves:"
T4_LBL_KEYS_STATUS="Estado de claves:"
T4_LBL_KEYS_HINT="Acción:"
T4_LBL_KEYS_BAK="Último respaldo:"
T4_KEY_STAT_NONE="Sin claves detectadas (0 / %d nodos)"
T4_KEY_STAT_LESS="Hay %d (%d/%d válidas, faltan %d)"
T4_KEY_STAT_MATCH="Listas (%d / %d nodos completos)"
T4_KEY_STAT_MORE="Hay %d (plan %d nodos, usa primeras %d)"
T4_KEY_HINT_NONE="Importe claves al directorio o pulse [K:Crear] para generar nuevas"
T4_KEY_HINT_LESS="[A:Completar] conserva claves; [K:Recrear] respalda y regenera todas"
T4_KEY_HINT_READY="Pulse [G:Generar] con claves actuales o [K:Recrear] tras respaldar"
T4_BTN_HELP=$'   \033[4mH\033[24m Ayuda  '
T4_BTN_BACK=$'   \033[4mB\033[24m Atrás  '
T4_BTN_KEY_CREATE=$'  \033[4mK\033[24m:Crear   '
T4_BTN_KEY_REBUILD=$' \033[4mK\033[24m:Recrear  '
T4_BTN_KEY_FILL=$' \033[4mA\033[24m:Añadir   '
T4_BTN_GEN=$' \033[4mG\033[24m:Generar  '
T4_BTN_EXIT=$'   \033[4mQ\033[24m Salir  '
T4_INFO_HELP="Info: Mostrar u ocultar atajos y ayuda de manejo"
T4_INFO_BACK="Info: Volver al paso anterior para ajustar node.conf"
T4_INFO_KEY_CREATE="Info: Crear claves nuevas para todos los nodos en <CONF>/staging/keys/"
T4_INFO_KEY_REBUILD="Info: Respaldar claves con marca de tiempo y regenerar todas"
T4_INFO_KEY_FILL="Info: Conservar claves existentes y generar solo las faltantes"
T4_INFO_GEN="Info: Verificar claves y generar paquetes + OpenGNB_DEPLOY.md"
T4_INFO_EXIT="Info: Salir (muestra las rutas completas si se generó configuración)"
T4_ERR_NO_KEYS="Sin claves (0/%d): importe en <CONF>/staging/keys/ o pulse K"
T4_ERR_LESS_KEYS="Faltan claves (%d/%d, -%d): importe, pulse A o K"
T4_ERR_NO_CRYPTO="Falta gnb_crypto: compile OpenGNB o defina GNB_BIN_DIR"
T4_ERR_KEY_FAIL="Error al crear claves: revise gnb_crypto y permisos"
T4_MSG_KEY_CREATED="Creado(s) %d par(es) de claves en <CONF>/staging/keys/"
T4_MSG_KEY_REBUILT="Respaldo: %s (%d claves)"
T4_MSG_KEY_FILLED="Claves conservadas; añadidas %d claves faltantes"
T4_OUTPUT_NODES=">> [OK] Salida: <CONF>/1001~%d/ y OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="¡Listo! Las rutas completas se mostrarán al salir del asistente."
T4_PROG_KEY="Creando clave: node %d (%d/%d)..."
T4_PROG_NODE="Generando config: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[SEGURIDAD] <CONF>/staging/ guarda todas las claves privadas. Proteger!"
T_EXIT_SEC_TITLE="[AVISO DE SEGURIDAD]"
T_EXIT_SEC_LINE1="%s/staging/ contiene TODAS las claves privadas (incluidos respaldos)."
T_EXIT_SEC_LINE2="Tras desplegar los nodos, guárdelo fuera de línea o elimínelo; no lo suba a Git."
