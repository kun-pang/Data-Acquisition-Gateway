#include <asm-generic/socket.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h> 
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <stdint.h>
#include <sys/epoll.h>
#include <fcntl.h>

#include "openssl/crypto.h"
#include "openssl/ssl.h"
#include "openssl/err.h"

/* 非阻塞的https服务端 */

// 定义一个简单的客户端任务上下文结构体
typedef struct {
    int fd;
    SSL *ssl;
    int handshake_done; // 0: 正在握手, 1: 握手成功
} ClientTask;

int initTcpServer(uint16_t port){
    /* 创建tcp的socket文件描述符 */
    int tcp_socket = socket(AF_INET, SOCK_STREAM, 0);
    if(tcp_socket == -1){
        fprintf(stderr, "socket:%s\n", strerror(errno));
        return -1;
    }

    /* 处理2MSL问题, 端口复用 */
    int val = 1;
    int ret = setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));
    if(ret == -1){
        fprintf(stderr, "socket:%s\n", strerror(errno));
        return -1;
    }

    /* 将tcp的文件描述符与实际的IP端口进行绑定 */
    struct sockaddr_in addr;
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);   // 设置成0.0.0.0

    ret = bind(tcp_socket, (const struct sockaddr *)&addr,  sizeof(addr));
    if(ret == -1){
        fprintf(stderr, "bind:%s\n", strerror(errno));
        close(tcp_socket);
        return -1;
    }

    /* 将当前的socket设置成监听状态 */
    ret = listen(tcp_socket, 5);      // 待连接的队列最大为5条
    if(ret == -1){
        fprintf(stderr, "listen:%s\n", strerror(errno));
        close(tcp_socket);
        return -1;
    }

    fprintf(stdout, "suecss\n");

    return tcp_socket;
}

int epollCreate(){
    /* epoll创建 */
    int epfd = epoll_create(1);
    if(epfd == -1){
        fprintf(stderr, "epoll_create:%s\n", strerror(errno));
        return -1;
    }

    fprintf(stdout, "epoll suecss:%d\n", epfd);

    return epfd;
}

void addListen(int tcp_socket, int epfd){
    /* 将监听进行上树 */
    struct epoll_event ev;
	ev.events = EPOLLIN;
	ev.data.fd = tcp_socket;
    int ret = epoll_ctl(epfd, EPOLL_CTL_ADD, tcp_socket, &ev);
	if (ret == -1) {
		perror("epoll ctl");
		return;
	}

    fprintf(stdout, "l suecss\n");

	return;
}

void del(int tcp_socket, int epfd){
    /* 将监听进行上树 */
    int ret = epoll_ctl(epfd, EPOLL_CTL_DEL, tcp_socket, NULL);
	if (ret == -1) {
		perror("epoll ctl");
		return;
	}
	return;
}

 void setnonblocking(int fd) {
    /* 将新的文件描述符设置成非阻塞模式 */
	int arg = fcntl(fd, F_GETFL);
	arg |= O_NONBLOCK;
	fcntl(fd, F_SETFL, arg);
}

SSL_CTX *createSSLCTX(){
    /* 初始化ssl库 */
    /* 全局只用初始化一次 */
    SSL_library_init();
    
    /* 创建CTX对象 */
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());   // 以服务端的身份支持TLS协议 框架
    if(!ctx){
        fprintf(stderr, "SSL_CTX_new error!\n");
        return NULL;
    }

    /* 需要生成对应的证书和密钥 */

    // 加载证书
    if (SSL_CTX_use_certificate_file(ctx, "server.crt", SSL_FILETYPE_PEM) <= 0) {
        fprintf(stderr, "Error: 无法加载服务器证书 server.crt!\n");
        ERR_print_errors_fp(stderr); // 打印更详细的openssl内部错误
        SSL_CTX_free(ctx);
        return NULL;
    }

    // 加载私钥
    if (SSL_CTX_use_PrivateKey_file(ctx, "server.key", SSL_FILETYPE_PEM) <= 0) {
        fprintf(stderr, "Error: 无法加载私钥 server.key!\n");
        ERR_print_errors_fp(stderr);
        SSL_CTX_free(ctx);
        return NULL;
    }

    // 检查证书和私钥是否匹配
    if (!SSL_CTX_check_private_key(ctx)) {
        fprintf(stderr, "Error: 私钥与证书不匹配!\n");
        SSL_CTX_free(ctx);
        return NULL;
    }
    
    return ctx;
}

void releaseSSLCTX(SSL_CTX *ctx){
    if(ctx){
        SSL_CTX_free(ctx);
    }
}

SSL *createSSL(SSL_CTX *ctx, int fd){
    /* 创建SSL对象 */
    SSL *ssl = SSL_new(ctx);
    if(!ssl){
        fprintf(stderr, "SSL_new error!\n");
        return NULL;
    }
    
    /* 进行绑定 */
    int ret = SSL_set_fd(ssl, fd);
    if(!ret){
        fprintf(stderr, "SSL_set_fd error!\n");
        SSL_free(ssl);
        return NULL;
    }

    return ssl;
}

void releaseSSL(SSL *ssl){
    if(ssl){
        SSL_free(ssl);
    }
}


