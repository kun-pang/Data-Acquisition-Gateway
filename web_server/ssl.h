#ifndef __SSL_H__
#define __SSL_H__

#include "openssl/ssl.h"
#include "epoll.h"

/* ssl连接相关操作 */

/**
 * @brief 初始化SSL库，生成SSL_CTX对象，同时比对证书和私钥
 * 
 * @return SSL_CTX* 成功,返回SSL_CTX对象;失败,返回NULL
 */
SSL_CTX *SSL_init();

/**
 * @brief 释放SSL_CTX对象
 * 
 * @param ctx SSL_CTX对象
 */
void SSL_releaseSSLCTX(SSL_CTX *ctx);

/**
 * @brief 创建SSL对象，并与fd进行绑定
 * 
 * @param ctx SSL_CTX对象
 * @param fd 文件描述符
 * @return SSL* 成功,返回SSL对象;失败,返回NULL
 */
SSL *SSL_createSSL(SSL_CTX *ctx, int fd);

/**
 * @brief 释放SSL对象
 * 
 * @param ssl SSL对象
 */
void SSL_releaseSSL(SSL *ssl);

/**
 * @brief ssl的握手，之后才能进行正常的通信
 * 
 * @param task 任务结构体
 * @return int 0,成功握手; 1,握手未完成; -1,握手失败
 */
int SSL_acceptNonblack(struct Epoll_task_s *task);
#endif