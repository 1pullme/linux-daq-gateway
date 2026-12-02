# 嵌入式 Linux 数据采集网关（C++11）

采集线程与上传线程完全解耦的轻量网关：**采集 → 无锁环形缓冲 → 批量 TCP 上报**。
网络变慢或断开时不会阻塞采样，恢复后继续按序上传。

```
 ┌──────────────┐   push    ┌──────────────────┐   pop(batch)  ┌──────────────┐
 │ collector    │ ────────> │ RingBuffer (SPSC)│ ────────────> │ uploader     │ ──TCP──> server
 │ 20ms/sample  │           │ 4096 slots       │               │ reconnect    │
 └──────────────┘           └──────────────────┘               └──────────────┘
```

## 特性

- **无锁环形缓冲**：单生产者/单消费者，`std::atomic` 头尾指针，热路径不加锁；容量为 2 的幂，取模用掩码。
- **线程解耦**：采集线程只负责采样入队，上传线程负责批量打包和发送，互不阻塞。
- **批量上报**：默认每批 50 个采样点，一次 `send`，减少系统调用与 TCP 小包。
- **断网重连**：指数退避（0.5s → 8s 封顶），连接使用非阻塞 connect + select 超时，避免死等。
- **配置化**：`key = value` 配置文件，采样周期、批量大小、缓冲深度、目标地址都可改，不用重新编译。
- **分级日志**：`DBG/INF/WRN/ERR`，控制台 + 文件双输出，带毫秒时间戳。

## 构建

Linux：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

Windows（MinGW / MSVC，代码里已做 winsock 适配）：

```bat
g++ -std=c++11 -O2 -I include src\main.cpp src\logger.cpp src\tcp_client.cpp -o build\gateway.exe -lws2_32
```

## 运行

```bash
# 1) 起一个假的 TCP 接收端（Python 3）
python tools/fake_server.py --port 9000

# 2) 另开终端跑网关
./build/daq_gateway config/gateway.conf
```

输出示例（实测）：

```
[16:56:12.142] INF collector started (period=20 ms)
[16:56:12.142] INF uploader started (target=127.0.0.1:9100)
[16:56:12.145] INF connected to 127.0.0.1:9100
[16:56:17.143] INF stats produced=244 sent=244 dropped=0 buffered=0
```

接收端：

```
client connected: ('127.0.0.1', 5231x)
  total=100  ~27.1 samples/s  last=...,33.31
  total=300  ~38.5 samples/s  last=...,26.49
client disconnected
```

## 设计说明

**为什么用环形缓冲而不是队列加锁？**
采样是硬实时的（周期 20ms），而网络发送可能阻塞几百毫秒。用互斥锁队列时，发送慢会直接拖慢采样；环形缓冲让两侧各自推进指针，只在缓冲区满/空时才有感知，最坏情况是丢样本而不是卡采样——`dropped` 计数会如实反映。

**为什么重连要退避？**
服务器重启时，客户端若立即重连会形成雪崩。这里用指数退避（0.5s 翻倍到 8s），既保证恢复速度，又不会打爆服务端。

**为什么连接要超时？**
默认 `connect()` 在目标不可达时可能阻塞几十秒，上传线程会被拖住、缓冲区被写满。改成非阻塞 + `select(timeout)` 后，失败能在 3 秒内返回并进入退避。

## 测试

```bash
./build/test_ring_buffer
# all ring buffer tests passed
```

覆盖：FIFO 顺序、满载拒绝、出队后再入队、跨数组末尾的回绕、10 万条数据的顺序一致性。

## 目录

```
include/   ring_buffer.h  logger.h  tcp_client.h
src/       main.cpp  logger.cpp  tcp_client.cpp
tests/     test_ring_buffer.cpp
tools/     fake_server.py
config/    gateway.conf
```

## 已知限制

- 数据源目前是模拟信号（`read_sensor()`），接真实传感器时替换成 ADC / I2C 读取即可；
- 断网期间不做落盘缓存（RAM 缓冲满了会丢样本），如需掉电不丢需要加本地文件队列；
- 单连接单目标，暂不支持多路复用与 TLS。

## License

MIT
