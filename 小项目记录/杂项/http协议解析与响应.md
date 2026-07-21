
### get解析

- 对于get请求，可以不用管正文部分，一般是在请求行中携带请求信息

```http
GET /cgi-bin/query?id=5&type=bin HTTP/1.1 
Host: 127.0.0.1:8080 
User-Agent: Mozilla/5.0 (X11; Linux x86_64) 
Accept: application/json, text/html 
Connection: keep-alive
```

### post解析

```http
POST /cgi-bin/upload HTTP/1.1\r\n                  <- 1. 请求行
Host: 127.0.0.1:8080\r\n
User-Agent: Mozilla/5.0...\r\n
Content-Length: 154032\r\n                         <- 2. 关键头：告诉你的服务端整个正文有多大
Content-Type: multipart/form-data; boundary=----WebKitFormBoundaryabc\r\n <- 3. 关键头：表单边界(告诉服务端，边界的样式)
\r\n                                               <- 4. 空行（显式的头尾/正文分界线）
------WebKitFormBoundaryabc\r\n                     <- 5. 正文（Body）开始：表单边界符
Content-Disposition: form-data; name="program"; filename="my_tool.exe"\r\n
Content-Type: application/octet-stream\r\n          <- 告诉服务端这是一个二进制流文件
\r\n
[这里是 my_tool.exe 真正的二进制程序代码（大量乱码数据）]...
------WebKitFormBoundaryabc--\r\n                  <- 正文结束标记
```
- 对于post请求，需要考虑请求行 + 请求头（类型、文件大小） + 正文（类型）
- 根据正文的Content-Type，选择使用JSON解析还是一个文件


### 响应
```http
HTTP/1.1 200 OK 
Date: Sat, 18 Jul 2026 11:47:00 GMT 
Server: Apache/2.4.41 (Ubuntu) 
Content-Type: application/json; charset=UTF-8 
Content-Length: 45 Connection: keep-alive 

{ 
	"status": "success", 
	"message": "Hello World" 
}
```

- Content-Type : `主类型/子类型; 编码格式` 
	- `application/json`: JSON文件
	- text/plain: 文本文件。
	- text/html: html文件。

对于很大的文件处理，应该是先发响应头，再循环发数据
```c
static int CigRouter_stHandler(struct Epoll_task_s *task, int status_code){

    /* 静态资源处理 */

    /* 拼接真正的路径 */

    char real_path[512] = {0};

    snprintf(real_path, sizeof(real_path), "/home/siguyuan/porjects/project_web/resource%s", task->req->path);

  

    /* 先获取文件大小 */

    struct stat buf;

    memset(&buf, 0, sizeof(buf));

    int f_ret = stat(real_path, &buf);

    if(f_ret == -1){

        ERROR(ERRCOLOR, "stat: %s\n", strerror(errno));

        return HProto_sendError(task, ERR_HTTP_NOT_FOUND);

    }

  

    task->res->body_len = buf.st_size;

  

    /* 组装并发送头部数据 */

    int fd = open(real_path, O_RDONLY );

    if(fd == -1){

        ERROR(ERRCOLOR, "open: %s\n", strerror(errno));

        return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

    }

  

    HProto_resHead(task->res, status_code, HPROTO_TYPE_HTML);

  

    char head_buf[1024] = {0};

    int head_bytes = snprintf(head_buf , sizeof(head_buf),

                        "HTTP/1.1 %d %s\r\n"

                                "Content-Type: %s\r\n"

                                "Content-Length: %d\r\n"

                                "\r\n",    

                                task->res->status_code,

                                task->res->status_msg,

                                task->res->content_type,

                                task->res->body_len

                    );

    int head_w = SSL_write(task->ssl, head_buf, head_bytes);

    if (head_w <= 0) {

        close(fd);

        return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

    }

  

    /* 发送正文数据 */

    char body_buf[4096] = {0};

    ssize_t r_len = 0;

    int total_body_sent = 0;

  

    r_len = read(fd, body_buf, sizeof(body_buf));  

  

    while (r_len > 0) {

        int body_w = SSL_write(task->ssl, body_buf, r_len);

        if (body_w > 0) {

            total_body_sent += body_w;

            if (body_w < r_len) {

                close(fd);

                return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

            }

        }

        else {

            int ssl_err = SSL_get_error(task->ssl, body_w);

            if (ssl_err == SSL_ERROR_WANT_WRITE || ssl_err == SSL_ERROR_WANT_READ) {

                close(fd);

                return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

            }

            ERROR(ERRCOLOR, "SSL_write body error\n");

            close(fd);

            return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

        }

  

        r_len = read(fd, body_buf, sizeof(body_buf));  

    }

  

    if (r_len == -1) {

        ERROR(ERRCOLOR, "read file error: %s\n", strerror(errno));

        close(fd);

        return HProto_sendError(task, ERR_HTTP_INTERNAL_SERVER);

    }

  

    DEBUG(WHITE, "Static file sent completely. Total body: %d bytes\n", total_body_sent);

    close(fd);

  

    return 0;  

}
```