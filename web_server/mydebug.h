#ifndef __MY_DEBUG_H__
#define __MY_DEBUG_H__

#include <stdio.h>

/* ============================================================
 * 文件名: my_debug.h
 * 说  明: 彩色调试日志宏库
 *
 * 【颜色宏】共 30 种，供调用方传入打印宏使用
 *
 * 【打印接口】仅 3 种，格式统一为：接口(颜色, fmt, ...)
 *   DEBUG(color, fmt, ...)  —— 调试信息，输出到 stdout
 *   INFO (color, fmt, ...)  —— 一般信息，输出到 stdout
 *   ERROR(color, fmt, ...)  —— 错误信息，输出到 stderr
 *
 * 【版本控制】通过宏 _DEBUG 区分：
 *   定义了 _DEBUG  → 调试版：DEBUG / INFO / ERROR 均输出
 *   未定义 _DEBUG  → 发行版：仅 ERROR 输出，DEBUG/INFO 静默
 *
 * 【编译示例】
 *   调试版: gcc -D_DEBUG main.c -o main
 *   发行版: gcc           main.c -o main
 *
 * 【使用示例】
 *   DEBUG(BLUE,        "进入函数 %s\n", __func__);
 *   INFO (BOLD_GREEN,  "初始化完成，版本=%s\n", ver);
 *   ERROR(BOLD_RED,    "文件打开失败: %s\n", path);
 * ============================================================ */


/* ============================================================
 * 第一部分：30 种 ANSI 颜色宏
 *   使用方式：将颜色宏名称作为第一个参数传给 DEBUG/INFO/ERROR
 *   终端转义格式：\033[<码>m  结束用 \033[0m 重置
 * ============================================================ */

/* ---- 标准前景色（8 种） ---- */
#define BLACK           "\033[30m"   /* 黑色                        */
#define RED             "\033[31m"   /* 红色                        */
#define GREEN           "\033[32m"   /* 绿色                        */
#define YELLOW          "\033[33m"   /* 黄色                        */
#define BLUE            "\033[34m"   /* 蓝色                        */
#define MAGENTA         "\033[35m"   /* 洋红 / 品红                 */
#define CYAN            "\033[36m"   /* 青色                        */
#define WHITE           "\033[37m"   /* 白色                        */

/* ---------------- 补充：扩展高级前景色 ---------------- */

/* 1. 256 色模式常用前景色 (使用 \033[38;5;颜色值m) */
#define ORANGE          "\033[38;5;208m"  /* 活力橙                     */
#define PINK            "\033[38;5;205m"  /* 少女粉                     */
#define PURPLE          "\033[38;5;93m"   /* 纯正深紫                   */
#define LIME            "\033[38;5;118m"  /* 酸橙绿 / 荧光绿             */
#define GOLD            "\033[38;5;214m"  /* 金色                       */
#define SKY_BLUE        "\033[38;5;75m"   /* 天蓝色                     */
#define TEAL            "\033[38;5;30m"   /* 蓝绿 / 鸭翅绿               */
#define GREY            "\033[38;5;244m"  /* 中灰色                     */
#define LIGHT_GREY      "\033[38;5;250m"  /* 浅灰色                     */

/* 2. RGB 真彩色模式前景色 (使用 \033[38;2;R;G;Bm，支持任意颜色) */
#define CORAL_RGB       "\033[38;2;255;127;80m"   /* 珊瑚红 (RGB: 255, 127, 80)  */
#define CHOCOLATE_RGB   "\033[38;2;210;105;30m"   /* 巧克力色 (RGB: 210, 105, 30)*/
#define OLIVE_RGB       "\033[38;2;128;128;0m"    /* 橄榄绿 (RGB: 128, 128, 0)  */
#define DEEP_RE_RGB     "\033[38;2;139;0;0m"      /* 暗红 / 血红 (RGB: 139, 0, 0)*/

