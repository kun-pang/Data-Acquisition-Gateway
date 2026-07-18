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

/* openssl服务端创建 —— 阻塞 */
/* gcc -o build demo01.c -I/home/siguyuan/lib/openssl/include -L/home/siguyuan/lib/openssl/lib64 -lcrypto -lssl */

long portStrtoLong(const char *portstr){
    errno = 0;
    char *end;
    long port = strtol(portstr, &end, 10);
    if ((port == LONG_MAX || port == LONG_MIN) && errno == ERANGE) {    // 转换溢出
        fprintf(stderr, "Error: Numeric overflow/underflow (out of long range)\n");
        return -1;
    }
    if (errno != 0 && port == 0) {                                      // 其他错误
        fprintf(stderr, "Error: Unknown conversion error occurred\n");
        return -1;
    }
    if (end == portstr) {                                               // 无效的端口字符串 (完全没有数字)
        fprintf(stderr, "Error: No valid digits found for conversion\n");
        return -1;
    }
    if (*end != '\0') {                                                 // 端口包含非法字符 (例如 '8080ab')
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
    addr.sin_family      = AF_INET;
    addr.sin_port        = htons(port);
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
            releaseSSL(ssl);   // 内部调用 SSL_free(ssl)
            close(socketfd);
            continue;
        }

        while (1) {
            // 使用 SSL_read 接收数据（OpenSSL 会在底层解密，buf 拿到的才是明文）
            int r_len = SSL_read(ssl, buf, sizeof(buf) - 1);      
            if(r_len < 0 ){
                fprintf(stderr, "SSL_read 错误\n");
                break;
            } else if(r_len == 0){   // 对方正常关闭了 TLS 连接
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
        releaseSSL(ssl);   // 必须释放 SSL 对象
        close(socketfd);   // 关闭底层套接字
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