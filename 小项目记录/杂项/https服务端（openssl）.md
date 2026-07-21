### 阻塞的简单服务端
```c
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

  

#include "openssl/crypto.h"

#include "openssl/ssl.h"

#include "openssl/err.h"

  

/* openssl服务端创建 */

/* gcc -o build demo01.c -I/home/siguyuan/lib/openssl/include -L/home/siguyuan/lib/openssl/lib64 -lcrypto -lssl */

  

long portStrtoLong(const char *portstr){

    errno = 0;

    char *end;

    long port = strtol(portstr, &end, 10);

    if ((port == LONG_MAX || port == LONG_MIN) && errno == ERANGE) {    // 转换溢出

        fprintf(stderr, "Error: Numeric overflow/underflow (out of long range)\n");

        return -1;

    }

    if (errno != 0 && port == 0) {                                      // 其他错误

        fprintf(stderr, "Error: Unknown conversion error occurred\n");

        return -1;

    }

    if (end == portstr) {                                               // 无效的端口字符串 (完全没有数字)

        fprintf(stderr, "Error: No valid digits found for conversion\n");

        return -1;

    }

    if (*end != '\0') {                                                 // 端口包含非法字符 (例如 '8080ab')

        fprintf(stderr, "Error: Trailing invalid characters found after number: '%s'\n", end);

        return -1;

    }

    return port;

}

  

int initTcpServer(const char *portstr){

    /* 端口处理，字符串转数字 */

    long port = portStrtoLong(portstr);

  

    /* 获取tcp的socket文件描述符 */

    int tcp_socket = socket(AF_INET, SOCK_STREAM, 0);

    if(tcp_socket == -1){

        fprintf(stderr, "socket:%s\n", strerror(errno));

        return -1;

    }

  

    /* 解决2MSL问题，端口复用 */

    int optval = 1;

    int ret = setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

    if(ret == -1){

        fprintf(stderr, "setsockopt:%s\n", strerror(errno));

        close(tcp_socket);

        return -1;

    }

  

    /* 绑定端口和IP */

    struct sockaddr_in addr;

    memset(&addr, 0, sizeof(addr));

    addr.sin_family      = AF_INET;

    addr.sin_port        = htons(port);

    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    ret = bind(tcp_socket, (const struct sockaddr *)&addr, sizeof(addr));

    if(ret == -1){

        fprintf(stderr, "bind:%s\n", strerror(errno));

        close(tcp_socket);

        return -1;

    }

  

    /* 设置监听 */

    ret = listen(tcp_socket, 5);

    if(ret == -1){

        fprintf(stderr, "listen:%s\n", strerror(errno));

        close(tcp_socket);

        return -1;

    }

  

    fprintf(stdout, "suecss!\n");

  

    return tcp_socket;

}

  

SSL_CTX *createSSLCTX(){

    /* 初始化ssl库 */

    /* 全局只用初始化一次 */

    SSL_library_init();

    /* 创建CTX对象 */

    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());   // 以服务端的身份支持TLS协议 框架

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

  

int sslAccept(SSL *ssl){

    /* 与SSL握手 */

    /* 阻塞模式下，与 SSL 握手 */

    int ret = SSL_accept(ssl);

    if (ret == 1) {

        fprintf(stdout, "TLS 握手成功!\n");

        return 1; // 握手彻底成功

    }

  

    /* 阻塞模式下，返回值 <= 0 意味着发生了致命错误 */

    int ssl_err = SSL_get_error(ssl, ret);

    unsigned long err = ERR_get_error();

    const char *reason = ERR_reason_error_string(err);

    fprintf(stderr, "TLS 握手失败! SSL错误码: %d, 原因: %s\n",

            ssl_err, reason ? reason : "可能是客户端主动断开连接或证书/密钥未配置");

    return -1;

}

  

void handler(int tcp_socket, SSL_CTX *ctx){

    // getchar();

    char buf[1024] = {0};

    struct sockaddr_in addr;

    socklen_t addr_len = sizeof(addr);

  

    while (1) {

        memset(&addr, 0, sizeof(addr));

        int socketfd = accept(tcp_socket, (struct sockaddr *)&addr, &addr_len); // 这里可以写NULL

        if(socketfd == -1){

            fprintf(stderr, "accept:%s\n", strerror(errno));

            continue;

        }

  

        /* 进行SSL上锁 */

        SSL *ssl = createSSL(ctx, socketfd);

        if(!ssl){

            close(socketfd); // 创建失败也需要关闭底层 fd

            continue;

        }

  

        if (sslAccept(ssl) != 1) {

            // 握手失败，回收该客户端的全部资源，继续等待下一个客户端

            releaseSSL(ssl);   // 内部调用 SSL_free(ssl)

            close(socketfd);

            continue;

        }

  

        while (1) {

            // 使用 SSL_read 接收数据（OpenSSL 会在底层解密，buf 拿到的才是明文）

            int r_len = SSL_read(ssl, buf, sizeof(buf) - 1);      

            if(r_len < 0 ){

                fprintf(stderr, "SSL_read 错误\n");

                break;

            } else if(r_len == 0){   // 对方正常关闭了 TLS 连接

                fprintf(stdout, "client quit\n");

                break;

            }else{

                buf[r_len] = 0;

                fprintf(stdout, "收到明文数据: \n%s\n", buf);

  

                // 构造一个标准的、合法的 HTTP 响应报文

                const char *http_response =

                    "HTTP/1.1 200 OK\r\n"

                    "Content-Type: text/html; charset=utf-8\r\n"

                    "Content-Length: 46\r\n"

                    "Connection: close\r\n" // 告诉浏览器发完就断开，防止它傻等

                    "\r\n"

                    "<h1>恭喜！你的 C 语言 HTTPS 服务器成功了！</h1>";

  

                // 必须用 SSL_write 发送给浏览器

                SSL_write(ssl, http_response, strlen(http_response));

                // 发完之后直接 break，跳出当前的 recv 循环，去关闭这个 socketfd

                break;

            }

  

            buf[r_len] = 0;

            fprintf(stdout, "收到明文数据: %s\n", buf);

  

            // 使用 SSL_write 回发数据（OpenSSL 会在底层加密后发送）

            int w_len = SSL_write(ssl, buf, r_len);

            if(w_len <= 0){

                fprintf(stderr, "SSL_write 错误\n");

                break;

            }  

        }

  

        /* 客户端断开，优雅回收单次连接的资源 */

        releaseSSL(ssl);   // 必须释放 SSL 对象

        close(socketfd);   // 关闭底层套接字

    }

}

  
  

int main(int argc, char *argv[]){

    if(argc != 2){

        fprintf(stderr, "use: ./server [port]\n");

        return -1;

    }  

  

    /* 初始化tcp socket */

    int tcp_socket = initTcpServer(argv[1]);

    if(tcp_socket == -1){

        return -1;

    }

  

    /* 初始化 SSL_CTX */

    SSL_CTX *ctx = createSSLCTX();

    if(!ctx){

        close(tcp_socket);

        return -1;

    }

  

    /* 监听主体事件 */

    handler(tcp_socket, ctx);

  
	releaseSSLCTX(ctx);
    close(tcp_socket);

    return 0;

}
```

