#include "listen.h"
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <errno.h>
#include <unistd.h>

#include "epoll.h"
#include "mydebug.h"
#include "cgi_router.h"

#define ERRCOLOR YELLOW  // 黄色

static void Listen_free(struct Epoll_task_s *task){
    if(!task){ return; }

    Epoll_del(task);

    free(task);
}

static int Listen_handler(struct Epoll_task_s *task){
    /* 触发监听fd后，执行的任务 */
    int new_fd = accept(task->fd, NULL, NULL);
    if(new_fd == -1){
        ERROR(ERRCOLOR, "accept: %s\n", strerror(errno));
        return 0;
    }

    /* 调用对应的路由结构体 */
    int ret = CgiRouter_initTask(new_fd, task->epfd, task->ctx);
    if(ret == -1){
        close(new_fd);
        return 0;
    }

    DEBUG(WHITE, "new_fd success!\n");

    return 0;
}  

int Listen_initTask(int listen_fd, int epfd, SSL_CTX *ctx){
    /* 初始化任务结构体 */
    struct Epoll_task_s *task = malloc(sizeof(struct Epoll_task_s));
    if(!task){ return -1; }

    memset(task, 0, sizeof(struct Epoll_task_s));

    task->fd          = listen_fd;
    task->epfd        = epfd;
    task->ctx         = ctx;
    task->handler     = (fun_t)Listen_handler; 
    task->del_handler = (fun_del_t)Listen_free; 

    /* 上树 */
    int ret = Epoll_add(task, EPOLLIN);     // 监听水平触发
    if(ret == -1){
        ERROR(ERRCOLOR, "Epoll_add: %s\n", strerror(errno));
        free(task);
        return -1;
    }

    /* 注册处理信号 */

    DEBUG(WHITE, "listen fd add epoll!\n");

    return 0;
}
