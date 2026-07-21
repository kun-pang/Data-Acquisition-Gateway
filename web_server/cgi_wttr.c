#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>

#include "openssl/ssl.h"
#include "server.h"
#include "epoll.h"
#include "mydebug.h"

#define ERRCOLOR ORANGE  // 活力橙

/* 有一个小时的间隔 */

extern struct WttrCache {
    double temp;            // 温度
    int    humi;            // 湿度
    char   wind[32];        // 风向和风速
    int    pres;            // 压强
    double rain;            // 降水量
    time_t last_update;     // 最后更新时间
} g_wttr;        // 在server中全局变量

int CgiWttr_handler(struct Epoll_task_s *task){
    char buf[2048] = {0};
    time_t now = time(NULL);     // 现在的时间

    if(now - g_wttr.last_update > 3600 || g_wttr.last_update == 0){
        /* 超过1个小时或者没有时间，都进行更新数据 */
        int fd[2] = {0};
        int ret = pipe(fd);
        if(ret == -1){
            ERROR(ERRCOLOR, "pipe: %s\n", strerror(errno));
            return -1;
        }

        int pid = fork();
        if(pid == -1){
            ERROR(ERRCOLOR, "fork: %s\n", strerror(errno));
            close(fd[0]);
            close(fd[1]);
            return -1;
        }

        if(pid == 0){
            close(fd[0]);
            int r = dup2(fd[1], STDOUT_FILENO);  
            if(r == -1){
                ERROR(ERRCOLOR, "dup2: %s\n", strerror(errno));
                exit(-1);
            }    
            close(fd[1]);

            /* 必须以NULL结尾 */
            r = execl("/usr/bin/curl", "curl", "-s", "--max-time", "5", "http://wttr.in/Beijing?format=%t|%h|%w|%P|%p&0", NULL);
            if(r == -1){
                ERROR(ERRCOLOR, "execl: %s\n", strerror(errno));
                exit(-1);
            }

            exit(0);

        }else{
            close(fd[1]);

            int r_len = read(fd[0], buf, sizeof(buf) - 1);
            if(r_len == -1){
                ERROR(ERRCOLOR, "read: %s\n", strerror(errno));
                kill(pid, SIGTERM);     // 通知子进程退出
                close(fd[0]);
                return -1;
            }

            buf[r_len] = '\0';
            close(fd[0]);

            sscanf(buf, "%lf%*[^|]|%d%%|%[^|]|%d%*[^|]|%lf", 
                                    &g_wttr.temp, 
                                    &g_wttr.humi, 
                                    g_wttr.wind, 
                                    &g_wttr.pres, 
                                    &g_wttr.rain
                                );
            
            g_wttr.last_update = time(NULL);
        }
    }

    /* 发送数据 */
    char response_buffer[1024] = {0};
    int body_bytes = snprintf(buf, sizeof(buf),
                                "<html>\n"
                                "<head>\n"
                                "  <meta charset=\"UTF-8\">\n"
                                "  <title>城市天气实时监控</title>\n"
                                "  <style>\n"
                                "    table { width: 50%%; border-collapse: collapse; margin: 20px auto; font-family: Arial, sans-serif; }\n"
                                "    th, td { border: 1px solid #dddddd; text-align: left; padding: 12px; }\n"
                                "    th { background-color: #008CBA; color: white; }\n" /* 换成了清爽的气象蓝色 */
                                "    tr:nth-child(even) { background-color: #f9f9f9; }\n"
                                "  </style>\n"
                                "</head>\n"
                                "<body>\n"
                                "  <h2 style=\"text-align:center;\">🌤️ 成都实时天气状态监控 </h2>\n"
                                "  <table>\n"
                                "    <tr><th>监控气象项</th><th>当前数值</th></tr>\n"
                                "    <tr><td>实时温度</td><td>%.1f °C</td></tr>\n"
                                "    <tr><td>空气湿度</td><td>%d %%</td></tr>\n"
                                "    <tr><td>风向风速</td><td>%s</td></tr>\n"
                                "    <tr><td>大气压强</td><td>%d hPa</td></tr>\n"
                                "    <tr><td>实时降水量</td><td>%.1f mm</td></tr>\n"
                                "  </table>\n"
                                "</body>\n"
                                "</html>\n",
                                g_wttr.temp, g_wttr.humi, g_wttr.wind, g_wttr.pres, g_wttr.rain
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

    int body_w = SSL_write(task->ssl, buf, body_bytes);
    if (body_w <= 0) {
        return -1;
    }

    return 0;
}