#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>

#include "epoll.h"
#include "mydebug.h"
#include "openssl/ssl.h"

#define ERRCOLOR PURPLE  // 纯正深紫

#define PARAM   5      // 读几条数据

typedef struct {
    char hitokoto[4096];     
    char from[1024];
    char from_who[100];
} CgiQuotes_t;

int CgiQuotes_handler(struct Epoll_task_s *task){
    /* 创建两根管道，1: 子 → 父 , 2:父 → 子 */
    int pipe_fd1[2] = {0};
    int pipe_fd2[2] = {0};
    int ret = pipe(pipe_fd1);
    if(ret == -1){
        ERROR(ERRCOLOR, "pipe: %s\n", strerror(errno));
        return -1;
    }
    ret = pipe(pipe_fd2);
    if(ret == -1){
        ERROR(ERRCOLOR, "pipe: %s\n", strerror(errno));
        close(pipe_fd1[0]);
        close(pipe_fd1[1]);
        return -1;
    }

    /* 创建子进程 */
    int pid = fork();
    if(pid == -1){
        ERROR(ERRCOLOR, "fork: %s\n", strerror(errno));
        close(pipe_fd1[0]);
        close(pipe_fd1[1]);
        close(pipe_fd2[0]);
        close(pipe_fd2[1]);
        return -1;
    }

    if(pid == 0){
        /* 子进程处理 */
        close(pipe_fd1[0]);     // 断开 1的读端     
        close(pipe_fd2[1]);     // 断开 2的写端

        int r = dup2(pipe_fd1[1], STDOUT_FILENO);        // 将子进程的标准输出，变成管道1写端
        if(r == -1){
            ERROR(ERRCOLOR, "dup2: %s\n", strerror(errno));
            exit(-1);
        }
        close(pipe_fd1[1]);

        r = dup2(pipe_fd2[0], STDIN_FILENO);        // 将子进程的标准输入，变成管道2读端
        if(r == -1){
            ERROR(ERRCOLOR, "dup2: %s\n", strerror(errno));
            exit(-1);
        }
        close(pipe_fd2[0]);

        r = execl("/home/siguyuan/porjects/project_web/resource/cgi/quotes_r", "./quotes_r", NULL);
        if(r == -1){
            ERROR(ERRCOLOR, "execl: %s\n", strerror(errno));
            exit(-1);
        }

        exit(0);
    }else{
        /* 父进程的处理 */
        close(pipe_fd1[1]);     // 断开 1的写端     
        close(pipe_fd2[0]);     // 断开 2的读端

        /* 向管道写数据，写参数 */
        int num = PARAM;
        ssize_t w_len=  write(pipe_fd2[1], &num, sizeof(int));
        if(w_len == -1){
            ERROR(ERRCOLOR, "write: %s\n", strerror(errno));
            kill(pid, SIGTERM);
            close(pipe_fd1[0]);
            close(pipe_fd2[1]);
            return -1;
        }

        /* 从管道读数据 */
        CgiQuotes_t *buf = malloc(sizeof(CgiQuotes_t) * 10);
        size_t total_bytes = 0;
        size_t max_bytes = sizeof(CgiQuotes_t) * 10;
        char *p_buf = (char *)buf;

        while (total_bytes < max_bytes) {
            ssize_t r = read(pipe_fd1[0], p_buf + total_bytes, max_bytes - total_bytes);
            if (r < 0) {
                if (errno == EINTR) continue; // 信号打断，重试
                perror("read pipe error");
                break;
            }
            if (r == 0) break; // 子进程已关闭管道（数据发完了）
            total_bytes += r;
        }
        close(pipe_fd1[0]); 
        close(pipe_fd2[1]); 

        double total_gb = 0, free_gb = 0, buffer_gb = 0;
        int procs = 0;

        /* 组装网页 */
        char quotes_html[4096] = {0};
        int offset = 0;
        int count = total_bytes / sizeof(CgiQuotes_t); // 计算查到的条数

        for (int i = 0; i < count; ++i) {
            offset += snprintf(quotes_html + offset, sizeof(quotes_html) - offset,
                "<div class=\"quote-card\">\n"
                "  <p class=\"hitokoto\">“ %s ”</p>\n"
                "  <p class=\"info\">—— %s 「%s」</p>\n"
                "</div>\n",
                buf[i].hitokoto, 
                buf[i].from_who[0] ? buf[i].from_who : "未知", 
                buf[i].from
            );
        }

        char html_body[8192] = {0};
        int body_bytes = snprintf(html_body, sizeof(html_body),
            "<!DOCTYPE html>\n"
            "<html>\n"
            "<head>\n"
            "  <meta charset=\"UTF-8\">\n"
            "  <title>随机名言展示</title>\n"
            "  <style>\n"
            "    body { font-family: 'Segoe UI', Tahoma, Geneva, Verdana, sans-serif; background-color: #f4f7f6; padding: 20px; }\n"
            "    .container { max-width: 600px; margin: 0 auto; }\n"
            "    .quote-card { background: #fff; border-radius: 8px; padding: 20px; margin-bottom: 15px; box-shadow: 0 2px 5px rgba(0,0,0,0.1); }\n"
            "    .hitokoto { font-size: 1.1em; color: #333; line-height: 1.6; margin-bottom: 10px; }\n"
            "    .info { text-align: right; color: #777; font-size: 0.9em; font-style: italic; }\n"
            "  </style>\n"
            "</head>\n"
            "<body>\n"
            "  <div class=\"container\">\n"
            "    <h2 style=\"text-align:center; color:#444;\">📜 随机名言推荐</h2>\n"
            "    %s\n" 
            "  </div>\n"
            "</body>\n"
            "</html>\n",
            quotes_html
        );

        task->res->body_len = body_bytes;

        /* 组装头 */
        char response_buffer[2048] = {0};
        int response_bytes = snprintf(response_buffer, sizeof(response_buffer), 
            "HTTP/1.1 %d %s\r\n"
            "Content-Type: %s; charset=utf-8\r\n"
            "Content-Length: %d\r\n"
            "\r\n",     
            task->res->status_code, 
            task->res->status_msg,
            task->res->content_type,
            task->res->body_len
        );

        /* 通过 SSL 发送响应 */
        if (SSL_write(task->ssl, response_buffer, response_bytes) <= 0) {
            return -1;
        }

        if (SSL_write(task->ssl, html_body, body_bytes) <= 0) {
            return -1;
        }

        free(buf);
    }

    return 0;
}