#include <sys/epoll.h>

#include "openssl/ssl.h"
#include "epoll.h"
#include "openssl/crypto.h"
#include "openssl/err.h"
#include "mydebug.h"

#define ERRCOLOR MAGENTA  // 品红

SSL_CTX *SSL_init(){
    SSL_library_init();
    SSL_CTX *ctx = SSL_CTX_new(TLS_server_method());
    if(!ctx){
        ERROR(ERRCOLOR, "SSL_CTX_new error!\n");
        return NULL;
    }

    /* 需要生成对应的证书和密钥 */
    /* 没有证书使用命令在对应目录生成生成 */
    /* openssl req -x509 -newkey rsa:2048 -nodes -keyout server.key -out server.crt -days 365 -subj "/C=CN/O=MyServer/CN=localhost" */
    if (SSL_CTX_use_certificate_file(ctx, "server.crt", SSL_FILETYPE_PEM) <= 0) {    // 加载证书
        ERROR(ERRCOLOR, "Error: Failed to load server certificate 'server.crt'!\n");
        ERR_print_errors_fp(stderr); 
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (SSL_CTX_use_PrivateKey_file(ctx, "server.key", SSL_FILETYPE_PEM) <= 0) {    // 加载私钥
        ERROR(ERRCOLOR, "Error: Failed to load private key 'server.key'!\n");
        ERR_print_errors_fp(stderr);
        SSL_CTX_free(ctx);
        return NULL;
    }

    if (!SSL_CTX_check_private_key(ctx)) {     // 检查证书和私钥是否匹配
        ERROR(ERRCOLOR, "Error: Private key does not match the certificate public key!\n");
        SSL_CTX_free(ctx);
        return NULL;
    }

    DEBUG(WHITE, "SSL CTX success!\n");

    return ctx;
}

void SSL_releaseSSLCTX(SSL_CTX *ctx){
    if(ctx){ SSL_CTX_free(ctx); }
}

SSL *SSL_createSSL(SSL_CTX *ctx, int fd){
    /* 创建SSL对象 */
    SSL *ssl = SSL_new(ctx);
    if(!ssl){
        ERROR(ERRCOLOR, "SSL_new error!\n");
        return NULL;
    }

    /* 与fd进行绑定 */
    int ret = SSL_set_fd(ssl, fd);
    if(!ret){
        ERROR(ERRCOLOR, "SSL_set_fd error!\n");
        SSL_free(ssl);
        return NULL;
    }

    return ssl;
}

void SSL_releaseSSL(SSL *ssl){
    if(ssl){ SSL_free(ssl); }
}

int SSL_acceptNonblack(struct Epoll_task_s *task){
    /* 进行SSL握手 */
    int ret = SSL_accept(task->ssl);
    if(ret == 1){
        DEBUG(WHITE, "SSL_accept success!\n");

        /* 恢复成只监听读 */
        Epoll_mod(task, EPOLLIN | EPOLLET);
        return 0;
    }

    /* 错误和未完成检查 */
    int ssl_err = SSL_get_error(task->ssl, ret);

    if (ssl_err == SSL_ERROR_WANT_READ) {   // 对方数据还没发完,下次进行自动完成后续握手流程 
        return 1; 
    } else if (ssl_err == SSL_ERROR_WANT_WRITE) {  // 需要向客户端发送握手数据，但系统发送缓冲区满了，需要动态追加监听写事件 (EPOLLOUT)
        Epoll_mod(task, EPOLLIN | EPOLLOUT| EPOLLET);     // 监听写事件
        return 1; 
    } 
    else {
        unsigned long err = ERR_get_error();
        const char *reason = ERR_reason_error_string(err);
        ERROR(ERRCOLOR, "SSL_accept: %s!\n", reason ? reason : "unknown error");
        return -1;
    }
}