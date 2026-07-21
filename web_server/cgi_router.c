#include "cgi_router.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <errno.h>
#include <sys/stat.h>


#include "openssl/crypto.h"
#include "openssl/ssl.h"
#include "epoll.h"
#include "mydebug.h"
#include "ssl.h"
#include "http_protocol.h"
#include "cgi_mem.h"
#include "cgi_wttr.h"
#include "cgi_quotes.h"

#define ERRCOLOR BLUE  // 青色
#define DATA_LEN 1024

static void CgiRouter_freeTask(struct Epoll_task_s *task){
    if (!task) return;
    
    if (task->fd > 0) {
        Epoll_del(task); // 内部执行 epoll_ctl(DEL) 和 close(fd)
    }
    
    if (task->ssl) {
        SSL_releaseSSL(task->ssl);
    }
    
    if (task->data) free(task->data);
    if (task->req)  free(task->req);
    if (task->res)  free(task->res);
    
    free(task);
}

static int CgiRouter_sendError(struct Epoll_task_s *task, int status_code){
    if(strncmp(task->req->method, "GET", 3) == 0){
        HProto_resHead(task->res, status_code, HPROTO_TYPE_HTML);
    }else{
        HProto_resHead(task->res, status_code, HPROTO_TYPE_JSON);
    }
    task->res->body_len = 0; 

    /* 清空并复用缓冲区组装报文 */
    memset(task->data, 0, task->len);
    int bytes_written = snprintf((char *)task->data, task->len, 
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %d\r\n"
        "\r\n", 
        task->res->status_code, 
        task->res->status_msg, 
        task->res->content_type, 
        task->res->body_len
    );

    if (bytes_written >= task->len || bytes_written < 0) {
        return -1; 
    }

    /* 发送错误报文 */
    int w_len = SSL_write(task->ssl, task->data, bytes_written);
    if (w_len <= 0) {
        int ssl_err = SSL_get_error(task->ssl, w_len);
        if (ssl_err == SSL_ERROR_WANT_WRITE || ssl_err == SSL_ERROR_WANT_READ) {
            DEBUG(WHITE, "Send error response blocked by peer kernel. Dropping.\n");
        } else {
            ERROR(ERRCOLOR, "SSL_write error during error response\n");
        }
    } else {
        DEBUG(WHITE, "Sent HTTP Error %d to client successfully.\n", status_code);
    }

    return -1; 
}

static int CgiRouter_stHandler(struct Epoll_task_s *task, int status_code){
    /* 静态资源处理 */
    /* 拼接真正的路径 */
    char real_path[512] = {0};
    snprintf(real_path, sizeof(real_path), "/home/siguyuan/porjects/project_web/resource%s", task->req->path);

    /* 先获取文件大小 */
    struct stat buf;
    memset(&buf, 0, sizeof(buf));
    int f_ret = stat(real_path, &buf);
    if(f_ret == -1){
        ERROR(ERRCOLOR, "stat: %s\n", strerror(errno));
        return CgiRouter_sendError(task, ERR_HTTP_NOT_FOUND);
    }

    task->res->body_len = buf.st_size;

    /* 组装并发送头部数据 */
    int fd = open(real_path, O_RDONLY );
    if(fd == -1){
        ERROR(ERRCOLOR, "open: %s\n", strerror(errno));
        return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER);
    }

    HProto_resHead(task->res, status_code, HPROTO_TYPE_HTML);

    char head_buf[1024] = {0};
    int head_bytes = snprintf(head_buf , sizeof(head_buf), 
                        "HTTP/1.1 %d %s\r\n"
                                "Content-Type: %s\r\n"
                                "Content-Length: %d\r\n"
                                "\r\n",     
                                task->res->status_code, 
                                task->res->status_msg,
                                task->res->content_type,
                                task->res->body_len
                    );
    int head_w = SSL_write(task->ssl, head_buf, head_bytes);
    if (head_w <= 0) {
        close(fd);
        return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER);
    }

    /* 发送正文数据 */
    char body_buf[4096] = {0};
    ssize_t r_len = 0;
    int total_body_sent = 0;

    r_len = read(fd, body_buf, sizeof(body_buf));   

    while (r_len > 0) {
        int body_w = SSL_write(task->ssl, body_buf, r_len);
        if (body_w > 0) {
            total_body_sent += body_w;
            if (body_w < r_len) {
                close(fd);
                return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER);
            }
        } 
        else {
            int ssl_err = SSL_get_error(task->ssl, body_w);
            if (ssl_err == SSL_ERROR_WANT_WRITE || ssl_err == SSL_ERROR_WANT_READ) {
                close(fd);
                return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER); 
            }
            ERROR(ERRCOLOR, "SSL_write body error\n");
            close(fd);
            return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER);
        }

        r_len = read(fd, body_buf, sizeof(body_buf));   
    }

    if (r_len == -1) {
        ERROR(ERRCOLOR, "read file error: %s\n", strerror(errno));
        close(fd);
        return CgiRouter_sendError(task, ERR_HTTP_INTERNAL_SERVER);
    }

    DEBUG(WHITE, "Static file sent completely. Total body: %d bytes\n", total_body_sent);
    close(fd);

    return 0;   
}

