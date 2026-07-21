#include <stddef.h>
#include <signal.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <unistd.h>

/* 获取励志语言，并存入数据库中 */
/* gcc -o quotes_w quotes_w.c -I/home/siguyuan/lib/sqlite/include -L/home/siguyuan/lib/sqlite/lib -lsqlite3 -Wl,-rpath=/home/siguyuan/lib/sqlite/lib
 */

#include "sqlite3.h"

static volatile sig_atomic_t g_run = 1; 

/* ============================  http  ================================== */

#define BUF_LEN 2048

int initFd(){
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if(fd == -1){
        perror("socket\n");
        return -1;
    }
    
    struct hostent *host = gethostbyname("v1.hitokoto.cn");
    if(!host){
        fprintf(stderr, "gethostbyname:%s\n", hstrerror(h_errno));
        close(fd); 
        return -1;
    }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(80);
    addr.sin_addr   = *(struct in_addr *)host->h_addr;
    int ret = connect(fd, (const struct sockaddr *)&addr, sizeof(addr));
    if(ret == -1){
        perror("connect");
        return -1;
    }

    printf("success!\n");
    return fd;
}

int sendMsg(int fd, char *buf){
    /* 发送请求消息 */
    int len = snprintf(buf, BUF_LEN, 
                "GET /?encode=utf8 HTTP/1.1\r\n"
                        "Host: v1.hitokoto.cn\r\n"
                        "Connection: keep-alive\r\n"    // 长连接
                        "\r\n"
            );

    /* 发送请求 */
    int w_len = send(fd, buf, len, 0);
    if(w_len == -1){
        perror("write");
        return -1;
    }

    return w_len;
}

int recvMsg(int fd, char *buf, sqlite3 *ppDb){
    /* 清空数据 */
    memset(buf, 0, BUF_LEN);

    int total_recv = 0;
    int r_len;
    
    char *header_end = NULL;
    int content_length = -1;
    int body_start_idx = 0;

    // 循环接收，直到读完响应头和指定长度的 Body
    while (1) {
        // 安全控制：防止超出传入的 html_buf 边界
        if (total_recv >= BUF_LEN - 1) {
            fprintf(stderr, "Buffer overflow risk!\n");
            return -1;
        }

        // 每次紧接着上一次的位置继续读
        r_len = recv(fd, buf + total_recv, BUF_LEN - total_recv - 1, 0);
        if (r_len < 0) {
            perror("recv");
            return -1;
        } else if (r_len == 0) {
            printf("Server closed connection unexpectedly.\n");
            return 0; // 服务器居然断开了
        }

        total_recv += r_len;
        buf[total_recv] = '\0'; // 及时封底，方便字符串查找

        // 1. 如果还没解析出响应头结束标志 "\r\n\r\n"
        if (header_end == NULL) {
            header_end = strstr(buf, "\r\n\r\n");
            if (header_end != NULL) {
                // 找到了响应头的末尾，计算出 Body（正文）在 html_buf 中的起始位置
                body_start_idx = (header_end + 4) - buf;

                // 2. 从响应头中解析出 Content-Length
                char *cl_ptr = strstr(buf, "Content-Length:");
                if (cl_ptr != NULL && cl_ptr < header_end) {
                    content_length = atoi(cl_ptr + 15); // "Content-Length:" 长度是 15
                    printf("[Debug] Found Content-Length: %d\n", content_length);
                } 
            }
        }

        // 3. 判断是否接收完毕
        if (header_end != NULL && content_length != -1) {
            int current_body_len = total_recv - body_start_idx;
            // 当已接收到的正文长度 满足 响应头里的长度时，说明收全了，主动 break 退出！
            if (current_body_len >= content_length) {
                break; 
            }
        }
    }
    return total_recv;
}

/* ============================  数据库  ================================== */

int initSql(sqlite3 **ppDb){
    int s_ret = sqlite3_open("/home/siguyuan/porjects/project_web/mydb/db.sql", ppDb);
    if(s_ret != SQLITE_OK){
        fprintf(stdout, "sqlite db open error: %s\n", sqlite3_errmsg(*ppDb));       
        return -1;
    }

    return 0;
}

int addSql(sqlite3 *ppDb, char *buf){
    /* 处理数据 */
    char hitokoto[4096] = {0};
    char from[1024]     = {0};
    char from_who[100]  = {0};
    
    char *p =  strstr(buf, "\"hitokoto\":\"");
    if(!p){
        printf("strstr hitokoto error\n");
        return -1;
    }

    char *start = p + strlen("\"hitokoto\":\"");
    char *end   = strstr(start, "\"");
    int   len   = end - start;
    strncpy(hitokoto, start, len); 

    p =  strstr(buf, "\"from\":\"");
    if(!p){
        printf("strstr from error\n");
        return -1;
    }
    start = p + strlen("\"from\":\"");
    end   = strstr(start, "\"");
    len   = end - start;
    strncpy(from, start, len); 

    p =  strstr(buf, "\"from_who\":\"");
    if(!p){
        if(strstr(buf, "\"from_who\":null")) {
            strcpy(from_who, "佚名"); // 自动补齐
        } else {
            printf("strstr from_who error\n");
            return -1;
        }
    }else{
        start = p + strlen("\"from_who\":\"");
        end   = strstr(start, "\"");
        len   = end - start;
        strncpy(from_who, start, len); 
    }


    /* 向数据库添加 */
    char sql[1024] = {0};
    snprintf(sql, sizeof(sql), "INSERT INTO quotes(hitokoto, source, from_who) VALUES('%s', '%s', '%s')",
                hitokoto, from, from_who);
    sqlite3_exec(ppDb, sql, NULL, NULL, NULL);

    return 0;
}

void loop(int fd, sqlite3 *ppDb, char *buf){
    int ret = 0;
    while (g_run) {
        ret = sendMsg(fd, buf);
        if(ret == -1){
            break;
        }

        int len = recvMsg(fd, buf, ppDb);
        if(len == -1){
            break;
        }

        printf("total_len:%d\n", len);

        addSql(ppDb, buf);

        sleep(2);
    }
}

static void sigHandler(int sig){
    g_run = 0;
}

int main(){
    signal(SIGINT, sigHandler);
    signal(SIGTERM, sigHandler);

    /* 建立连接 */
    int fd = initFd();
    if(fd == -1){
        return -1;
    }

    /* 打开数据库 */
    sqlite3 *ppDb = NULL;
    int ret = initSql(&ppDb);
    if(ret == -1){
        close(fd);
        return -1;
    }

    /* 准备数据 */
    char *buf = malloc(sizeof(char) * BUF_LEN);
    if(!buf){ return -1; }
    memset(buf, 0, BUF_LEN);

    loop(fd, ppDb, buf);

    sqlite3_close(ppDb);
    free(buf);
    close(fd);
    return 0;
}