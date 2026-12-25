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

# gnb_config/i18n/ko.sh - OpenGNB TUI Language Pack (ko)
# Zero emojis. Strictly compatible with macOS Bash 3.2+, Linux, *BSD, and Windows.

CURRENT_LANG="ko"
LANG_SHORT="[L:KO]"
LANG_LABEL="한국어"

# 전역 하단 도움말
T_NAV_BAR=""
T_HELP_POPUP="Tab/방향키:이동  Enter:실행  Esc:초점 해제  (마우스 지원)"

# Form 0 (시작 화면)
T0_SUBTITLE="P2P Mesh Network                        "
T0_STAGE1_CAP=">> [단계 1]: 노드가 공용 Index에 신호를 보내 NAT 매핑을 탐색"
T0_STAGE2_CAP=">> [단계 2]: Index가 외부 주소를 교환하고 다중 소켓으로 동시 통과"
T0_STAGE3_CAP=">> [단계 3]: 직접 P2P 연결 완료! 중계 없이 최고 속도로 데이터 전송"
T0_BTN_HELP=$'  \033[4mH\033[24m 도움말  '
T0_BTN_START=$'   \033[4mS\033[24m 시작   '
T0_BTN_LANG=$'   \033[4mL\033[24m 언어   '
T0_BTN_MOUSE_ON=$' \033[4mM\033[24m 마우스:ON  '
T0_BTN_MOUSE_OFF=$' \033[4mM\033[24m 마우스:OFF '
T0_BTN_EXIT=$'   \033[4mQ\033[24m 종료   '
T0_INFO_HELP="설명: 단축키 및 조작 도움말 표시/숨기기"
T0_INFO_START="설명: 마법사를 시작하여 OpenGNB P2P 네트워크를 구성"
T0_INFO_LANG="설명: 표시 언어 전환 [현재: 한국어] (en/de/es/fr/it/ja/ko/zh)"
T0_INFO_MOUSE="설명: 마우스 추적 전환 (M 키; OFF 시 터미널 기본 복사 가능)"
T0_INFO_EXIT="설명: 설정 마법사 종료"

# Form 1 (route.conf 구성)
T1_STEP_HEADER="Step 1: route.conf                      "
T1_LBL_NODES="계획 노드 수 (2-254):"
T1_LBL_SUBNET="가상 사설 서브넷:"
T1_LBL_MASK="서브넷 마스크 (A/B/C):"
T1_INFO_NODES="팁: 소규모 네트워크는 2-5개 노드 권장 (ID 자동 할당: 1001, 1002...)"
T1_INFO_SUBNET="팁: 가상 사설 IP 접두사 (예: 10.1.0), 노드에 .1, .2, .3 자동 할당"
T1_INFO_MASK="팁: 표준 넷마스크 (예: 255.255.255.0 [C] 또는 255.255.0.0 [B])"
T1_BTN_HELP=$'  \033[4mH\033[24m 도움말  '
T1_BTN_BACK=$'   \033[4mB\033[24m 이전   '
T1_BTN_VI=$'  \033[4mV\033[24m vi편집  '
T1_BTN_NEXT=$'   \033[4mN\033[24m 다음   '
T1_BTN_EXIT=$'   \033[4mQ\033[24m 종료   '
T1_INFO_HELP="설명: 단축키 및 조작 도움말 표시/숨기기"
T1_INFO_BACK="설명: 이전 단계로 돌아가기 (입력 값은 메모리에 유지)"
T1_INFO_VI="설명: vi로 route.conf 직접 편집 (net-to-net 및 relay 전달 지원)"
T1_INFO_NEXT="설명: 서브넷 구성을 검증하고 주소 설정으로 이동"
T1_INFO_EXIT="설명: 저장하지 않고 마법사 종료"
T1_ERR_NODES="오류: 노드 수는 2에서 254 사이의 정수여야 합니다"
T1_ERR_SUBNET="오류: 서브넷은 3개 옥텟 형식이어야 합니다 (예: 10.1.0, 0-255)"
T1_ERR_MASK="오류: 유효하지 않은 마스크입니다 (예: 255.255.255.0)"

