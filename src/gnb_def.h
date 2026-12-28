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

#ifndef GNB_DEF_H
#define GNB_DEF_H
#include <stdint.h>

/*
 * 统一跨平台 64 位无符号整数类型（专用于解决 printf/snprintf 格式化兼容问题）：
 *
 * 1. 数据模型差异导致 uint64_t 底层类型不统一：
 *    - Linux/BSD 64 位（LP64）：long 为 64 位，uint64_t 通常定义为 unsigned long int（%lu）；
 *    - Windows 64 位（LLP64，含 mingw-w64）：long 仍为 32 位，uint64_t 定义为 unsigned long long int（%llu）；
 *    - macOS 64 位（LP64 变体）：Apple 头文件历史兼容起见将 uint64_t 定义为 unsigned long long int（%llu）；
 *    - 32 位嵌入式平台（ILP32，如 OpenWrt ARM32/MIPS32）：uint64_t 为 unsigned long long int（%llu）。
 *    因此，直接用 %llu 打印 uint64_t 会在 Linux 64 位触发 -Wformat 编译告警；
 *    反过来若错用 %u/%lu，在 32 位平台更会造成可变参数栈读取错位甚至指针解引用崩溃。
 *
 * 2. 为何不依赖 C99 <inttypes.h> 的 %"PRIu64"：
 *    一方面可读性差、与日志字符串拼接繁琐；另一方面在部分 MinGW/MSVCRT 工具链环境下，
 *    PRIu64 可能展开为非标准的 "I64u"，在开启 -Wformat 时与标准 C99 格式检查产生冲突。
 *
 * 3. C99 起规定 long long int 至少 64 位，在主流 ILP32 / LP64 / LLP64 平台上均严格为 8 字节。
 *    将 gnb_uint64_t 显式定义为 unsigned long long int 后，全平台均可直接配合 %llu 使用
 *    （对 struct 中的 uint64_t 字段在打印时强转为 (gnb_uint64_t) 即可消除所有平台告警）。
 */
typedef unsigned long long int gnb_uint64_t;

/* 64 bits node id*/
typedef unsigned long long int gnb_uuid_t;

#ifndef ALIGN_UP_8
#define ALIGN_UP_8(x) \
	((__typeof__(x))(((uintptr_t)(x) + (uintptr_t)7) & ~(uintptr_t)7))
#endif

#ifndef ALIGN_UP
#define ALIGN_UP(x, align) \
	((__typeof__(x))(((uintptr_t)(x) + ((uintptr_t)(align) - 1)) & ~((uintptr_t)(align) - 1)))
#endif


#ifndef offsetof
#define offsetof(TYPE, MEMBER) ((size_t) &((TYPE *)0)->MEMBER)
#endif

#ifndef container_of
#define container_of(ptr, type, member) ({                                    \
					  const typeof( ((type *)0)->member ) *__mptr = (ptr);    \
					   (type *)( (char *)__mptr - offsetof(type,member) );})
#endif

#endif
