使用官方提供的一个标志接口
```c
struct sysinfo {
   long uptime;             /* Seconds since boot */
   unsigned long loads[3];  /* 1, 5, and 15 minute load averages */
   unsigned long totalram;  /* Total usable main memory size */
   unsigned long freeram;   /* Available memory size */
   unsigned long sharedram; /* Amount of shared memory */
   unsigned long bufferram; /* Memory used by buffers */
   unsigned long totalswap; /* Total swap space size */
   unsigned long freeswap;  /* Swap space still available */
   unsigned short procs;    /* Number of current processes */
   unsigned long totalhigh; /* Total high memory size */
   unsigned long freehigh;  /* Available high memory size */
   unsigned int mem_unit;   /* Memory unit size in bytes */
   char _f[20-2*sizeof(long)-sizeof(int)];
							/* Padding to 64 bytes */
};


```

- `uptime`: 从系统本次**开机到现在所经过的秒数**。
- `loads`: 包含了系统过去 **1 分钟、5 分钟和 15 分钟**的 CPU 平均负载（Load Average）。
	- 数值**不能直接用**。因为内核为了避免在内部使用浮点数，把负载值乘以了 `SI_LOAD_SHIFT`（即 $2^{16} = 65536$）。
	- `double load_1min = (double)si.loads[0] / 65536;`
- `totalram`:系统**总共可用的物理内存**。(内存页的数据量，非字节)
- `freeram`:完全**处于空闲状态的物理内存**。(内存页的数据量，非字节)
- `sharedram`:多个进程之间**共享的内存总量**（如 tmpfs 文件系统、进程间通信的共享内存 shm 等）。(内存页的数据量，非字节)
- `bufferram`:专门用来**给磁盘块设备做缓冲（Buffers）的内存**。(内存页的数据量，非字节)
- `totalswap`:系统配置的 **Swap（交换分区/虚拟内存）的总大小**。(内存页的数据量，非字节)
- `freeswap`:当前 **Swap 分区还剩下多少空间**可用。(内存页的数据量，非字节)
- `procs`:当前系统中**正在运行和等待运行的进程总数**。(内存页的数据量，非字节)
- `mem_unit`:内存单元大小，为字节
	-  `实际字节数 = 字段值 * si.mem_unit` （`mem_unit` 是单页字节数，通常在更新的 `sysinfo` 结构体版本中会作为一个单独的元素存在，或者你可以直接查出它）。
- `_f`: 用于内核扩展结构体使用的

接口：`int sysinfo(struct sysinfo *info);`