int sslAcceptNonBlocking(ClientTask *task, int epfd) {
    int ret = SSL_accept(task->ssl);
    if (ret == 1) {
        fprintf(stdout, "[fd:%d] TLS 握手彻底成功!\n", task->fd);
        
        // 善后：既然成功了，必须把事件恢复/维持在纯读模式监听（EPOLLIN）
        struct epoll_event ev;
        ev.events = EPOLLIN | EPOLLET; 
        ev.data.ptr = task; // 注意：继续传递指针
        epoll_ctl(epfd, EPOLL_CTL_MOD, task->fd, &ev);
        
        return 1; 
    }

    int ssl_err = SSL_get_error(task->ssl, ret);

    if (ssl_err == SSL_ERROR_WANT_READ) {
        // 对方数据还没发完，由于我们已经默认注册了 EPOLLIN，不需要改动
        return 0; 
    } 
    else if (ssl_err == SSL_ERROR_WANT_WRITE) {
        // 需要向客户端发送握手数据，但系统发送缓冲区满了，需要动态追加监听写事件 (EPOLLOUT)
        struct epoll_event ev;
        ev.events = EPOLLIN | EPOLLOUT | EPOLLET; 
        ev.data.ptr = task;
        epoll_ctl(epfd, EPOLL_CTL_MOD, task->fd, &ev);
        return 0; 
    } 
    else {
        unsigned long err = ERR_get_error();
        const char *reason = ERR_reason_error_string(err);
        fprintf(stderr, "[fd:%d] TLS 握手致命失败! SSL错误码: %d, 原因: %s\n", 
                task->fd, ssl_err, reason ? reason : "未知错误");
        return -1;
    }
}



int main(int argc, char *argv[]){
    if(argc != 2){
        fprintf(stderr, "use: ./server [port]\n");
        return -1;
    }
    
    char *end = NULL;
    uint16_t port = strtol(argv[1], &end, 10);  // 将字符串端口号转换成2字节的数据
    if(*end){
        fprintf(stderr, "port error \n");
        return -1;
    }

    /* 创建tcp socket */
    int tcp_socket = initTcpServer(port);
    if(tcp_socket == -1){
        return -1;
    }

    /* 创建epoll */
    int epfd = epollCreate();
    if(epfd == -1){
        close(tcp_socket);
        return -1;
    }

    /* 创建ctx */
    SSL_CTX *ctx =  createSSLCTX();

    /* 将监听上树 */
    addListen(tcp_socket, epfd);

    while (1) {
		struct epoll_event events[5];
		int n = epoll_wait(epfd, events, sizeof(events)/sizeof(events[0]), -1);
		for (int i = 0; i < n; ++i) {
			if (events[i].data.fd == tcp_socket) {
				int new_fd = accept(tcp_socket, NULL, NULL);
				if (new_fd < 0) {
					perror("accept");
					break;
				}
				printf("Have a new connection!\n");
				setnonblocking(new_fd);         // 设置成非阻塞模式
				setnonblocking(new_fd); // 设为非阻塞

                // 创建客户端上下文
                ClientTask *task = malloc(sizeof(ClientTask));
                task->fd = new_fd;
                task->handshake_done = 0;
                task->ssl = SSL_new(ctx);
                SSL_set_fd(task->ssl, new_fd);
                
                // 【关键：先上树】注册到 epoll 树上，使用 data.ptr 绑定这个 task 结构体
                struct epoll_event client_ev;
                client_ev.events = EPOLLIN | EPOLLET; 
                client_ev.data.ptr = task; // 传入结构体指针
                epoll_ctl(epfd, EPOLL_CTL_ADD, new_fd, &client_ev);

			} else {        // 处理已上树客户端的事件（读/写/握手）
				// 从 ptr 中取出我们的客户端上下文
                ClientTask *task = (ClientTask *)events[i].data.ptr;

                // 2.1 状态 A：如果还没有完成 TLS 握手，说明当前触发的事件要用来“对暗号”
                if (!task->handshake_done) {
                    int res = sslAcceptNonBlocking(task, epfd);
                    if (res == 1) {
                        task->handshake_done = 1; // 标记握手成功！
                    } else if (res == -1) {
                        // 握手致命失败，清理资源
                        epoll_ctl(epfd, EPOLL_CTL_DEL, task->fd, NULL);
                        SSL_free(task->ssl);
                        close(task->fd);
                        free(task);
                    }
                    // 如果 res == 0，说明正常挂起，什么都不做，等下一次 epoll 触发
                    continue;
                }

                // 2.2 状态 B：已经握手成功了，处理正常的 HTTPS 业务数据
                if (events[i].events & EPOLLIN) {
                    char buf[1024] = {0};
                    // 非阻塞边缘触发(ET)模式下，标准的 SSL_read 需要循环读到空（这里Demo简化单次读取）
                    int r_len = SSL_read(task->ssl, buf, sizeof(buf) - 1);
                    if (r_len > 0) {
                        buf[r_len] = 0;
                        printf("收到明文数据:\n%s\n", buf);

                        // 响应浏览器，喂一段标准的 HTTP 报文
                        const char *http_response = 
                            "HTTP/1.1 200 OK\r\n"
                            "Content-Type: text/html; charset=utf-8\r\n"
                            "Content-Length: 46\r\n"
                            "Connection: close\r\n\r\n"
                            "<h1>恭喜！你的非阻塞 HTTPS 服务器成功了！</h1>";
                        
                        SSL_write(task->ssl, http_response, strlen(http_response));
                        
                        // 业务完成，优雅下树并关闭连接
                        epoll_ctl(epfd, EPOLL_CTL_DEL, task->fd, NULL);
                        SSL_free(task->ssl);
                        close(task->fd);
                        free(task);
                    } 
                    else {
                        int err = SSL_get_error(task->ssl, r_len);
                        if (err != SSL_ERROR_WANT_READ) {
                            // 对方关闭连接或发生错误
                            epoll_ctl(epfd, EPOLL_CTL_DEL, task->fd, NULL);
                            SSL_free(task->ssl);
                            close(task->fd);
                            free(task);
                        }
                    }
                }
			}
		}
	}

    SSL_CTX_free(ctx);
    close(tcp_socket);
    return 0;
}