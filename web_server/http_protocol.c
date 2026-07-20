#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "epoll.h"
#include "mydebug.h"
#include "http_protocol.h"


#define ERRCOLOR CYAN  // 青色


HProto_request_t *HProto_createReq(){
    HProto_request_t *req = malloc(sizeof(HProto_request_t));
    if(!req){ return NULL; }

    memset(req, 0, sizeof(HProto_request_t));

    return req;
}

void HProto_freeReq(HProto_request_t *req){
    if(req){
        free(req);
    }
}

HProto_response_t *HProto_createRes(){
    HProto_response_t *res = malloc(sizeof(HProto_response_t));
    if(!res){ return NULL; }

    memset(res, 0, sizeof(HProto_response_t));

    return res;
}

void HProto_freeRes(HProto_response_t *res){
    if(res){
        if(res->body){
            free(res->body);
        }
        free(res);
    }
}

int HProto_parseReq(struct Epoll_task_s *task, int recv_len){
    char *start = (char *)task->data;

    /* 处理头部的请求类型 */
    char *method_end = strchr(start, ' ');
    if (method_end == NULL) {
        return ERR_INVALID_METHOD;
    }

    int method_len = method_end - start;
    if (method_len == 3 && strncmp(start, "GET", 3) == 0) {
        strcpy(task->req->method, "GET");
    } else if (method_len == 4 && strncmp(start, "POST", 4) == 0) {
        strcpy(task->req->method, "POST");
    } else {
        return ERR_INVALID_METHOD; // 不支持的 Method
    }
    
    /* 处理资源路径 */
    const char *url_start = method_end + 1;
    const char *url_end   = strchr(url_start, ' '); // 找到 URL 后面那个空格
    if (url_end == NULL) {
        return ERR_URL_NOT_FOUND;
    }

    int url_len = url_end - url_start;
    if (url_len >= sizeof(task->req->url)) {
        return ERR_URL_TOO_LONG; // 防止缓冲区溢出
    }
    
    snprintf(task->req->url, url_len + 1, "%s", url_start);   // 手动限制长度

    /* 获取实际的path */
    const char *query_start = memchr(url_start, '?', url_len);    // 根据长度搜索，非字符串区域
    
    int path_len = query_start ? (query_start - url_start) : url_len;   // 如果存在?,那么拷贝？前面的数据;如果不存在,拷贝全部的url
    snprintf(task->req->path, path_len + 1, "%s", url_start);

    if (strncmp(url_end + 1, "HTTP/", 5) != 0) {
        return ERR_VERSION_NOT_FOUND;
    }

    /* 处理正文部分（post 相关）  */
    if (strcmp(task->req->method, "POST") == 0) {
        const char *cl_ptr = strstr(start, "Content-Length: ");
        if (cl_ptr == NULL) {
            return ERR_POST_NO_CONTENT_LEN; 
        }

        task->req->length = atoi(cl_ptr + 16); // 解析长度值
        if (task->req->length < 0) {
            return ERR_POST_INVALID_LEN;
        }

        const char *body_start = strstr(start, "\r\n\r\n");       // 寻找请求头和正文的分隔符 "\r\n\r\n"
        if (body_start == NULL) {
            return ERR_BODY_NOT_FOUND;
        }
        body_start += 4; // 跳过 "\r\n\r\n"

        // 验证我们实际接收到的总数据，是否足够正文的长度
        int header_len = body_start - start;
        int actual_body_len = recv_len - header_len;        // 接收的数据 - 头部长度
        if (actual_body_len < task->req->length) {                // 还要剩余数据没有收完
            return ERR_BODY_INCOMPLETE; // 数据没收全，需要等待下次继续 read
        }

        // 成功定位正文
        task->req->body = (char *)body_start;
    } else {
        // GET 请求没有 body
        task->req->length = 0;
        task->req->body = NULL;
    }

    return PARSE_SUCCESS;
}

void HProto_resHead(HProto_response_t *res, int ret_code, int type){
    /* 对响应头进行构造 */
    memset(res->status_msg, 0, sizeof(res->status_msg));    // 先清0
    memset(res->content_type, 0, sizeof(res->content_type));

    if(type == HPROTO_TYPE_HTML){
        snprintf(res->content_type, sizeof(res->content_type), "text/html; charset=UTF-8");
    }else{
        snprintf(res->content_type, sizeof(res->content_type), "application/json; charset=UTF-8");
    }

    switch (ret_code) {
        case PARSE_SUCCESS: // 0
            res->status_code = 200;
            strncpy(res->status_msg, "OK", sizeof(res->status_msg) - 1);
            break;

        case ERR_EMPTY_REQUEST: // -1
            res->status_code = 400;
            strncpy(res->status_msg, "Bad Request", sizeof(res->status_msg) - 1);
            break;

        case ERR_INVALID_METHOD: // -2
            // 对于不支持的请求方法，HTTP 协议有专属的 405 状态码
            res->status_code = 405;
            strncpy(res->status_msg, "Method Not Allowed", sizeof(res->status_msg) - 1);
            break;

        case ERR_URL_NOT_FOUND: // -3
        case ERR_VERSION_NOT_FOUND: // -5
        case ERR_BODY_NOT_FOUND: // -8
            // 报文格式不符合 HTTP 规范，统一归为 400 坏请求
            res->status_code = 400;
            strncpy(res->status_msg, "Bad Request", sizeof(res->status_msg) - 1);
            break;

        case ERR_URL_TOO_LONG: // -4
            // 超过服务器缓冲区，使用标准的 414 状态码
            res->status_code = 414;
            strncpy(res->status_msg, "URI Too Long", sizeof(res->status_msg) - 1);
            break;

        case ERR_POST_NO_CONTENT_LEN: // -6
            // POST 请求缺失长度，使用标准的 411 状态码
            res->status_code = 411;
            strncpy(res->status_msg, "Length Required", sizeof(res->status_msg) - 1);
            break;

        case ERR_POST_INVALID_LEN: // -7
        case ERR_BODY_INCOMPLETE: // -9
            // 长度不合法或数据没传全
            res->status_code = 400;
            strncpy(res->status_msg, "Bad Request", sizeof(res->status_msg) - 1);
            break;

        case ERR_HTTP_NOT_FOUND:
            // 静态资源不存在
            res->status_code = 404;
            strncpy(res->status_msg, "Not Found", sizeof(res->status_msg) - 1);
            break;

        default:
            // 兜底处理未知错误，返回 500 服务器内部错误
            res->status_code = 500;
            strncpy(res->status_msg, "Internal Server Error", sizeof(res->status_msg) - 1);
            break;
    }
}
