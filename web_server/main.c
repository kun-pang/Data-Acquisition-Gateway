#include <signal.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

#include "openssl/crypto.h"
#include "server.h"
#include "epoll.h"
#include "listen.h"
#include "ssl.h"

/* 服务端 总框架 */

void handler(int sig){
    /* 回收子进程资源，防止僵尸进程 */
    wait(NULL); 
}

int main(int argc, char *argv[]){
    /* 初始化TCP服务 */
    int listen_fd = Server_initListen();
    if(listen_fd == -1){ goto err0; }

    /* 初始化epoll */
    int epfd = Epoll_init();
    if(epfd == -1){ goto err1; }

    /* 初始化SSL_CTX对象 */
    SSL_CTX *ctx = SSL_init();
    if(!ctx){ goto err2; }

    /* 监听上树 */
    int ret = Listen_initTask(listen_fd, epfd, ctx);
    if(ret == -1){ goto err3; }

    /* 启用子进程退出信号 */
    signal(SIGCHLD,  handler);

    /* 循环监听 */
    Server_loop(listen_fd, epfd, ctx);


err3:
    SSL_releaseSSLCTX(ctx); 
err2:
    close(epfd);
err1:
    close(listen_fd);
err0:
    return 0;
}