/* ---- 加粗前景色（8 种） ---- */
#define BOLD_BLACK      "\033[1;30m" /* 加粗黑（深灰）              */
#define BOLD_RED        "\033[1;31m" /* 加粗红                      */
#define BOLD_GREEN      "\033[1;32m" /* 加粗绿                      */
#define BOLD_YELLOW     "\033[1;33m" /* 加粗黄（金色）              */
#define BOLD_BLUE       "\033[1;34m" /* 加粗蓝                      */
#define BOLD_MAGENTA    "\033[1;35m" /* 加粗洋红                    */
#define BOLD_CYAN       "\033[1;36m" /* 加粗青                      */
#define BOLD_WHITE      "\033[1;37m" /* 加粗白                      */

/* ---- 亮色前景色（8 种） ---- */
#define BRIGHT_BLACK    "\033[90m"   /* 亮黑（灰）                  */
#define BRIGHT_RED      "\033[91m"   /* 亮红                        */
#define BRIGHT_GREEN    "\033[92m"   /* 亮绿                        */
#define BRIGHT_YELLOW   "\033[93m"   /* 亮黄                        */
#define BRIGHT_BLUE     "\033[94m"   /* 亮蓝                        */
#define BRIGHT_MAGENTA  "\033[95m"   /* 亮洋红                      */
#define BRIGHT_CYAN     "\033[96m"   /* 亮青                        */
#define BRIGHT_WHITE    "\033[97m"   /* 亮白                        */

/* ---- 特殊效果 / 背景色（6 种，凑足 30 种） ---- */
#define UNDERLINE       "\033[4m"    /* 下划线                      */
#define ITALIC          "\033[3m"    /* 斜体（部分终端不支持）      */
#define BG_RED          "\033[41m"   /* 背景红                      */
#define BG_GREEN        "\033[42m"   /* 背景绿                      */
#define BG_YELLOW       "\033[43m"   /* 背景黄                      */
#define BG_BLUE         "\033[44m"   /* 背景蓝                      */

/* 颜色重置（内部使用，无需手动调用） */
#define _RESET          "\033[0m"


/* ============================================================
 * 第二部分：打印接口
 *   共 3 个宏，每个都接收颜色参数：
 *     DEBUG(color, fmt, ...)
 *     INFO (color, fmt, ...)
 *     ERROR(color, fmt, ...)
 *
 *   color  — 从上方 30 种颜色宏中选一个，直接写宏名即可
 *   fmt    — printf 格式字符串
 *   ...    — 可变参数，支持 0 个或多个（##__VA_ARGS__ 处理 0 参数）
 * ============================================================ */

#ifdef _DEBUG

/* ----------------------------------------------------------
 * 调试版：DEBUG / INFO / ERROR 三者均输出
 * ---------------------------------------------------------- */

#define DEBUG(color, fmt, ...) do { \
    fprintf(stdout, "%s[debug]: ", (color)); \
    fprintf(stdout, fmt, ##__VA_ARGS__); \
    fprintf(stdout, "%s", _RESET); \
} while (0)

#define INFO(color, fmt, ...) do { \
    fprintf(stdout, "%s[info]: ", (color)); \
    fprintf(stdout, fmt, ##__VA_ARGS__); \
    fprintf(stdout, "%s", _RESET); \
} while (0)

#define ERROR(color, fmt, ...) do { \
    fprintf(stderr, "%s[error]: ", (color)); \
    fprintf(stderr, fmt, ##__VA_ARGS__); \
    fprintf(stderr, "%s", _RESET); \
} while (0)

#else

/* ----------------------------------------------------------
 * 发行版：DEBUG / INFO 静默，ERROR 保留
 *   ((void)0) 可消除"未使用参数"等编译警告
 * ---------------------------------------------------------- */

#define DEBUG(color, fmt, ...) ((void)0)
#define INFO(color, fmt, ...)  ((void)0)

#define ERROR(color, fmt, ...) do { \
    fprintf(stderr, "%s[error]: ", (color)); \
    fprintf(stderr, fmt, ##__VA_ARGS__); \
    fprintf(stderr, "%s", _RESET); \
} while (0)

#endif /* _DEBUG */

#endif /* __MY_DEBUG_H__ */