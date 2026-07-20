#ifndef __CGI_ROUTER_H__
#define __CGI_ROUTER_H__

#include "epoll.h"
#include "openssl/ssl.h"

/* cgi的路由（进行选择cgi程序） */

typedef int (*cgi_fun_t)(struct Epoll_task_s *);

/* 创建路由表结构体 */
typedef struct  CgiRouter_router_s{
    char      path[128];  // 传过来的cgi模块名
    cgi_fun_t handler;    // cgi资源对应的处理函数
}CgiRouter_Router_t;


/**
 * @brief 创建普通fd的任务结构体
 * 
 * @param fd 文件描述符
 * @param epfd epoll的文件描述符
 * @param ctx SSL_CTX对象
 * @return int 成功,返回0; 失败,返回-1
 */
int CgiRouter_initTask(int fd, int epfd, SSL_CTX *ctx);

#endif