/* 路由表 */
/* 任何模块都需注册后才能使用 */
/* 这里可以直接使用目录，通过目录 + http传入的参数路径名 去找对应的CGI程序 */
CgiRouter_Router_t table[] = {
    {"/cgi/mem", CgiMem_handler},
    {"/cgi/wttr", CgiWttr_handler},
    {"/cgi/quotes", CgiQuotes_handler}
};

static int CgiRouter_dynHandler(struct Epoll_task_s *task, int status_code){
    /* 动态资源处理 */
    /* 去路由表中比对，模块对应的真实程序路径 */
    int table_len = sizeof(table) / sizeof(table[0]);
    int pos       = -1;      // 记录对应的位置
    for(int i = 0; i < table_len; ++i){
        if(strncmp(task->req->path, table[i].path, strlen(table[i].path)) == 0){
            pos = i;
            break;
        }
    }

    if(pos == -1){
        /* 未找到 */
        return CgiRouter_sendError(task, ERR_HTTP_NOT_FOUND);
    }else{
        /* 找到了，执行对应的程序 */
        int ret = table[pos].handler(task);
        if(ret == -1){
            return CgiRouter_sendError(task, ERR_HTTP_NOT_FOUND);
        }else{
            return ret;
        }
    }
}

static int CgiRouter_handler(struct Epoll_task_s *task){
    if(!task->data){        // 首次进入需要申请对应的结构体
        /* 申请缓冲区 */
        task->data = malloc(sizeof(uint8_t) * DATA_LEN);
        if(!task->data){ return -1; }
        
        task->len = DATA_LEN;
        task->pos = 0;

        /* 申请请求头 */
        task->req = malloc(sizeof(HProto_request_t));
        if(!task->req){
            free(task->data);
            return -1;
        }

        /* 申请响应头 */
        task->res = malloc(sizeof(HProto_response_t));
        if(!task->res){
            free(task->data);
            free(task->req);
            return -1;
        }
    }

    /* 获取数据 */
    int reec_len = SSL_read(task->ssl, task->data, DATA_LEN);
    if(reec_len <= 0){
        int err = SSL_get_error(task->ssl, reec_len);
        if (err != SSL_ERROR_WANT_READ) {
            // 对方关闭连接或发生错误
            Epoll_del(task);
            CgiRouter_freeTask(task);
            return -1;
        }
        /* 没有接收完成，等待下一次进行处理 */
        return 1;
    }else{
        /* 解析https请求 */
        int req_ret = HProto_parseReq(task, reec_len);

        /* 清空task->data缓冲区,准备发送 */
        memset(task->data, 0, task->len);
        task->pos = 0;

        /* 简单动静态资源区分 */
        int is_dyn = 0;     // 不是动态资源
        char *p = strstr(task->req->path, "cgi/");
        if(p){
            is_dyn = 1;     // 是动态资源
        }
        
        if(req_ret < 0){
            CgiRouter_sendError(task, req_ret);
        }else{
            /* 根据动静态资源开启子进程，进行资源的获取 */
            if(is_dyn){
                /* 动态资源处理 */
                CgiRouter_dynHandler(task, req_ret);
                return -1;
            }else{
                /* 静态资源处理 */
                CgiRouter_stHandler(task, req_ret);
                return -1;
            }
        }

    }

    return -1;      // 默认执行完，让外部销毁
}

static int CigRouter_TLSHandler(struct Epoll_task_s *task){
    /* 握手连接 */
    int ret = SSL_acceptNonblack(task);
    if(ret == -1){
        return -1;
    }else if(ret == 0){
        /* 握手完成 */
        task->handler = (fun_t)CgiRouter_handler;   // 切换成真正的处理函数
        return task->handler(task);             // 直接执行真正的处理函数
    }else{
        return 1;
    }
}

int CgiRouter_initTask(int fd, int epfd, SSL_CTX *ctx){
    /* 创建并初始化任务结构体 */
    struct Epoll_task_s *task = malloc(sizeof(struct Epoll_task_s));
    if(!task){ return -1; }
    memset(task, 0, sizeof(struct Epoll_task_s));

    /* 设置成非阻塞模式 */
    Epoll_setNonblocked(fd);
    
    /* 生成SSL对象 */
    task->ssl = SSL_createSSL(ctx, fd);
    if(!task->ssl){
        ERROR(ERRCOLOR, "SSL_createSSL\n");
        free(task);
        return -1;
    }

    /* 初始化 */
    task->fd          = fd;
    task->epfd        = epfd;
    task->handler     = (fun_t)CigRouter_TLSHandler; 
    task->del_handler = (fun_del_t)CgiRouter_freeTask;

    /* 上树 */
    int ret = Epoll_add(task, EPOLLIN | EPOLLET);   // 边沿触发
    if(ret == -1){
        ERROR(ERRCOLOR, "Epoll_add error\n");
        SSL_releaseSSL(task->ssl);
        free(task);
        return -1;
    }

    return 0;
}