```bash
TLS 握手成功!
收到明文数据: GET / HTTP/1.1
Host: 10.128.0.128:8443
Connection: keep-alive
Cache-Control: max-age=0
sec-ch-ua: "Chromium";v="152", "Not?A_Brand";v="24", "Google Chrome";v="152"
sec-ch-ua-mobile: ?0
sec-ch-ua-platform: "Windows"
Upgrade-Insecure-Requests: 1
User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36
Accept: text/html,application/xhtml+xml,application/xml;q=0.9,image/avif,image/webp,image/apng,*/*;q=0.8,application/signed-exchange;v=b3;q=0.7
Sec-Fetch-Site: none
Sec-Fetch-Mode: navigate
Sec-Fetch-User: ?1
Sec-Fetch-Dest: document
Accept-Encoding: gzip, deflate, br, zstd
Accept-Language: zh-CN,zh;q=0.9,en;q=0.8


client quit
```



### 非阻塞的https服务端简单连接

>1.  一般进行fd 与 ssl的关系 是 fd上树 → fd与ssl进行绑定 → ssl握手 【先绑定后上树，可能会导致握手包丢失， 而导致死锁】
>2. 监听fd不能和ssl进行绑定
 
```c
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

// 定义一个简单的客户端任务上下文结构体
typedef struct {
    int fd;
    SSL *ssl;
    int handshake_done; // 0: 正在握手, 1: 握手成功
} ClientTask;

int initTcpServer(uint16_t port){
    int tcp_socket = socket(AF_INET, SOCK_STREAM, 0);
    if(tcp_socket == -1){
        fprintf(stderr, "socket:%s\n", strerror(errno));
        return -1;
    }

    int val = 1;
    int ret = setsockopt(tcp_socket, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));
    if(ret == -1){
        fprintf(stderr, "setsockopt:%s\n", strerror(errno));
        return -1;
    }

    struct sockaddr_in addr;
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    ret = bind(tcp_socket, (const struct sockaddr *)&addr,  sizeof(addr));
    if(ret == -1){
        fprintf(stderr, "bind:%s\n", strerror(errno));
        close(tcp_socket);
        return -1;
    }

    ret = listen(tcp_socket, 5);
    if(ret == -1){
        fprintf(stderr, "listen:%s\n", strerror(errno));
        close(tcp_socket);
        return -1;
    }

    fprintf(stdout, "TCP Server listen success on port %d\n", port);
    return tcp_socket;
}

void setnonblocking(int fd) {
    int arg = fcntl(fd, F_GETFL);
    arg |= O_NONBLOCK;
    fcntl(fd, F_SETFL, arg);
}

SSL_CTX *createSSLCTX(){
    SSL_library_init();
    OpenSSL_add_all_algorithms();
    SSL_load_error_strings();
    
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());   
    if(!ctx){
        fprintf(stderr, "SSL_CTX_new error!\n");
        return NULL;
    }

    if (SSL_CTX_use_certificate_file(ctx, "server.crt", SSL_FILETYPE_PEM) <= 0) {
        fprintf(stderr, "Error: 无法加载服务器证书 server.crt!\n");
        ERR_print_errors_fp(stderr); 
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (SSL_CTX_use_PrivateKey_file(ctx, "server.key", SSL_FILETYPE_PEM) <= 0) {
        fprintf(stderr, "Error: 无法加载私钥 server.key!\n");
        ERR_print_errors_fp(stderr);
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (!SSL_CTX_check_private_key(ctx)) {
        fprintf(stderr, "Error: 私钥与证书不匹配!\n");
        SSL_CTX_free(ctx);
        return NULL;
    }
    
    return ctx;
}

/* 
 * 非阻塞版本的 sslAccept 
 * 返回值: 1=彻底成功, 0=正常挂起(等待下一次触发), -1=致命错误
 */
int sslAcceptNonBlocking(ClientTask *task, int epfd) {
	int ret = SSL_accept(task->ssl);    // 如果没有发送完，openssl在下一次调用时，将剩下发送完成
    if (ret == 1) {
        fprintf(stdout, "[fd:%d] TLS 握手彻底成功!\n", task->fd);
        
        // 善后：既然成功了，必须把事件恢复/维持在纯读模式监听（EPOLLIN）
        struct epoll_event ev;
		ev.events = EPOLLIN | EPOLLET;    // 写EPOLLET，内核无法通知缓存区空，可以进行未完成的握手了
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
    uint16_t port = strtol(argv[1], &end, 10);
    if(*end){
        fprintf(stderr, "port error \n");
        return -1;
    }

    int tcp_socket = initTcpServer(port);
    if(tcp_socket == -1) return -1;

    int epfd = epoll_create(1);
    if(epfd == -1) { close(tcp_socket); return -1; }

    SSL_CTX *ctx = createSSLCTX();
    if(!ctx) { close(tcp_socket); close(epfd); return -1; }

    // 将【监听套接字】上树，注意：监听套接字我们直接用 fd 区分
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = tcp_socket; // 只有监听套接字用 data.fd
    epoll_ctl(epfd, EPOLL_CTL_ADD, tcp_socket, &ev);

    while (1) {
        struct epoll_event events[10];
        int n = epoll_wait(epfd, events, sizeof(events)/sizeof(events[0]), -1);
        
        for (int i = 0; i < n; ++i) {
            // 1. 处理新连接接入
            if (events[i].data.fd == tcp_socket) {
                int new_fd = accept(tcp_socket, NULL, NULL);
                if (new_fd < 0) {
                    perror("accept");
                    continue;
                }
                
                printf("Have a new connection! fd: %d\n", new_fd);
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

                // 【注意】这里不再原地调用 sslAccept！把控制权直接交给下一轮 epoll_wait。

            } 
            // 2. 处理已上树客户端的事件（读/写/握手）
            else {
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
```

```bash
[fd:5] TLS 握手彻底成功!
收到明文数据:
GET /favicon.ico HTTP/1.1
Host: 10.128.0.128:8443
Connection: keep-alive
sec-ch-ua-platform: "Windows"
User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/152.0.0.0 Safari/537.36
sec-ch-ua: "Chromium";v="152", "Not?A_Brand";v="24", "Google Chrome";v="152"
sec-ch-ua-mobile: ?0
Accept: image/avif,image/webp,image/apng,image/svg+xml,image/*,*/*;q=0.8
Sec-Fetch-Site: same-origin
Sec-Fetch-Mode: no-cors
Sec-Fetch-Dest: image
Referer: https://10.128.0.128:8443/
Accept-Encoding: gzip, deflate, br, zstd
Accept-Language: zh-CN,zh;q=0.9,en;q=0.8
```