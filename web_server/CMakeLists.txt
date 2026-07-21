add_executable(server 
    main.c
    server.c
    utils.c
    epoll.c
    listen.c
    cgi_router.c
    ssl.c
    http_protocol.c
    cgi_mem.c
    cgi_wttr.c
    cgi_quotes.c
)

# 定义宏 —— 区分调式版本和测试版本
target_compile_definitions(server PUBLIC _DEBUG)

# 变量
set(SQLITE_DIR "/home/siguyuan/lib/sqlite")
set(OPENSSL_DIR "/home/siguyuan/lib/openssl")

# openssl库
target_include_directories(server PUBLIC ${SQLITE_DIR}/include)
target_link_directories(server PUBLIC ${SQLITE_DIR}/lib)
target_link_libraries(server PUBLIC sqlite3) 

# SQLite库
target_include_directories(server PUBLIC ${OPENSSL_DIR}/include)
target_link_directories(server PUBLIC ${OPENSSL_DIR}/lib64)
target_link_libraries(server PUBLIC crypto ssl) 