#include <errno.h>
#include <signal.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>

#include "mydebug.h"
#include "server.h"
#include "epoll.h"

#define ERRCOLOR        RED        // 红色为该模块的错误提示
#define LISTEN_PORT     8443       // 监听描述符绑定的端口

static volatile sig_atomic_t g_server_run = 1;    // 正在运行 sig_atomic_t保证绝对不会被信号（Signal）中断

/* 全局变量，减少访问`wttr.in`的次数 */
struct WttrCache {
    double temp;            // 温度
    int    humi;            // 湿度
    char   wind[32];        // 风向和风速
    int    pres;            // 压强
    double rain;            // 降水量
    time_t last_update;     // 最后更新时间
} g_wttr;   

static void Server_sigHandler(int sig){
    g_server_run = 0;
}

int Server_initListen(){
    /* 初始化监听socket文件描述符 */
    int listen_fd =  socket(AF_INET, SOCK_STREAM, 0);
    if(listen_fd == -1){
        ERROR(ERRCOLOR, "socket: %s\n", strerror(errno));
        return -1;
    }

    /* 解决2MSL */
    int optval = 1;
    int ret    = setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));
    if(ret == -1){
        ERROR(ERRCOLOR, "setsockopt: %s\n", strerror(errno));
        close(listen_fd);
        return -1;
    }

    /* 绑定 */
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(LISTEN_PORT);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    ret = bind(listen_fd, (const struct sockaddr *)&addr, sizeof(addr));
    if(ret == -1){
        ERROR(ERRCOLOR, "bind: %s\n", strerror(errno));
        close(listen_fd);
        return -1;
    }

    /* 设置成监听 */
    ret = listen(listen_fd, 5);
    if(ret == -1){
        ERROR(ERRCOLOR, "listen: %s\n", strerror(errno));
        close(listen_fd);
        return -1;
    }


    DEBUG(WHITE, "listen fd success!\n");

    return listen_fd;
}

void Server_loop(int listen_fd, int epfd, SSL_CTX *ctx){
    signal(SIGINT, Server_sigHandler);
    signal(SIGTERM, Server_sigHandler);

    /* epoll等待 */
    int ret= 0;
    struct epoll_event events[5];

    DEBUG(WHITE, "execute server loop!\n");

    while (g_server_run) {
        memset(events, 0, sizeof(events)); 
        ret = epoll_wait(epfd, events, sizeof(events) / sizeof(events[0]), 1000);     // 超时1秒
        if(ret == -1){
            if (errno == EINTR) {
                continue;   // ctrl + c 属于正常退出，不打印错误信息
            }
            ERROR(ERRCOLOR, "epoll_wait: %s\n", strerror(errno));
            continue;
        }

        for(int i = 0; i < ret; ++i){
            struct Epoll_task_s *task = events[i].data.ptr;
            if(!task){
                continue;
            }

            int handler_ret = task->handler(task);
            if(handler_ret == -1){
                ERROR(ERRCOLOR, "[%d]:task->handler destroy!\n",task->fd);
                if (task->del_handler) {
                    task->del_handler(task); 
                }
                continue;
            }
        }
            
    }

    DEBUG(WHITE, "Server is stopping, starting cleanup...\n");

    // 原理：利用超时时间为 0 的 epoll_wait，强行把当前树上所有还活着、有事件的 fd 全部捞出来释放
    int leftover_cnt = 0;
    while ((leftover_cnt = epoll_wait(epfd, events, 5, 0)) > 0) {
        for (int i = 0; i < leftover_cnt; ++i) {
            struct Epoll_task_s *task = events[i].data.ptr;
            if (task) {
               task->del_handler(task);
            }
        }
    }
    DEBUG(WHITE, "All active client connections cleared.\n");

    DEBUG(WHITE, "Epoll instance closed. Server exit gracefully.\n");
}
