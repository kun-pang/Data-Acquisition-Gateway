#ifndef __HTTP_PROTOCOL_H__
#define __HTTP_PROTOCOL_H__

#include <stdint.h>

struct Epoll_task_s;        // 解决环路问题

#define PARSE_SUCCESS               0   // 解析成功
#define ERR_EMPTY_REQUEST          -1   // 空请求或缓冲区无数据
#define ERR_INVALID_METHOD         -2   // 不支持或不合法的请求方法 (非 GET/POST)
#define ERR_URL_NOT_FOUND          -3   // 找不到 URL 分隔符
#define ERR_URL_TOO_LONG           -4   // URL 长度超过接收缓冲区
#define ERR_VERSION_NOT_FOUND      -5   // 找不到 HTTP 版本号
#define ERR_POST_NO_CONTENT_LEN    -6   // POST 请求缺失 Content-Length 头部
#define ERR_POST_INVALID_LEN       -7   // Content-Length 的值不合法
#define ERR_BODY_NOT_FOUND         -8   // 找不到 HTTP 请求体 (未找到 \r\n\r\n)
#define ERR_BODY_INCOMPLETE        -9   // 请求体数据不完整 (实际接收长度小于 Content-Length)

#define ERR_HTTP_NOT_FOUND        -10   // 静态资源文件或 CGI 路由不存在
#define ERR_HTTP_INTERNAL_SERVER  -100  // 服务端内部错误

#define HPROTO_TYPE_HTML  1   // html文件
#define HPROTO_TYPE_JSON  2   // JSON文件

/* http协议解析 */
/* 请求头结构 */
typedef struct {
    /* 请求行 */
    char method[10];  // 请求类型，get / post
    char url[256];    // 资源的原始路径
    char path[128];   // 请求的文件名

    /* 请求头（POST专属） */
    int  length;      // 正文长度

    /* 请求的正文 */
    char *body;       // 正文内容
} HProto_request_t;

/* 响应头结构 */
typedef struct {
    int  status_code;       // 状态码：如 200, 404, 500
    char status_msg[32];    // 状态描述

    char content_type[64];  // 返回给浏览器的格式：如 "application/json; charset=utf-8"
    
    char *body;             // 准备写回给浏览器的正文数据（如 HTML 或 JSON 字符串）
    int   body_len;         // 正文的实际长度
} HProto_response_t;

/**
 * @brief 创建请求头
 * 
 * @return HProto_request_t* 成功,返回请求头;失败,返回NULL 
 */
HProto_request_t *HProto_createReq();       

/**
 * @brief 销毁请求头
 * 
 * @param req 请求头结构体
 */
void HProto_freeReq(HProto_request_t *req);

/**
 * @brief 创建响应头
 * 
 * @return HProto_response_t* 成功,返回响应头;失败,返回NULL 
 */
HProto_response_t *HProto_createRes();

/**
 * @brief 销毁响应头
 * 
 * @param res 响应头结构体
 */
void HProto_freeRes(HProto_response_t *res);

/**
 * @brief 解析客户端请求数据包
 * 
 * @param task 任务结构体
 * @param req 请求头结构体，内部存放解析的数据
 * @param recv_len 接收的数据长度
 * @return int 成功,返回0;失败,返回<0（头文件上方查看具体对应的错误）
 */
int HProto_parseReq(struct Epoll_task_s *task, int recv_len);

/**
 * @brief 构造响应头结构体的头部
 * 
 * @param res 响应头结构体的头部
 * @param ret_code 解析请求头的错误码
 * @param type 文件类型
 */
void HProto_resHead(HProto_response_t *res, int ret_code, int type);
#endif