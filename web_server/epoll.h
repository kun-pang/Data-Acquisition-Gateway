#ifndef __EPOLL_H__
#define __EPOLL_H__

#include <stdint.h>

#include "http_protocol.h"
#include "openssl/ssl.h"

/* epoll 相关的处理 */

typedef int (*fun_t)(void *arg);
typedef void (*fun_del_t)(void *arg);

/* 任务结构体 */
struct Epoll_task_s{
    int 	 			fd;			    // 该任务操作的IO对象对应文件描述符
	int      			epfd;		    // 该任务最终靠epoll对象进行 ADD DEL
	SSL                *ssl;			// 该任务绑定的SSL对象
	SSL_CTX            *ctx;			// 该任务绑定的SSL_CTX对象
	uint8_t            *data;			// 该任务维护的缓存区首地址
	int      			len;			// 该任务维护的缓存区的长度
	int      			pos;			// 该任务维护的缓存区的当前索引号
	HProto_request_t   *req;			// 该任务维护的请求头
	HProto_response_t  *res;			// 该任务维护的响应头
	fun_t               handler;		// 该任务一旦触发，应该执行哪个函数 
	fun_del_t           del_handler;    // 该任务一旦触发，执行销毁函数 
};

/**
 * @brief 初始化epoll文件描述符
 * 
 * @return int 成功,返回 非负fd ;失败,返回 -1
 */
int Epoll_init();

/**
 * @brief 将fd添加到epoll的树结构中（上树操作）
 * 
 * @param task fd对应的任务体
 * @param events 对应的数据
 * @return int 成功,返回 0 ;失败,返回 -1
 */
int Epoll_add(struct Epoll_task_s *task,uint32_t events);

/**
 * @brief 将fd从epoll的树结构中删除（下树操作）
 * 
 * @param task fd对应的任务体
 * @return int 成功,返回 0 ;失败,返回 -1
 */
int Epoll_del(struct Epoll_task_s *task);

/**
 * @brief 将fd设置成非阻塞模式，监听fd不需要设置
 * 
 * @param fd 需要设置的普通fd
 */
void Epoll_setNonblocked(int fd);

/**
 * @brief 修改fd对应的epoll属性
 * 
 * @param task 任务结构体
 * @param events 修改的属性
 */
void Epoll_mod(struct Epoll_task_s *task, uint32_t events);

#endif