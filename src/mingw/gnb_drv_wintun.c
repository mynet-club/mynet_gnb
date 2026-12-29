/*
   Copyright (C) gnbdev

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <stdarg.h>
#include <stdio.h>
#include <limits.h>
#include <errno.h>

#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0600

#define WIN32_LEAN_AND_MEAN

#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winioctl.h>
#include <iphlpapi.h>
#include <ws2ipdef.h>
#include <mstcpip.h>
#include <winternl.h>
#include <netioapi.h>

#include "wintun/wintun.h"

#include "gnb.h"
#include "gnb_tun_drv.h"
#include "gnb_payload16.h"

#define WORKING_BUFFER_SIZE 15000
#define MAX_TRIES 3
#define MALLOC(x) HeapAlloc(GetProcessHeap(), 0, (x))
#define FREE(x) HeapFree(GetProcessHeap(), 0, (x))

#define WINTUN_POOL_NAME L"GNB"
#define WINTUN_RING_CAPACITY 0x400000 /* 4 MiB */

static WINTUN_CREATE_ADAPTER_FUNC *WintunCreateAdapter;
static WINTUN_CLOSE_ADAPTER_FUNC *WintunCloseAdapter;
static WINTUN_OPEN_ADAPTER_FUNC *WintunOpenAdapter;
static WINTUN_GET_ADAPTER_LUID_FUNC *WintunGetAdapterLUID;
static WINTUN_GET_RUNNING_DRIVER_VERSION_FUNC *WintunGetRunningDriverVersion;
static WINTUN_DELETE_DRIVER_FUNC *WintunDeleteDriver;
static WINTUN_SET_LOGGER_FUNC *WintunSetLogger;
static WINTUN_START_SESSION_FUNC *WintunStartSession;
static WINTUN_END_SESSION_FUNC *WintunEndSession;
static WINTUN_GET_READ_WAIT_EVENT_FUNC *WintunGetReadWaitEvent;
static WINTUN_RECEIVE_PACKET_FUNC *WintunReceivePacket;
static WINTUN_RELEASE_RECEIVE_PACKET_FUNC *WintunReleaseReceivePacket;
static WINTUN_ALLOCATE_SEND_PACKET_FUNC *WintunAllocateSendPacket;
static WINTUN_SEND_PACKET_FUNC *WintunSendPacket;


static HMODULE
InitializeWintun(gnb_core_t *gnb_core){
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "LoadLibrary wintun.dll  Start ...\n");
    HMODULE Wintun =
        LoadLibraryExW(L"wintun.dll", NULL, LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!Wintun)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "LoadLibrary wintun.dll  Failed ...\n");
        return NULL;
    }

    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "GetProcAddress wintun.dll  Start...\n");
#define X(Name) ((*(FARPROC *)&Name = GetProcAddress(Wintun, #Name)) == NULL)
    if (X(WintunCreateAdapter) || X(WintunCloseAdapter) || X(WintunOpenAdapter) || X(WintunGetAdapterLUID) ||
        X(WintunGetRunningDriverVersion) || X(WintunDeleteDriver) || X(WintunSetLogger) || X(WintunStartSession) ||
        X(WintunEndSession) || X(WintunGetReadWaitEvent) || X(WintunReceivePacket) || X(WintunReleaseReceivePacket) ||
        X(WintunAllocateSendPacket) || X(WintunSendPacket))
#undef X
    {
        DWORD LastError = GetLastError();
        FreeLibrary(Wintun);
        SetLastError(LastError);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "GetProcAddress wintun.dll  Failed...\n");
        return NULL;
    }
    return Wintun;
}

typedef struct _gnb_core_wintun_ctx_t {
    char if_name[PATH_MAX];
    HMODULE drv_module;
    WINTUN_ADAPTER_HANDLE adapter_handle;
    WINTUN_SESSION_HANDLE session;
    HANDLE hReadEvent;
    int skip_if_script;
} gnb_core_wintun_ctx_t;

static int close_tun_wintun(gnb_core_t *gnb_core);
static int open_tun_wintun(gnb_core_t *gnb_core);
static int release_tun_wintun(gnb_core_t *gnb_core);

