
# 一. 原理
CGI，全称 Common Gateway Interface，通用网关接口。不是任何编程语言，而是一套接口规范。

CGI是一套规范，告诉服务器应该根据客户端的请求，选择什么程序来执行，结果应该以什么形式返回给客户端

---

https://zhuanlan.zhihu.com/p/2038764373288685890

**一次CGI请求的完整流程**
假设用户在浏览器里提交了一个表单，表单的action指向一个CGI脚本，比如`/cgi-bin/query.pl`。
**浏览器发请求。** 用户点了提交，浏览器往服务器发一个HTTP请求，可能是GET也可能是POST，URL里带着脚本路径和参数。

**Web服务器识别CGI请求。** 服务器收到请求一看，这个路径在`/cgi-bin/`下面，按照配置规则，得交给CGI处理。服务器开始准备环境——把HTTP请求头里的信息变成 环境变量（`QUERY_STRING`、`REQUEST_METHOD`、`CONTENT_TYPE`这些），如果是POST请求还得把请求体通过标准输入（stdin）传给脚本。

CGI的数据传递机制就两种：环境变量和标准输入。URL参数走环境变量`QUERY_STRING`，POST数据走stdin。脚本那边通过读环境变量和stdin就能拿到所有请求数据，简单粗暴。

**CGI脚本执行。** Web服务器fork出一个新进程，在这个进程里执行对应的CGI脚本。脚本拿到数据后开始干活——可能查数据库，可能做一堆计算，可能调别的API。处理完了，脚本把结果输出到标准输出（stdout），一般第一行是`Content-Type: text/html`这样的HTTP头，空一行之后是HTML正文。

**Web服务器返回响应。** 服务器拿到脚本的stdout输出，封装成HTTP响应发回浏览器。用户就看到了动态生成的页面。

整个流程走下来，最要命的一步就是fork新进程那一步。每次请求都要fork，请求完了进程就销毁

---

# CGI规范


	``` text
	[客户端请求] ──( URL 包含 /cgi-bin/ )──> [Web 服务器]
												 │ 
										(在指定目录找到文件) 
												▼ 
	[操作系统内核] <──( 识别 Shebang #! )─── [启动该文件进程] 
	│ 
	└─> [拉起 Python/C++ 解释器] ──> [执行业务逻辑]
	```

1. **怎么选择程序** : 通过输入的URL，进行判断需要使用哪个程序
2. **怎么获得数据**: 环境变量传输和POST传输
3. **怎么传回数据**: 传输一个完整的http头部（注意：最后的空行）

``` text
[ 客户端 Browser ]
       │  HTTP GET /cgi-bin/test.cgi?id=10
       ▼
[ Web 服务器 (Epoll / Master Process) ]
       │ 
       ├─ 1. 解析请求，提取环境变量 (REQUEST_METHOD, QUERY_STRING...)
       ├─ 2. 创建管道 (Pipe 1 for STDIN, Pipe 2 for STDOUT)
       ├─ 3. fork() & dup2() 重定向子进程 stdin/stdout
       └─ 4. execve("./test.cgi", NULL, envp) 启动子进程
                 │
                 ▼
      [ CGI 子进程 (test.cgi) ]
                 │
                 ├─► 从 getenv("QUERY_STRING") 读取参数
                 ├─► 从 STDIN 读取 POST 提交的表单数据 (如有)
                 ├─► 执行业务逻辑 / 读写数据库
                 └─► 写入 STDOUT: "Content-Type: text/html\r\n\r\n<h1>Hello</h1>"
                 │
                 ▼
[ Web 服务器 (Master Process) ]
       │
       ├─ 5. 从 Pipe 2 读取 CGI 的输出数据
       ├─ 6. 加上 HTTP/1.1 200 OK 等响应头封装 (若是非 NPH 模式)
       └─ 7. SSL_write / write 发送回客户端
       │
       ▼
[ 客户端 Browser 渲染网页 ]
```

```text
[ Web服务器 (父进程) ]                    [ CGI程序 (子进程) ] 
│                                                 │ 
├── 1. 创建管道 Pipe1 (父->子) 与 Pipe2 (子->父) ───┤ 
│                                                 │ 
├── 2. fork() 复制出子进程 ─────────────────────────┤ 
│                                                 │ 
│                                                 │ (在子进程内执行): 
│                                                 ├── 3. dup2(pipe1_read, STDIN)                                                        // 标准输入 <- Pipe1 读端 
│                                                 ├── 4. dup2(pipe2_write, STDOUT)                                                     // 标准输出 -> Pipe2 写端 
│                                                 ├── 5. close 不需要的端                                                                   (pipe1_write, pipe2_read) 
│                                                 └── 6. execve("./cgi_bin", ...)                                                      // 替换镜像为 CGI 程序 
│                                                 │ 
(在父进程内处理):                                  │ 
7. close(pipe1_read, pipe2_write)                 │ 
   // 关掉父进程用不到的端                          │ 
│                                                 │ 
▼                                                 ▼ 
[ 父进程往 pipe1_write 写入 POST 数据 ] ───( Pipe1 )───> [ CGI 程序用 fread/cin(..., stdin) 读取 ] 
│                                                            │ 
8. close(pipe1_write) <--- 🌟极其重要!                       │ 
// 写入完毕立即关闭写端，向子进程发送 EOF                       │ 
│                                                            ├─► 执行业务逻辑 / 查                                                                    数据库 
│                                                            │ 
[ 父进程从 pipe2_read 循环读取数据 ] <───( Pipe2 )─── [ CGI 程序用printf/fwrite(..., stdout) 写入 ] 
│                                                             │ 
│                                                             └── 9. CGI 程序执行完                                                                      exit(0) 
▼       
[ 通过 SSL_write 发送响应给浏览器 ] 
│ 
10 . waitpid(pid, NULL, 0) 回收子进程资源
```

