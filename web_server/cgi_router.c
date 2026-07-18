#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/epoll.h>

#include "openssl/crypto.h"
#include "openssl/ssl.h"
#include "epoll.h"
#include "mydebug.h"
#include "ssl.h"

#define ERRCOLOR BLUE  // 蓝色
#define DATA_LEN 1024

static int CgiRouter_handler(struct Epoll_task_s *task){
    if(!task->data){
        /* 申请缓冲区 */
        task->data = malloc(sizeof(uint8_t) * DATA_LEN);
        if(!task->data){ return -1; }
        
        task->len = DATA_LEN;
        task->pos = 0;
    }

    /* 解析https请求 */
    
    /* 响应https */

    return 0;
}

static int CigRouter_TLSHandler(struct Epoll_task_s *task){
    /* 握手连接 */
    int ret = SSL_acceptNonblack(task);
    if(ret == -1){
        Epoll_del(task);
        return -1;
    }else if(ret == 0){
        /* 握手完成 */
        task->handler = (fun_t)CgiRouter_handler;   // 切换成真正的处理函数
        return task->handler(task);             // 直接执行真正的处理函数
    }else{
        return 1;
    }
}

int CgiRouter_initTask(int fd, int epfd, SSL_CTX *ctx){
    /* 创建并初始化任务结构体 */
    struct Epoll_task_s *task = malloc(sizeof(struct Epoll_task_s));
    if(!task){ return -1; }
    memset(task, 0, sizeof(struct Epoll_task_s));

    /* 设置成非阻塞模式 */
    Epoll_setNonblocked(fd);
    
    /* 生成SSL对象 */
    task->ssl = SSL_createSSL(ctx, fd);
    if(!task->ssl){
        ERROR(ERRCOLOR, "SSL_createSSL\n");
        free(task);
        return -1;
    }

    /* 初始化 */
    task->fd      = fd;
    task->epfd    = epfd;
    task->handler = (fun_t)CigRouter_TLSHandler; 

    /* 上树 */
    int ret = Epoll_add(task, EPOLLIN | EPOLLET);   // 边沿触发
    if(ret == -1){
        ERROR(ERRCOLOR, "Epoll_add error\n");
        SSL_releaseSSL(task->ssl);
        free(task);
        return -1;
    }

    return 0;
}