#define MAX_KEY_LENGTH 255

int init_tun_wintun(gnb_core_t *gnb_core) {
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Note:gnb_drv_wintun.c is a Third party module; technical support: https://www.github.com/wuqiong\n");

    HMODULE module = InitializeWintun(gnb_core);
    if ( NULL == module ) {
        GNB_ERROR1(gnb_core->log, GNB_LOG_ID_CORE, "InitializeWintun failed! Please ensure wintun.dll is available.\n");
        return -1;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "InitializeWintun success...\n");

    gnb_core_wintun_ctx_t *tun_wintun_ctx = (gnb_core_wintun_ctx_t *)gnb_heap_alloc(gnb_core->heap, sizeof(gnb_core_wintun_ctx_t));
    memset(tun_wintun_ctx, 0, sizeof(gnb_core_wintun_ctx_t));
    tun_wintun_ctx->skip_if_script = 0;
    tun_wintun_ctx->drv_module = module;
    gnb_core->platform_ctx = tun_wintun_ctx;
    snprintf(tun_wintun_ctx->if_name, PATH_MAX, "%s", "P2PNet");
    if ( 0 != strncmp(gnb_core->ifname, tun_wintun_ctx->if_name, 256) ) {
        snprintf(gnb_core->ifname, 256, "%s", tun_wintun_ctx->if_name);
    }
    if ( NULL != gnb_core->if_device_string ) {
        snprintf(gnb_core->if_device_string, 256, "%s", "P2PNet Device");
    }
    return 0;
}

//Add
static ULONG get_if_id(gnb_core_t *gnb_core) {
    return 0l;
}

static void if_up(gnb_core_t *gnb_core) {
}

static void if_down(gnb_core_t *gnb_core) {
}

static int set_addr4(gnb_core_t *gnb_core) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    DWORD dwRetVal = 0;
    DWORD dwSize = 0;
    unsigned long status = 0;
    DWORD lastError = 0;
    SOCKADDR_IN localAddress;
    MIB_UNICASTIPADDRESS_ROW ipRow;
    int prefix_len;
    InitializeUnicastIpAddressEntry( &ipRow );
    WintunGetAdapterLUID(tun_wintun_ctx->adapter_handle, &ipRow.InterfaceLuid);
    ipRow.Address.si_family  = AF_INET;
    prefix_len = gnb_netmask_to_prefix_len(gnb_core->local_node->tun_netmask_addr4.s_addr);
    ipRow.OnLinkPrefixLength = (UINT8)(prefix_len >= 0 ? prefix_len : 24);
    memcpy(&ipRow.Address.Ipv4.sin_addr,&gnb_core->local_node->tun_addr4,4);
    status = DeleteUnicastIpAddressEntry(&ipRow);
    status = CreateUnicastIpAddressEntry(&ipRow);
    if (status != ERROR_SUCCESS && status != ERROR_OBJECT_ALREADY_EXISTS)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Failed to set IPv4 address: %s\n",
                 gnb_in4_addr_str(&gnb_core->local_node->tun_addr4,address_string1,0)
        );
        return -3;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Success to set IPv4 address: %s\n",
             gnb_in4_addr_str(&gnb_core->local_node->tun_addr4,address_string1,0)
    );
    return 0;
}

static int set_addr6(gnb_core_t *gnb_core) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    char address_string1[GNB_IP6_PORT_STRING_SIZE];
    DWORD dwRetVal = 0;
    DWORD dwSize = 0;
    unsigned long status = 0;
    DWORD lastError = 0;
    SOCKADDR_IN localAddress;
    MIB_UNICASTIPADDRESS_ROW ipRow;
    InitializeUnicastIpAddressEntry( &ipRow );
    WintunGetAdapterLUID(tun_wintun_ctx->adapter_handle, &ipRow.InterfaceLuid);
    ipRow.Address.si_family = AF_INET6;
    ipRow.OnLinkPrefixLength = 96;
    memcpy(&ipRow.Address.Ipv6.sin6_addr,&gnb_core->local_node->tun_ipv6_addr,16);
    status = DeleteUnicastIpAddressEntry(&ipRow);
    status = CreateUnicastIpAddressEntry(&ipRow);
    if (status != ERROR_SUCCESS && status != ERROR_OBJECT_ALREADY_EXISTS)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Failed to set IPv6 address: %s\n",
                gnb_in6_addr_str(&gnb_core->local_node->tun_ipv6_addr, address_string1,0)
        );
        return -3;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Success to set IPv6 address: %s\n",
             gnb_in6_addr_str(&gnb_core->local_node->tun_ipv6_addr, address_string1,0)
    );
    return 0;
}