# Form 2 (address.conf 구성)
T2_STEP_HEADER="Step 2: address.conf                    "
T2_LBL_IDX1="Index 노드 1 (기본):"
T2_LBL_IDX2="Index 노드 2 (보조):"
T2_LBL_IDX3="Index 노드 3 (보조):"
T2_INFO_IDX1="팁: 기본 Index의 IP|포트 또는 IP/포트 입력 (예: 1.2.3.4|9001, IPv6)"
T2_INFO_IDX2="팁: (선택) 보조 Index 2의 IP|포트 또는 IP/포트 (IPv4 / IPv6 지원)"
T2_INFO_IDX3="팁: (선택) 보조 Index 3의 IP|포트 또는 IP/포트 (IPv4 / IPv6 지원)"
T2_BTN_HELP=$'  \033[4mH\033[24m 도움말  '
T2_BTN_BACK=$'   \033[4mB\033[24m 이전   '
T2_BTN_VI=$'  \033[4mV\033[24m vi편집  '
T2_BTN_NEXT=$'   \033[4mN\033[24m 다음   '
T2_BTN_EXIT=$'   \033[4mQ\033[24m 종료   '
T2_INFO_HELP="설명: 단축키 및 조작 도움말 표시/숨기기"
T2_INFO_BACK="설명: 이전 단계로 돌아가 노드 수와 서브넷 조정"
T2_INFO_VI="설명: vi로 address.conf 직접 편집 (IPv6 및 다중 Index 지원)"
T2_INFO_NEXT="설명: Index 주소를 검증하고 노드 설정 (node.conf)으로 이동"
T2_INFO_EXIT="설명: 디스크에 쓰지 않고 마법사 종료"
T2_ERR_IDX="오류: IP와 포트는 | 또는 / 로 구분하세요 (예: 1.2.3.4|9001)"

# Form 3 (node.conf 구성)
T3_STEP_HEADER="Step 3: node.conf                       "
T3_LBL_PORT="기준 수신 포트 (Base Port):"
T3_LBL_MTU="패킷 MTU 크기 (MTU):"
T3_LBL_PASSCODE="네트워크 패스코드 (Passcode):"
T3_LBL_MULTI_SOCK="다중 소켓 탐색 (Multi-Socket):"
T3_LBL_UNIFIED_FWD="통합 전달 모드 (Unified Fwd):"
T3_LBL_CRYPTO="암호화 알고리즘 (Crypto):"
T3_LBL_ZIP="데이터 압축 (Zip Compression):"
T3_INFO_PORT="팁: 기준 UDP 포트 (기본 9001), 이후 노드는 9002, 9003... 순차 증가"
T3_INFO_MTU="팁: 가상 TUN MTU 크기 (기본 1400, 권장 범위 1280 ~ 1500)"
T3_INFO_PASSCODE="팁: 고유 32비트 16진수 패스코드 권장 (예: 0x1a2b3c4d); 빈칸=기본값"
T3_INFO_MULTI_SOCK="팁: 병렬 다중 소켓 탐색으로 복잡한 NAT 환경의 통과율 향상"
T3_INFO_UNIFIED_FWD="팁: 통합 전달: auto(자동) / off(끄기) / force(강제 중계)"
T3_INFO_CRYPTO="팁: 전송 암호화: xor(경량/고속) / arc4 / none(평문)"
T3_INFO_ZIP="팁: 패킷 압축: off(CPU 절약) / auto(자동) / force(항상 압축)"
T3_BTN_HELP=$'  \033[4mH\033[24m 도움말  '
T3_BTN_BACK=$'   \033[4mB\033[24m 이전   '
T3_BTN_NEXT=$'   \033[4mN\033[24m 다음   '
T3_BTN_EXIT=$'   \033[4mQ\033[24m 종료   '
T3_INFO_HELP="설명: 단축키 및 조작 도움말 표시/숨기기"
T3_INFO_BACK="설명: 이전 단계로 돌아가 address.conf 수정"
T3_INFO_NEXT="설명: 노드 설정을 저장하고 최종 요약 및 생성 화면으로 이동"
T3_INFO_EXIT="설명: 변경 내용을 저장하지 않고 종료"
T3_ERR_PORT="오류: 포트는 1024에서 65535 사이의 정수여야 합니다"
T3_ERR_MTU="오류: MTU는 576에서 1500 사이의 정수여야 합니다 (권장 1400)"
T3_ERR_PASSCODE="오류: Passcode는 1~8자리 16진수 (예: 0x1a2b3c4d) 또는 빈칸"

