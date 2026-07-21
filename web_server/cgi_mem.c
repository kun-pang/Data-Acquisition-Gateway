#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>

#include "epoll.h"
#include "mydebug.h"
#include "openssl/ssl.h"

#define ERRCOLOR PINK  // 少女粉

int CgiMem_handler(struct Epoll_task_s *task){
    /* 创建一根管道，子 → 父 */
    int pipe_fd[2] = {0};
    int ret = pipe(pipe_fd);
    if(ret == -1){
        ERROR(ERRCOLOR, "pipe: %s\n", strerror(errno));
        return -1;
    }

    /* 创建子进程 */
    int pid = fork();
    if(pid == -1){
        ERROR(ERRCOLOR, "fork: %s\n", strerror(errno));
        close(pipe_fd[0]);
        close(pipe_fd[1]);
        return -1;
    }

    if(pid == 0){
        /* 子进程处理 */
        close(pipe_fd[0]);     

        int r = dup2(pipe_fd[1], STDOUT_FILENO);        // 将子进程的标准输出，变成管道写端
        if(r == -1){
            ERROR(ERRCOLOR, "dup2: %s\n", strerror(errno));
            exit(-1);
        }
        close(pipe_fd[1]);

        r = execl("/home/siguyuan/porjects/project_web/resource/cgi/mem", "./mem", NULL);
        if(r == -1){
            ERROR(ERRCOLOR, "execl: %s\n", strerror(errno));
            exit(-1);
        }
        
        exit(0);
    }else{
        /* 父进程的处理 */
        close(pipe_fd[1]);

        /* 从管道读数据 */
        char buf[1024] = {0};
        int r_len = read(pipe_fd[0], buf, sizeof(buf));
        if(r_len == -1){
            ERROR(ERRCOLOR, "read: %s\n", strerror(errno));
            kill(pid, SIGTERM);     // 通知子进程退出
            close(pipe_fd[0]);
            return -1;
        }
        
        buf[r_len] = '\0';
        close(pipe_fd[0]); // 读完立刻关闭读端

        double total_gb = 0, free_gb = 0, buffer_gb = 0;
        int procs = 0;

        sscanf(buf, "%lf\r%lf\r%lf\r%d", &total_gb, &free_gb, &buffer_gb, &procs);     // sscanf()不支持 %.2f 这种形式

        /* 组装网页 */
        char response_buffer[2048] = {0};
        char html_body[2048] = {0};

        int body_bytes = snprintf(html_body, sizeof(html_body),
            "<html>\n"
            "<head>\n"
            "  <meta charset=\"UTF-8\">\n"
            "  <title>服务器内存状态</title>\n"
            "  <style>\n"
            "    table { width: 50%%; border-collapse: collapse; margin: 20px auto; font-family: Arial, sans-serif; }\n"
            "    th, td { border: 1px solid #dddddd; text-align: left; padding: 12px; }\n"
            "    th { background-color: #4CAF50; color: white; }\n"
            "    tr:nth-child(even) { background-color: #f2f2f2; }\n"
            "  </style>\n"
            "</head>\n"
            "<body>\n"
            "  <h2 style=\"text-align:center;\">💾 实时系统状态监控</h2>\n"
            "  <table>\n"
            "    <tr><th>监控项</th><th>当前数值</th></tr>\n"
            "    <tr><td>总物理内存</td><td>%.2f GB</td></tr>\n"
            "    <tr><td>空闲物理内存</td><td>%.2f GB</td></tr>\n"
            "    <tr><td>缓冲/缓存内存</td><td>%.2f GB</td></tr>\n"
            "    <tr><td>当前运行进程数</td><td>%d 个</td></tr>\n"
            "  </table>\n"
            "</body>\n"
            "</html>\n",
            total_gb, free_gb, buffer_gb, procs
        );

        task->res->body_len = body_bytes;

        int response_bytes = snprintf(response_buffer , sizeof(response_buffer), 
                                    "HTTP/1.1 %d %s\r\n"
                                            "Content-Type: %s\r\n"
                                            "Content-Length: %d\r\n"
                                            "\r\n",     
                                            task->res->status_code, 
                                            task->res->status_msg,
                                            task->res->content_type,
                                            task->res->body_len
                                    );

        int head_w = SSL_write(task->ssl, response_buffer, response_bytes);
        if (head_w <= 0) {
            return -1;
        }

        int body_w = SSL_write(task->ssl, html_body, body_bytes);
        if (body_w <= 0) {
            return -1;
        }
    }

    return 0;
}