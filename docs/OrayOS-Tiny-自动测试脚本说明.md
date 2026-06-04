# OrayOS-Tiny 自动测试脚本说明

本文档说明 `tools/script` 目录下自动测试脚本的用途、参数和典型用法。

## 1. 脚本列表

- `tools/script/websocket_stress.py`：WebSocket 接口压测
- `tools/script/web_http_stress.py`：HTTP 页面压测（支持先通过 WebSocket 登录）
- `tools/script/web_browser_stress.py`：浏览器行为模拟压测（页面 + 资源 + WebSocket 交互）
- `tools/script/wireguard_apply.py`：WireGuard 配置自动下发与可选串口验证

## 2. 运行环境

- Python 3.8+（建议 3.10+）
- 默认不依赖第三方包，均使用 Python 标准库
- 设备默认参数：
  - 设备 IP：`192.168.1.10`
  - HTTP 端口：`80`
  - WebSocket 端口：`8080`
  - 用户名/密码：`admin/admin`

建议在仓库根目录执行：

```bash
cd /path/to/OrayOS-Tiny
```

## 3. WebSocket 接口压测

脚本：`tools/script/websocket_stress.py`

### 3.1 作用

- 建立多个 WebSocket 客户端并发连接
- 可选先发送登录指令
- 批量发送命令并统计收发、JSON 解析成功率、错误数和 QPS

### 3.2 常用参数

- `--host`：设备 IP（默认 `192.168.1.10`）
- `--port`：WebSocket 端口（默认 `8080`）
- `--clients`：并发客户端数（默认 `1`）
- `--duration`：测试时长（秒）
- `--commands`：命令列表，逗号分隔
- `--interval`：每轮命令发送后的休眠
- `--recv-window`：每轮发送后接收窗口时间
- `--no-login`：跳过登录流程

### 3.3 示例

```bash
python3 tools/script/websocket_stress.py \
  --host 192.168.1.10 \
  --port 8080 \
  --clients 4 \
  --duration 60 \
  --commands get_dev_info,get_net_info,get_sys_info
```

## 4. HTTP 页面压测（登录后）

脚本：`tools/script/web_http_stress.py`

### 4.1 作用

- 多线程并发访问网页路径
- 支持压测前先走一次 WebSocket 登录
- 统计 HTTP 状态码分布、RPS、时延和网络错误

### 4.2 常用参数

- `--host`：设备 IP
- `--port`：HTTP 端口（默认 `80`）
- `--clients`：并发客户端（默认 `8`）
- `--duration`：测试时长（秒）
- `--paths`：访问路径列表，逗号分隔
- `--timeout`：请求超时（秒）
- `--ws-port`：用于登录的 WS 端口（默认 `8080`）
- `--user/--password`：登录账号密码
- `--skip-login`：跳过登录（页面不需要登录时可用）

### 4.3 示例

```bash
python3 tools/script/web_http_stress.py \
  --host 192.168.1.10 \
  --port 80 \
  --ws-port 8080 \
  --user admin \
  --password admin \
  --clients 6 \
  --duration 60 \
  --paths /,/index.html,/network.html,/system.html
```

## 5. 浏览器行为模拟压测（推荐）

脚本：`tools/script/web_browser_stress.py`

### 5.1 作用

该脚本用于“模拟浏览器访问”，比纯 HTTP 压测更接近真实前端行为：

- 先访问登录页，再通过 WebSocket 登录
- 访问业务页面并自动抓取页面中同源资源（`src/href`）
- 自动维护 Cookie
- 根据页面发送对应 WebSocket 命令（如 `get_dev_info`、`get_netcfg`）
- 支持 WS/HTTP 连接异常后的重连与退避
- 可通过错误率阈值判断测试是否失败

### 5.2 常用参数

- `--host`：设备 IP
- `--http-port`：HTTP 端口（默认 `80`）
- `--ws-port`：WebSocket 端口（默认 `8080`）
- `--user/--password`：登录账号密码
- `--clients`：并发浏览器会话数（默认 `2`）
- `--duration`：测试时长（秒）
- `--pages`：页面池，逗号分隔
- `--page-interval`：页面动作间隔
- `--recv-window`：每轮动作后 WS 接收窗口
- `--max-http-err-rate`：HTTP 错误率阈值（默认 `0.05`）
- `--self-test`：运行本地自测（无需连接真实设备）

### 5.3 示例

1) 先做本地自测：

```bash
python3 tools/script/web_browser_stress.py --self-test
```

2) 对真实设备做 60 秒模拟浏览器压测：

```bash
python3 tools/script/web_browser_stress.py \
  --host 192.168.1.10 \
  --http-port 80 \
  --ws-port 8080 \
  --user admin \
  --password admin \
  --clients 2 \
  --duration 60
```

3) 提高并发（建议逐步提升）：

```bash
python3 tools/script/web_browser_stress.py \
  --host 192.168.1.10 \
  --clients 4 \
  --duration 120 \
  --page-interval 0.3
```

## 6. WireGuard 配置自动下发

脚本：`tools/script/wireguard_apply.py`

### 6.1 作用

- 从 `wireguard .conf` 文件读取关键配置
- 通过 WebSocket 登录并下发 `set_vpn_config`
- 可选发送重启命令
- 可选通过串口执行 ping 做连通性验证

### 6.2 常用参数

- `--conf`：WireGuard 配置文件（默认 `wireguard_test.conf`）
- `--host`：设备 IP
- `--ws-port`：WebSocket 端口
- `--user/--password`：登录账号密码
- `--disable-vpn`：只执行禁用 VPN
- `--reboot`：下发后重启
- `--verify-serial`：串口验证
- `--serial-dev`：串口设备（默认 `"/dev/ttyUSB0"`）
- `--ping-target`：验证目标（默认从 `AllowedIPs` 自动取首个 IP）

### 6.3 示例

```bash
python3 tools/script/wireguard_apply.py \
  --conf wireguard_test.conf \
  --host 192.168.1.10 \
  --ws-port 8080 \
  --user admin \
  --password admin \
  --reboot \
  --verify-serial \
  --serial-dev /dev/ttyUSB0
```

## 7. 返回码约定（建议）

不同脚本返回码略有区别，常见约定如下：

- `0`：执行成功（满足脚本成功判定）
- `1`：测试失败（如出现发送/接收异常、5xx、错误率超阈值等）
- `2` 及以上：通常表示登录失败、无成功会话或参数/流程错误（具体以脚本实现为准）

## 8. 常见问题

### 8.1 登录失败

- 确认 `--user/--password` 是否正确
- 确认 WebSocket 服务端口是否为 `8080`
- 可先手动访问 Web 页验证设备在线

### 8.2 压测中断或错误增多

- 先降低 `--clients`，再逐步上调
- 适当增加 `--page-interval` 或 `--timeout`
- 对浏览器模拟脚本可调高 `--max-http-err-rate`（例如 `0.1`）做容错评估

### 8.3 设备不可达

- 确认主机到设备网络连通（同网段、路由和防火墙）
- 使用正确设备地址（当前常用：`192.168.1.10`）

