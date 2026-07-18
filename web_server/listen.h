#ifndef __LISTEN_H__
#define __LISTEN_H__

#include "listen.h"
#include "epoll.h"

/* 监听相关的任务 */

/**
 * @brief 创建监听的任务结构体
 * 
 * @param listen_fd 监听文件描述符
 * @param epfd epoll文件描述符
 * @param ctx SSL_CTX对象
 * @return int 成功,返回 非负fd ;失败,返回 -1
 */
int Listen_initTask(int listen_fd, int epfd,SSL_CTX *ctx);

/**
 * @brief 销毁在堆区创建的任务结构体
 * 
 */
void Listen_free(struct Epoll_task_s *task);

#endif