static int open_tun_wintun(gnb_core_t *gnb_core) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    int ret;
    DWORD LastError;
    if ( NULL != tun_wintun_ctx->adapter_handle ) {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Wintun Adapter Exist!\n");
        return -1;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "WintunCreateAdapter Start...\n");
    struct in_addr addr4 = gnb_core->local_node->tun_addr4;
    GUID Guid = { 0xdeadbabe, 0xcafe, 0xbeef, { 0x01, 0x23, 0x45, 0x67, addr4.S_un.S_un_b.s_b1, addr4.S_un.S_un_b.s_b2, addr4.S_un.S_un_b.s_b3, addr4.S_un.S_un_b.s_b4 } };
    //WINTUN_ADAPTER_HANDLE Adapter = WintunCreateAdapter(tun_wintun_ctx->tap_file_name, tun_wintun_ctx->if_name, &Guid);
    wchar_t w_if_name[MAX_ADAPTER_NAME];
    if ( 0 == MultiByteToWideChar(CP_UTF8, 0, tun_wintun_ctx->if_name, -1, w_if_name, MAX_ADAPTER_NAME) ) {
        GNB_ERROR1(gnb_core->log, GNB_LOG_ID_CORE, "open_tun_wintun MultiByteToWideChar failed: %lu\n", (unsigned long)GetLastError());
        return -2;
    }
    WINTUN_ADAPTER_HANDLE Adapter = NULL;
    int try_count = 2;
    while (NULL == Adapter && try_count > 0)
    {
        Adapter =  WintunCreateAdapter(w_if_name, WINTUN_POOL_NAME, &Guid);
        try_count--;
    }
    if (NULL == Adapter)
    {
        DWORD lastErr = GetLastError();
        if( lastErr == ERROR_OBJECT_ALREADY_EXISTS)
        {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "WintunCreateAdapter  Failed! already exist!\n"); 
            return -1;
        }
        else
        {
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "WintunCreateAdapter  Failed: %ld\n", lastErr);
            return -2;
        }
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "WintunCreateAdapter Success...\n");
    tun_wintun_ctx->adapter_handle = Adapter;
    DWORD status4 = set_addr4(gnb_core);
    if(0 != status4)
    {
        WintunCloseAdapter(tun_wintun_ctx->adapter_handle);
        tun_wintun_ctx->adapter_handle = NULL;
        return status4;
    }
    DWORD status6 = set_addr6(gnb_core);
    if(0 != status6)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Warning: IPv6 address skipped (status6=%ld), continuing with IPv4 only\n", status6);
    }
    WINTUN_SESSION_HANDLE Session = WintunStartSession(tun_wintun_ctx->adapter_handle, WINTUN_RING_CAPACITY);
    if (!Session)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Failed to WintunStartSession!\n");
        WintunCloseAdapter(tun_wintun_ctx->adapter_handle);
        tun_wintun_ctx->adapter_handle = NULL;
        return -4;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Success to WintunStartSession!\n");
    tun_wintun_ctx->session = Session;
    tun_wintun_ctx->hReadEvent = WintunGetReadWaitEvent(Session);
    if ( !tun_wintun_ctx->skip_if_script ) {
        if_up(gnb_core);
    }
    return 0;
}

HANDLE gnb_wintun_get_read_event(gnb_core_t *gnb_core) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = (gnb_core_wintun_ctx_t *)gnb_core->platform_ctx;
    if ( NULL == tun_wintun_ctx || NULL == tun_wintun_ctx->session ) {
        return NULL;
    }
    return tun_wintun_ctx->hReadEvent;
}

