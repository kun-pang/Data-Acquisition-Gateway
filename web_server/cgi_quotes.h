#ifndef __CGI_QUOTES_H__
#define __CGI_QUOTES_H__

/* 获取数据库数据 */

#include "epoll.h"

/**
 * @brief 内存获取，并发送信息
 * 
 * @param task 任务结构体
 * @return int 失败返回-1,成功返回0
 */
int CgiQuotes_handler(struct Epoll_task_s *task);

#endif