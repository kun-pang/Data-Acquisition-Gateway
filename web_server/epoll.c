#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <errno.h>
#include <unistd.h>

#include "epoll.h"
#include "mydebug.h"

#define ERRCOLOR GREEN  // 绿色

int Epoll_init(){
    int epfd = epoll_create(1);
    if(epfd == -1){
        ERROR(ERRCOLOR, "epoll_create: %s\n", strerror(errno));
        return -1;
    }

    return epfd;
}

int Epoll_add(struct Epoll_task_s *task, uint32_t events){
    struct epoll_event event;
    event.events   = events;
    event.data.ptr = task;
    int ret        = epoll_ctl(task->epfd, EPOLL_CTL_ADD, task->fd, &event);
    if(ret == -1){
        ERROR(ERRCOLOR, "epoll_ctl add: %s\n", strerror(errno));
        return -1;
    }

    return 0;
}

int Epoll_del(struct Epoll_task_s *task){
    int ret = epoll_ctl(task->epfd, EPOLL_CTL_DEL, task->fd, NULL);
    if(ret == -1){
        ERROR(RED, "epoll_ctl del: %s\n", strerror(errno));
        return -1;
    }

    if(task->data){
        free(task->data);
    }
    close(task->fd);
    free(task);

    return 0;
}

void Epoll_setNonblocked(int fd){
    /* 设置成非阻塞 */
    int arg = fcntl(fd, F_GETFL);
    arg    |= O_NONBLOCK;
    fcntl(fd, F_SETFL, arg); 
}

void Epoll_mod(struct Epoll_task_s *task, uint32_t events){
    /* 修改属性 */
    struct epoll_event ev;
    ev.events = events; 
    ev.data.ptr = task;
    epoll_ctl(task->epfd, EPOLL_CTL_MOD, task->fd, &ev);
}