/* 非阻塞单次取包：供 gnb_primary_worker 统一事件循环（WSAWaitForMultipleEvents）驱动
 * 返回值: >0 收到字节数; 0 环形缓冲已空 (ERROR_NO_MORE_ITEMS); -1 会话异常 (如 ERROR_HANDLE_EOF) */
static int read_tun_wintun(gnb_core_t *gnb_core, void *buf, size_t buf_size) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = (gnb_core_wintun_ctx_t *)gnb_core->platform_ctx;
    if ( NULL == tun_wintun_ctx || NULL == tun_wintun_ctx->session ) {
        return -1;
    }
    WINTUN_SESSION_HANDLE session = tun_wintun_ctx->session;
    DWORD packet_size = 0;
    BYTE *packet = WintunReceivePacket(session, &packet_size);
    if ( NULL != packet ) {
        size_t real_size = (packet_size > buf_size) ? buf_size : packet_size;
        memcpy(buf, packet, real_size);
        WintunReleaseReceivePacket(session, packet);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "read_tun_wintun bufsize:%u, real WintunReceivePacket size:%lu\n", (unsigned int)buf_size, (unsigned long)packet_size);
        return (int)real_size;
    }
    DWORD last_error = GetLastError();
    if ( ERROR_NO_MORE_ITEMS == last_error ) {
        return 0;
    }
    GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "read_tun_wintun Packet read failed:%lu\n", (unsigned long)last_error);
    return -1;
}

static int write_tun_wintun(gnb_core_t *gnb_core, void *buf, size_t buf_size) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    WINTUN_SESSION_HANDLE session = (WINTUN_SESSION_HANDLE)tun_wintun_ctx->session;
    BYTE *Packet = WintunAllocateSendPacket(session, buf_size);
    if (NULL != Packet)
    {
        memcpy(Packet, buf, buf_size);
        WintunSendPacket(session, Packet);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "write_tun_wintun WintunAllocateSendPacket size:%d!\n", buf_size);
        return 0;
    }
    DWORD LastError = GetLastError();
    if (LastError != ERROR_BUFFER_OVERFLOW)
    {
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "write_tun_wintun WintunAllocateSendPacket size:%d, Packet write failed!\n", buf_size);
        return 0;
    }
    else 
    {
        return 0;
    }
}

static int close_tun_wintun(gnb_core_t *gnb_core) {
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    if ( NULL == tun_wintun_ctx ) {
        return 0;
    }
    if ( !tun_wintun_ctx->skip_if_script ) {
        if_down(gnb_core);
    }
    // hReadEvent 由 WinTun 会话内部管理，无需手工 SetEvent
    tun_wintun_ctx->hReadEvent = NULL;
    if ( NULL != tun_wintun_ctx->session ) {
        WintunEndSession(tun_wintun_ctx->session);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Close Tun, WintunEndSession!\n");
        tun_wintun_ctx->session = NULL;
    }
    if ( NULL != tun_wintun_ctx->adapter_handle ) {
        WintunCloseAdapter(tun_wintun_ctx->adapter_handle);
        GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Close Tun, WintunCloseAdapter!\n");
        tun_wintun_ctx->adapter_handle = NULL;
    }
    // release_tun_wintun 交由 gnb_core_release 通过 drv->release_tun 统一调用
    return 0;
}

static int release_tun_wintun(gnb_core_t *gnb_core){
    gnb_core_wintun_ctx_t *tun_wintun_ctx = gnb_core->platform_ctx;
    if (NULL != tun_wintun_ctx)
    {
        if (NULL != tun_wintun_ctx->drv_module)
        {
            FreeLibrary(tun_wintun_ctx->drv_module);
            tun_wintun_ctx->drv_module = NULL;
            GNB_LOG3(gnb_core->log, GNB_LOG_ID_CORE, "Release Tun, FreeLibrary!\n");
        }
        gnb_heap_free(gnb_core->heap, gnb_core->platform_ctx);
        gnb_core->platform_ctx = NULL;
    }
    return 0;
}

gnb_tun_drv_t gnb_tun_drv_wintun = {
    init_tun_wintun,
    open_tun_wintun,
    read_tun_wintun,
    write_tun_wintun,
    close_tun_wintun,
    release_tun_wintun
};
