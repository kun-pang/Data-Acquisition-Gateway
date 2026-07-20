#ifndef __CGI_WTTR_H__
#define __CGI_WTTR_H__

/* 获取成都的天气信息 */
#include "epoll.h"

/**
 * @brief 获取成都的天气信息
 * 
 * @param task 任务结构体
 * @return int 成功,返回0;失败,返回-1
 */
int CgiWttr_handler(struct Epoll_task_s *task); 

#endif