# Form 4 (요약 확인, 키 검사 및 생성)
T4_STEP_HEADER="Step 4: Commit & Generate               "
T4_TITLE_REVIEW="[ 설정 요약 및 확인 / Review Summary ]"
T4_LBL_ROUTE_INFO="토폴로지 (route.conf):"
T4_LBL_ADDR_INFO="주소 설정 (address.conf):"
T4_LBL_NODE_INFO="노드 설정 (node.conf):"
T4_LBL_KEYS_DIR="키 디렉터리 (Keys Dir):"
T4_LBL_KEYS_STATUS="키 상태 (Keys Status):"
T4_LBL_KEYS_HINT="작업 안내 (Action):"
T4_LBL_KEYS_BAK="최근 백업 (Backup):"
T4_KEY_STAT_NONE="키가 없습니다 (0 / %d 노드)"
T4_KEY_STAT_LESS="보유 %d개 (일치 %d/%d, 부족 %d개)"
T4_KEY_STAT_MATCH="준비 완료 (%d / %d 노드 일치)"
T4_KEY_STAT_MORE="보유 %d개 (계획 %d, 앞 %d개 사용)"
T4_KEY_HINT_NONE="위 경로에 기존 키를 넣거나 [K 키 생성]으로 새 키를 만드세요"
T4_KEY_HINT_LESS="확장 시 [A 키 보완]은 기존 키 유지; [K 재생성]은 백업 후 생성"
T4_KEY_HINT_READY="[G 설정 생성]을 누르거나 [K 재생성]으로 백업 후 새로 생성"
T4_BTN_HELP=$'  \033[4mH\033[24m 도움말  '
T4_BTN_BACK=$'   \033[4mB\033[24m 이전   '
T4_BTN_KEY_CREATE=$'  \033[4mK\033[24m 키생성  '
T4_BTN_KEY_REBUILD=$'  \033[4mK\033[24m 재생성  '
T4_BTN_KEY_FILL=$'  \033[4mA\033[24m 키보완  '
T4_BTN_GEN=$' \033[4mG\033[24m 설정생성 '
T4_BTN_EXIT=$'   \033[4mQ\033[24m 종료   '
T4_INFO_HELP="설명: 단축키 및 조작 도움말 표시/숨기기"
T4_INFO_BACK="설명: 이전 단계로 돌아가 node.conf 매개변수 조정"
T4_INFO_KEY_CREATE="설명: <CONF>/staging/keys/에 모든 계획 노드의 새 키 생성"
T4_INFO_KEY_REBUILD="설명: 기존 키를 타임스탬프 폴더에 백업한 뒤 전체 키 재생성"
T4_INFO_KEY_FILL="설명: 기존 키를 유지하고 부족한 신규 노드 키만 보완 생성"
T4_INFO_GEN="설명: 키를 재확인한 뒤 노드 패키지 및 OpenGNB_DEPLOY.md 생성"
T4_INFO_EXIT="설명: 마법사 종료 (생성 완료 시 메인 화면에 전체 경로 표시)"
T4_ERR_NO_KEYS="키 없음 (0/%d): <CONF>/staging/keys/에 복사하거나 K 실행"
T4_ERR_LESS_KEYS="키 부족 (%d/%d, -%d): 복사, A 보완 또는 K 재생성"
T4_ERR_NO_CRYPTO="gnb_crypto 없음: OpenGNB 빌드 또는 GNB_BIN_DIR 설정"
T4_ERR_KEY_FAIL="키 생성 실패: gnb_crypto 및 디렉터리 권한 확인"
T4_MSG_KEY_CREATED="<CONF>/staging/keys/에 %d개 키 쌍 생성 완료"
T4_MSG_KEY_REBUILT="백업: %s (%d개 키 재생성)"
T4_MSG_KEY_FILLED="기존 키 유지; 부족한 %d개 키 쌍 보완 완료"
T4_OUTPUT_NODES=">> [OK] 출력 완료: <CONF>/1001~%d/ 및 OpenGNB_DEPLOY.md"
T4_SUCCESS_MSG="완료! 종료 후 터미널에 전체 출력 경로가 표시됩니다."
T4_PROG_KEY="키 생성 중: node %d (%d/%d)..."
T4_PROG_NODE="설정 생성 중: node %d (%d/%d)..."
T4_SEC_WARN_TUI="[보안 주의] <CONF>/staging/에 전체 개인키 보관. 배포 후 보관/삭제!"
T_EXIT_SEC_TITLE="[보안 주의]"
T_EXIT_SEC_LINE1="%s/staging/ 디렉터리에 전체 노드의 개인키(백업 포함)가 저장되어 있습니다."
T_EXIT_SEC_LINE2="노드 배포가 끝나면 오프라인에 안전하게 보관하거나 삭제하고 Git에 올리지 마세요."