`dup2`: 执行 `dup2(oldfd, 0)` 之后，系统会**强行把 `0` 号接头从键盘上拔下来，插到 `oldfd` 连着的那个管道上**。从此以后，程序只要向 `0` 读数据，读到的就是管道里的东西了。会自动清理oldfd原本的连接。

---
**`dup2` 结合 `exec` 的底层本质：**

`dup2(oldfd, 1)` 的本质是**修改了当前进程在内核态中的“文件描述符表”**，让其中的 `1` 号槽位（标准输出）的指针，重定向到了 `oldfd` 所指向的内核文件对象（如管道）。

当执行 `exec` 时，内核**仅仅重置和替换了该进程在用户态的虚拟内存空间**（清空旧代码与变量，加载新程序），但**并没有创建新进程**。因此，驻留在内核态的进程控制块（PCB）以及其中的“文件描述符表”被完整地保留继承了。

新程序运行后，当它向文件描述符 `1` 写入数据时，内核依然会顺着表里没变过的指针，将数据送入之前接好的管道中。

---

### CGIC库：
https://boutell.com/cgic/cgic207.tar.gz  三方库


静态资源（Static Resources）**和**动态资源（Dynamic Resources）的区分，本质上取决于：**服务器返回给客户端的数据，是在“编译/开发阶段”就已经固定好的，还是在“运行阶段（Runtime）”由代码临时计算生成的。**


CGI 程序负责生成最终网页或 JSON，Web 服务器只负责做**透明数据搬运（Proxy/Gateway）**。

| 维度 / 环节 | 规范定义 (RFC 3875) | 详细实现细节与数据标准 |
| :--- | :--- | :--- |
| **1. 启动与进程模型** | **多进程隔离运行** | • 每当收到动态请求，Web 服务器通过 `fork()` + `exec()` 创建独立的 CGI 子进程[cite: 1, 3, 5]。<br>• 执行权限通常被降级（如 `www-data`），确保即使 CGI 程序崩溃也不会打扰主服务进程[cite: 1, 3, 5]。 |
| **2. 请求元数据传递** | **系统环境变量 (Environment Vars)** | **服务器通过设置系统环境变量向 CGI 程序传递 HTTP 请求头和连接信息（CGI 程序使用 `getenv()` 读取）：**<br>• `REQUEST_METHOD`：请求方法，如 `"GET"`、`"POST"`[cite: 12]。<br>• `QUERY_STRING`：URL `?` 后的查询参数字符串[cite: 12]。<br>• `CONTENT_TYPE`：请求体格式（POST 专用，如 `application/x-www-form-urlencoded`）。<br>• `CONTENT_LENGTH`：请求正文字节数（POST 专用）[cite: 12]。<br>• `SCRIPT_NAME` / `PATH_INFO`：CGI 脚本虚拟路径及附加路径[cite: 5]。<br>• `HTTP_*`：客户端自定义 HTTP Header（如 `HTTP_USER_AGENT`、`HTTP_COOKIE`）。 |
| **3. 请求正文传递 (POST Body)** | **标准输入 (`STDIN`) 重定向** | • 如果是 POST/PUT 请求，请求体数据（Body）不通过环境变量传递[cite: 12]。<br>• 服务器将客户端发来的原始 Body 数据，通过管道写入到 CGI 程序的标准输入 `STDIN` 中[cite: 1, 3, 5, 12]。<br>• CGI 程序根据 `CONTENT_LENGTH` 从 `STDIN` 读取指定长度的字节[cite: 12]。 |
| **4. 响应数据输出 (CGI Output)** | **标准输出 (`STDOUT`) 重定向** | • CGI 程序必须自行输出 HTTP 响应头 + 响应正文[cite: 1, 3, 5, 12]。<br>• 输出数据流通过管道捕获并送回 Web 服务器，格式分为两类：<br>&nbsp;&nbsp;1) **Parsed Header (默认)**：CGI 输出标准 Header，服务器解析补充后再发给浏览器[cite: 12]。<br>&nbsp;&nbsp;2) **NPH (Non-Parsed Header)**：CGI 直接输出完全包含 `HTTP/1.1 200 OK` 的完整原始报文[cite: 12]。 |
| **5. 输出报文标准结构** | **RFC 822 / HTTP Header 格式** | CGI 写入 `STDOUT` 的文本必须严格符合格式规范：<br>```text<br>Content-Type: text/html; charset=utf-8\r\n<br>Status: 200 OK\r\n<br>Set-Cookie: session_id=12345\r\n<br>\r\n  <-- 必须有空行分隔 Header 和 Body<br><html><body>...真正的 HTML 数据...</body></html><br>``` |
| **6. 错误处理与标准错误** | **标准错误流 (`STDERR`)** | • CGI 程序的 `STDERR` 被重定向到服务器的错误日志文件（如 `error.log`）。<br>• 如果 CGI 在打印 Header 前异常退出，Web 服务器捕获不到有效头信息，将自动向客户端返回 `500 Internal Server Error`[cite: 12]。 |

