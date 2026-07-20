#include <stdio.h>
#include <sys/sysinfo.h>
#include <unistd.h>

/* gcc -o /home/siguyuan/porjects/project_web/resource/cgi/mem /home/siguyuan/porjects/project_web/web_server/cgi/mem.c  */

int main(){
    /* 获取pc的内存信息 */
    struct sysinfo si;

    if(sysinfo(&si) == -1){
        perror("sysinfo error");
        return -1;
    }

    /* 获得实际的内存字节数 */
    unsigned long total_bytes = si.totalram * si.mem_unit;
    unsigned long free_bytes  = si.freeram * si.mem_unit;
    unsigned long buffer_bytes = si.bufferram * si.mem_unit;

    // printf("===== 系统内存信息 (sysinfo) =====\n");
    // printf("总物理内存:   %.2f GB\n", (double)total_bytes / (1024 * 1024 * 1024));
    // printf("空闲物理内存: %.2f GB\n", (double)free_bytes / (1024 * 1024 * 1024));
    // printf("缓冲/缓存内存: %.2f GB\n", (double)buffer_bytes / (1024 * 1024 * 1024));
    // printf("当前运行进程数: %d\n", si.procs);

    /* 向标准输出输出东西 */
    char response[512];
    int len = snprintf(response, sizeof(response),"%lf\r%lf\r%lf\r%d",
                        (double)total_bytes / (1024 * 1024 * 1024),
                        (double)free_bytes / (1024 * 1024 * 1024),
                        (double)buffer_bytes / (1024 * 1024 * 1024),
                        si.procs
                    );      // 直接写%ld %ld会出现粘包

    /* 通过标准输出输入 */
    write(STDOUT_FILENO, response, len);

    return 0;
}