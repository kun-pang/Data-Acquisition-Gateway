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

#include "sqlite3.h"

/* 从数据库获取数据 */

/* 
gcc -o quotes_r quotes_r.c -I/home/siguyuan/lib/sqlite/include -L/home/siguyuan/lib/sqlite/lib -lsqlite3 -Wl,-rpath=/home/siguyuan/lib/sqlite/lib
*/

typedef struct {
    char hitokoto[4096];     
    char from[1024];
    char from_who[100];
} Quotes_t;

typedef struct {      
    Quotes_t *buf;   // 存储数据的缓冲区
    int current_cnt; // 当前查到了第几条（代替 static cnt！）
    int max_cnt;     // 最多能存多少条
} CallbackCtx_t;

int initSql(sqlite3 **ppDb){
    int s_ret = sqlite3_open("/home/siguyuan/porjects/project_web/mydb/db.sql", ppDb);
    if(s_ret != SQLITE_OK){
        fprintf(stdout, "sqlite db open error: %s\n", sqlite3_errmsg(*ppDb));       
        return -1;
    }

    return 0;
}

int cntCallback(void *data, int column, char **values, char **names){
    int *num = (int *)data;
    char *endPtr = NULL;

	long tmp = strtol(values[0], &endPtr, 10);
	if (!*endPtr) {
		*num = (int)tmp;
	}

    return 0;
}

int bufCallback(void *data, int column, char **values, char **names){
    CallbackCtx_t *ctx = (CallbackCtx_t *)data;

    if(ctx->current_cnt >= ctx->max_cnt){
        fprintf(stderr, "bufCallback error!\n");
        return -1;
    }

    int cnt = ctx->current_cnt;

    /* 将数据存到datas中 */
    snprintf(ctx->buf[cnt].hitokoto, sizeof(ctx->buf[0].hitokoto), "%s", (values[1] ? values[1] : ""));
    snprintf(ctx->buf[cnt].from, sizeof(ctx->buf[0].from), "%s", (values[2] ? values[2] : ""));
    snprintf(ctx->buf[cnt].from_who, sizeof(ctx->buf[0].from_who), "%s", (values[3] ? values[3] : ""));
    ++ctx->current_cnt;

    return 0;
}

int readCnt(sqlite3 *ppDb,int *num){
    /* 查询有多少条数据 */
    /* 构建SQL语句 */
    char sql[1024] = {0};
    snprintf(sql, sizeof(sql), "SELECT COUNT(*) FROM quotes");

    char *errmsg;
    int ret = sqlite3_exec(ppDb, sql, cntCallback, num,&errmsg);
    if(ret != SQLITE_OK){
        fprintf(stderr, "sqlite db exec error: %s\n", errmsg);    
        sqlite3_close(ppDb);
        return -1;
    }

    return 0;
}

int readSql(sqlite3 *ppDb, CallbackCtx_t *ctx, int buf_len, int param){
    /* 查询param条数据 */
    /* 构建sql语句 */
    char sql[1024] = {0};
    snprintf(sql, sizeof(sql), "SELECT * FROM quotes ORDER BY RANDOM() LIMIT %d", param);  

    char *errmsg;
    int ret = sqlite3_exec(ppDb, sql, bufCallback, ctx, &errmsg);
    if(ret != SQLITE_OK){
        fprintf(stderr, "sqlite db exec error: %s\n", errmsg);        
        sqlite3_close(ppDb);
        return -1;
    }

    return 0;
}

int main(){
    /* 连接数据库 */
    sqlite3 *ppDb;
    int ret = initSql(&ppDb);
    if(ret == -1){
        return -1;
    }

    /* 从标准输入获取参数 */
    int r_buf;    
    size_t r_len = fread(&r_buf , sizeof(int), 1, stdin);
    if(r_len <= 0){
        perror("fread");
        sqlite3_close(ppDb);
        return -1;
    }

    if(r_buf < 0 || r_buf > 10){
        perror("parameter error , 0 <= parameter value <= 10");
        sqlite3_close(ppDb);
        return -1;
    }

    size_t w_len = 0;
    if (r_buf == 0) {
        int num = 0;

        /* 读数据库数据 */
        ret = readCnt(ppDb, &num);
        if(ret == -1){
            sqlite3_close(ppDb);
            return -1;
        }

        /* 发送数据 */
        w_len = fwrite(&num, sizeof(int), 1, stdout);
        if(w_len < 0){
            perror("fwrite");
            sqlite3_close(ppDb);
            return -1;
        }
    }else{
        /* 创建内存 */
        CallbackCtx_t *ctx = malloc(sizeof(CallbackCtx_t));
        if(!ctx ) { 
            sqlite3_close(ppDb);
            return -1;
        }
        memset(ctx, 0, sizeof(CallbackCtx_t));
        
        ctx->buf = malloc(sizeof(Quotes_t) * 10);
        if(!ctx->buf ) { 
            sqlite3_close(ppDb);
            free(ctx);
            return -1;
        }
        memset(ctx->buf, 0, sizeof(Quotes_t) * 10);

        ctx->max_cnt = r_buf;

        /* 读数据库数据 */
        ret = readSql(ppDb, ctx, 110, r_buf);
        if(ret == -1){
            free(ctx->buf);
            free(ctx);
            sqlite3_close(ppDb);
            return -1;
        }

        if (ctx->current_cnt > 0) {
            // 写入实际查到的结构体条数 ctx->current_cnt
            size_t w_len = fwrite(ctx->buf, sizeof(Quotes_t), ctx->current_cnt, stdout);
            
            // 强行把数据刷入管道内核缓冲区！
            fflush(stdout); 

            // 校验写入条数是否符合预期
            if (w_len < (size_t)ctx->current_cnt) {
                perror("fwrite error");
                free(ctx->buf);
                free(ctx);
                sqlite3_close(ppDb);
                return -1;
            }
        }

        free(ctx->buf);
        free(ctx);
    }    

    sqlite3_close(ppDb);
    return 0;
}
