#ifndef __SERVER_H__
#define __SERVER_H__

#include "openssl/ssl.h"

/* 服务器 */

/**
 * @brief 创建并初始化监听文件描述符
 * 
 * @return int 成功,返回 非负fd ;失败,返回 -1
 */
int Server_initListen();

/**
 * @brief 服务器循环监听函数
 * 
 * @param listen_fd 监听fd
 * @param epfd epoll fd
 * @param ctx SSL_CTX对象
 */
void Server_loop(int listen_fd, int epfd, SSL_CTX *ctx);

#endif