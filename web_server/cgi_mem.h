#ifndef __CGI_MEM_H__
#define __CGI_MEM_H__

/* 获取PC内存信息 */

#include "epoll.h"

/**
 * @brief 内存获取，并发送信息
 * 
 * @param task 任务结构体
 * @return int 失败返回-1,成功返回0
 */
int CgiMem_handler(struct Epoll_task_s *task);

#endif