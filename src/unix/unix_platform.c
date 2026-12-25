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

#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <signal.h>
#include <fcntl.h>

#include "gnb_exec.h"
#include "gnb_arg_list.h"

#if defined(__linux__) || defined(__FreeBSD__) || defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
extern char **__environ;
#endif

#if defined(GNB_OPENWRT_BUILD)
extern char **environ;
#endif

#if defined(__linux__) || defined(__FreeBSD__) || defined(__APPLE__) || defined(__OpenBSD__) || defined(__NetBSD__)
extern char **environ;
#endif

int gnb_get_pid() {
    int pid = getpid();
    return pid;
}

void gnb_set_env(const char *name, const char *value) {
    setenv(name, value, 1);
}

pid_t gnb_exec(char *app_filename, char *current_path, gnb_arg_list_t *arg_list, int flag) {
    pid_t pid;
    int fd;
    int ret;
    int argc = 0;
    char *argv[arg_list->argc+1];
    pid = fork();
    if ( 0 != pid ) {
        if ( -1 == pid ) {
            return pid;
        }
        if ( flag & GNB_EXEC_WAIT ) {
            waitpid(pid, NULL, 0);
        }
        return pid;
    }
    int i;
    for (i=0; i<arg_list->argc; i++) {
        argv[i] = arg_list->argv[i];
    }
    argv[i] = NULL;
    ret = chdir(current_path);
    if ( 0 != ret ) {
        goto finish;
    }
    if ( flag & GNB_EXEC_FOREGROUND ) {
        goto do_exec;
    }
    fd = open("/dev/null", O_RDWR);
    if ( fd >= 0 ) {
        dup2(fd, STDIN_FILENO);   /* 0 -> /dev/null */
        dup2(fd, STDOUT_FILENO);  /* 1 -> /dev/null */
        dup2(fd, STDERR_FILENO);  /* 2 -> /dev/null */
        if ( fd > STDERR_FILENO ) {
            close(fd);            /* 关掉多余的 fd=3 */
        }
    }

do_exec:
    #if defined(__linux__)
    #if defined(GNB_LINUX_BUILD)
    ret = execve(app_filename, argv, __environ);
    #else
    ret = execve(app_filename, argv, environ);
    #endif
    #endif

    #if defined(__APPLE__) || defined(__FreeBSD__) || defined(__OpenBSD__) || defined(__NetBSD__)
    ret = execve(app_filename, argv, environ);
    #endif

    if ( -1==ret ) {
        goto finish;
    }

finish:
    /* [注意] fork() 后子进程 execve 失败必须使用 _exit(127), 不可使用 exit():
      - exit() 为 C 标准库函数, 会刷新子进程继承自父进程的 stdio 缓冲区 (导致重复输出,TUI 下可能多吐一遍 ANSI 序列) 并误触发父进程注册的 atexit 回调;
      - _exit() 为 POSIX 系统调用, 直接终止子进程, 不刷新缓冲、不执行 atexit;
      - 退出码 127 为 Unix 约定"目标程序无法执行", 便于父进程 waitpid 区分正常退出与启动失败.
    */
    _exit(127);
    return 0;
}

void gnb_kill(pid_t pid) {
    kill(pid, SIGKILL);
}
