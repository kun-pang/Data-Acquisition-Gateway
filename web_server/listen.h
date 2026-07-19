#ifndef __LISTEN_H__
#define __LISTEN_H__

#include "epoll.h"

/* 监听相关的任务 */

/**
 * @brief 创建监听的任务结构体
 * 
 * @param listen_fd 监听文件描述符
 * @param epfd epoll文件描述符
 * @param ctx SSL_CTX对象
 * @return int 无论失败成功都为0
 */
int Listen_initTask(int listen_fd, int epfd,SSL_CTX *ctx);

#endif