# Tiny-Shell命令手册

本文档汇总 `OrayOS-Tiny` 中 `TinyShell` 的命令、用法和示例。

## 1. 使用说明

- 命令提示符：`#`
- 查看全部命令：`help`
- 命令大小写敏感（建议全部小写）
- 部分命令受 Kconfig 开关控制，未启用时不会出现在 `help` 列表中

---

## 2. 命令总览（按类别）

### 2.1 基础与系统

- `help`, `?`：查看帮助
- `reboot`, `reset`：重启系统
- `exit`：退出会话（Telnet场景）
- `clear`：清屏
- `history`：命令历史（需启用）
- `free`：堆内存信息
- `top` / `ps`：任务信息
- `uptime`：系统运行时间
- `uname`：系统版本信息
- `chip`：芯片信息
- `irq`：中断状态
- `md`：内存十六进制查看

### 2.2 产品与配置

- `product`：产品信息查看/设置/保存
- `nvram`：NVRAM KV配置

### 2.3 网络（lwIP）

- `ifconfig`：网卡信息、IP配置、上下线
- `ping`：连通性测试
- `netstat`：lwIP统计信息
- `nslookup`：DNS解析
- `dns`：DNS服务器状态/设置/解析
- `dhcp`：DHCPv4/v6控制
- `route`：IPv4静态路由
- `route6`：IPv6静态路由
- `nat`：IPv4 NAT规则
- `tcpdump`：简易抓包打印（串口）
- `ipsec`：IPsec隧道接口与安全通道管理
- `iperf`：网络性能测试
- `phy`：以太网PHY读写

### 2.4 存储与文件系统

- `flash`：片内Flash操作
- `spiflash`：SPI Flash操作
- `mount/ls/mkdir/cat/rm/mkfile`：FATFS命令
- `lmount/lls/lmkdir/lcat/lrm/lmkfile`：LittleFS命令
- `sd`：SD卡命令

### 2.5 USB与模块

- `usb`：USB Host信息/枚举/复位
- `usbat`：向USB串口模块发送AT命令

### 2.6 安全与时间

- `rtc`：RTC时间读写
- `wdt`：看门狗初始化/喂狗
- `ntp`：NTP客户端状态/同步/服务器配置
- `wget`：HTTP/HTTPS下载（HTTPS取决于构建）
- `sm3` / `md5sum` / `sha256sum` / `sm2`：密码学测试命令

### 2.7 脚本与任务

- `cron`：定时任务管理
- `lua`：Lua解释器（启用时）

---

## 3. 详细命令说明与示例

## 3.1 基础命令

### `help` / `?`

- 说明：显示可用命令清单。
- 示例：
```bash
help
```

### `reboot` / `reset`

- 说明：系统软重启。
- 示例：
```bash
reboot
```

### `clear`

- 说明：清除终端显示。
- 示例：
```bash
clear
```

### `history`

- 说明：查看历史命令（需启用 `SHELL_HISTORY`）。
- 示例：
```bash
history
```

### `free`

- 说明：显示堆总量、空闲量和最小剩余水位。
- 示例：
```bash
free
```

### `uptime`

- 说明：显示系统运行时长。
- 示例：
```bash
uptime
```

### `uname`

- 说明：显示系统版本/平台信息。
- 示例：
```bash
uname
```

### `top` / `ps`

- 说明：查看任务列表和CPU占用（依赖 FreeRTOS trace 配置）。
- 示例：
```bash
top
ps
```

### `md`

- 说明：读取内存并以十六进制打印。
- 用法：`md <addr> [len]`
- 示例：
```bash
md 0x20000000 64
```

### `irq`

- 说明：查看中断使能/挂起/活动状态。
- 示例：
```bash
irq
```

---

## 3.2 产品与NVRAM

### `product`

- 用途：管理设备产品标识信息（名称、SN、生产日期、硬件版本、MAC），并写入持久化区域。
- 用法：
  - `product info`
  - `product save`
  - `product set <name|sn|date|hw_ver|mac> <value>`
- 示例：
```bash
product info
product set sn ORAY-2026-0001
product save
```

### `nvram`

- 用途：对 NVRAM 键值对进行增删改查与恢复默认，常用于网络和业务参数持久化。
- 用法：`nvram [set|get|del|reset|show] [key] [value]`
- 示例：
```bash
nvram show
nvram set net_ip 192.168.192.121
nvram get net_ip
nvram del net_ip
```

---

## 3.3 网络命令

### `ifconfig`

- 用途：查看或配置网络接口参数（IP、掩码、网关），并控制接口 up/down。
- 用法：
  - `ifconfig`
  - `ifconfig <ifname> up|down`
  - `ifconfig <ifname> <ip> <mask> [gw]`
- 示例：
```bash
ifconfig
ifconfig en0 up
ifconfig en0 192.168.10.10 255.255.255.0 192.168.10.1
```

### `ping`

- 用途：测试与目标主机的连通性、时延和丢包情况。
- 用法：`ping <ip_or_host> [count]`
- 示例：
```bash
ping 192.168.200.200 4
ping www.baidu.com
```

### `netstat`

- 说明：显示 lwIP 统计（需启用 `LWIP_STATS`）。
- 示例：
```bash
netstat
```

### `nslookup`

- 用途：查询域名对应的 IP 地址，定位 DNS 解析问题。
- 用法：`nslookup <hostname>`
- 示例：
```bash
nslookup www.baidu.com
```

### `dns`

- 用途：查看当前 DNS 服务器、修改 DNS 配置，并执行即时域名解析测试。
- 用法：`dns <status|set <idx> <ip>|resolve <host>>`
- 示例：
```bash
dns status
dns set 0 223.5.5.5
dns resolve www.qq.com
```

### `dhcp`

- 用途：启动/停止/续租 DHCP 客户端，自动获取网络参数（支持 DHCPv4/v6）。
- 用法：
  - `dhcp`
  - `dhcp start|stop|renew`
  - `dhcp v6 start|stop|state`（启用 DHCPv6 时）
- 示例：
```bash
dhcp start
dhcp renew
dhcp v6 state
```

### `route`（IPv4静态路由）

- 用途：维护 IPv4 静态路由表，用于多网段转发和下一跳控制。
- 用法：
  - `route show`
  - `route add <dest_ip> <netmask> <gateway> <metric> <ifname>`
  - `route add <dest_ip> <netmask> <ifname>`（兼容旧格式）
  - `route del <dest_ip> <netmask>`
  - `route delif <ifname>`
  - `route clear`
- 示例：
```bash
route show
route add 10.0.0.0 255.255.255.0 192.168.200.1 10 en0
route del 10.0.0.0 255.255.255.0
route clear
```

### `route6`（IPv6静态路由）

- 用途：维护 IPv6 静态路由前缀与出口接口映射。
- 用法：
  - `route6 show`
  - `route6 add <prefix/len> <ifname>`
  - `route6 del <prefix/len>`
- 示例：
```bash
route6 add 2001:db8:1::/64 en0
route6 show
route6 del 2001:db8:1::/64
```

### `nat`

- 用途：配置 IPv4 NAT 规则，实现内外网地址转换。
- 用法：
  - `nat add <out_if> <in_if> <src_net> <src_mask> <dst_net> <dst_mask>`
  - `nat del <out_if>`
  - `nat clear`
- 示例：
```bash
nat add en0 usb0 192.168.10.0 255.255.255.0 0.0.0.0 0.0.0.0
nat del en0
nat clear
```
- 注意：`out_if` 与 `in_if` 不能相同。

### `tcpdump`（简易抓包打印）

- 用途：按方向/协议/端口过滤并打印报文摘要与十六进制内容，便于串口调试网络问题。
- 用法：
  - `tcpdump show`
  - `tcpdump start [rx|tx|both] [all|arp|ip|tcp|udp|icmp] [port] [snaplen]`
  - `tcpdump stop`
- 示例：
```bash
tcpdump start both icmp 0 64
ping 192.168.200.200 1
tcpdump show
tcpdump stop
```

### `ipsec`

- 用途：初始化 IPsec 服务、创建/删除 IPsec 虚拟隧道接口，以及创建/删除静态 SA 通道；在启用 IKE 时可向 IKE 子系统发送创建/删除协商请求。
- 用法：
  - `ipsec init`
  - `ipsec ifadd <underlay_if> [ip] [mask] [gw]`
  - `ipsec ifdel`
  - `ipsec create <is_ipv6:0|1> <my_ip> <my_port> <peer_ip> <peer_port> <tcp|udp> <spi_c> <spi_s> <enc> <integ> <ik_hex> <ck_hex> [transport|tunnel]`
  - `ipsec del <index>`
  - `ipsec status`
  - `ipsec ike_create <ike_server_ip> <is_child_ipv6:0|1> <my_ip> <peer_ip> <tcp|udp> <my_port_from> <my_port_to> <peer_port_from> <peer_port_to> [transport|tunnel]`（需启用 `LWIP_IKE`）
  - `ipsec ike_del <ike_server_ip> <is_child_ipv6:0|1> <my_ip> <peer_ip> <tcp|udp> <my_port_from> <my_port_to> <peer_port_from> <peer_port_to> [transport|tunnel]`（需启用 `LWIP_IKE`）
- 参数说明：
  - `enc` 支持：`null`、`aes_ctr_128`、`aes_cbc_128`、`aes_cbc_192`、`aes_cbc_256`、`3des`
  - `integ` 支持：`hmac_md5_96`、`hmac_sha1_96`、`aes_xcbc_96`
  - `ik_hex`/`ck_hex` 为十六进制密钥字符串（偶数长度，不带空格）
  - 模式默认 `transport`，可选 `tunnel`
- 示例：
```bash
ipsec init
ipsec ifadd en0 10.10.10.1 255.255.255.0 0.0.0.0
ipsec create 0 10.10.10.1 5000 10.10.10.2 5000 udp 0x1001 0x2001 aes_cbc_128 hmac_sha1_96 00112233445566778899AABBCCDDEEFF 00112233445566778899AABBCCDDEEFF transport
ipsec status
ipsec del 0
ipsec ifdel
```

### `iperf`

- 用途：执行吞吐性能测试，评估链路带宽和方向性能（正向/反向）。
- 用法：`iperf [-s|-c <ip>] [-R]`
- 示例：
```bash
iperf -s
iperf -c 192.168.192.121
iperf -c 192.168.192.121 -R
```

### `phy`

- 用途：读取或写入 PHY 寄存器，用于以太网链路底层诊断与调试。
- 用法：
  - `phy read [reg]`
  - `phy write <reg> <val>`
- 示例：
```bash
phy read 1
phy write 0 0x1200
```

---

## 3.4 Flash / SPI Flash / SD

### `flash`

- 用途：对片内 Flash 分区与数据进行查询、擦除、写入、读取等维护操作。
- 用法：`flash <info|split|protect|erase|write|read>`
- `split` 子命令说明：
  - 用法：`flash split <0-7>`
  - 作用：设置 Code/RAM 划分模式（通过 `RAM split` 选项在代码区容量与 RAM 容量之间做取舍）。
  - 取值范围：`0~7`，超出范围会提示 `Invalid mode. Range 0-7.`
  - 模式对应关系（与芯片架构有关）：
    - `CONFIG_CPU_ARCH_V4F`：
      - `0/1/2/3`：`192KB Code + 128KB RAM`
      - `4/5`：`256KB Code + 64KB RAM`
      - `6`：`128KB Code + 192KB RAM`
      - `7`：`288KB Code + 32KB RAM`
    - 非 `CONFIG_CPU_ARCH_V4F`：
      - `0/1`：`128KB Code + 64KB RAM`
      - `2/3`：`144KB Code + 48KB RAM`
      - `4/5/6/7`：`160KB Code + 32KB RAM`
- 示例：
```bash
flash info
flash split 6
flash read 0x08000000
flash erase 0x08020000 4096
flash write 0x08020000 0x5A
```

### `spiflash`

- 用途：对外部 SPI Flash 执行信息读取、读写、擦除和基础测试。
- 用法：`spiflash <info|read|write|erase|test>`
- 示例：
```bash
spiflash info
spiflash read 0x0 256
spiflash erase 0x1000
spiflash test
```

### `sd`

- 用途：初始化 SD 卡并执行基础扇区读写验证。
- 用法：`sd <init|info|read|write>`
- 示例：
```bash
sd init
sd info
sd read 0 1
```

---

## 3.5 文件系统命令

### FATFS

- 用途：管理 FAT 文件系统上的目录与文件（挂载、列目录、创建、读取、删除）。
- 命令：`mount`, `ls`, `mkdir`, `cat`, `rm`, `mkfile`
- 示例：
```bash
mount
ls /
mkdir /log
mkfile /log/a.txt hello
cat /log/a.txt
rm /log/a.txt
```

### LittleFS

- 用途：管理 LittleFS 文件系统上的目录与文件，适合小容量闪存场景。
- 命令：`lmount`, `lls`, `lmkdir`, `lcat`, `lrm`, `lmkfile`
- 示例：
```bash
lmount
lls /
lmkdir /cfg
lmkfile /cfg/net.txt ip=192.168.1.10
lcat /cfg/net.txt
lrm /cfg/net.txt
```

---

## 3.6 USB / 模块

### `usb`

- 用途：查看 USB Host 设备状态、设备列表，并执行总线复位。
- 用法：`usb <info|reset|list>`
- 示例：
```bash
usb info
usb list
usb reset
```

### `usbat`

- 用途：向 USB 串口模块透传 AT 指令，读取模组状态或下发控制命令。
- 用法：`usbat <port_number> <AT_command>`
- 示例：
```bash
usbat 0 ATI
usbat 0 AT+CSQ
```

---

## 3.7 安全与时间

### `rtc`

- 用途：读取或设置 RTC 时间戳，为日志、证书校验等功能提供时间基准。
- 用法：`rtc <get|set> [timestamp]`
- 示例：
```bash
rtc get
rtc set 1770000000
```

### `wdt`

- 用途：初始化看门狗并定期喂狗，防止系统异常卡死。
- 用法：`wdt <init|feed> [timeout_ms]`
- 示例：
```bash
wdt init 5000
wdt feed
```

### `ntp`

- 用途：配置 NTP 服务器并触发同步，校准系统时间。
- 用法：`ntp <status|sync|server [addr]>`
- 示例：
```bash
ntp status
ntp sync
ntp server ntp1.aliyun.com
```

### `wget`

- 用途：通过 HTTP/HTTPS 下载文件，常用于连通性验证或配置拉取。
- 用法：`wget <url>`
- 示例：
```bash
wget http://example.com/index.html
wget https://www.baidu.com/index.html
```

### `sm3`, `md5sum`, `sha256sum`, `sm2`

- 用途：执行哈希与国密算法测试，验证密码库功能和计算结果。
- 用法：
  - `sm3 <string>`
  - `md5sum <string>`
  - `sha256sum <string>`
  - `sm2 <keygen|test|encrypt|sign>`
- 示例：
```bash
sm3 hello
md5sum hello
sha256sum hello
sm2 keygen
sm2 encrypt hello
sm2 sign hello
```

---

## 3.8 脚本与任务

### `cron`

- 说明：定时任务管理（具体子命令以 `cron` 帮助输出为准）。
- 示例：
```bash
cron
```

### `lua`

- 说明：Lua解释器（启用 `CONFIG_LIB_LUA` 时）。
- 示例：
```bash
lua
```

---

## 4. 常见排查建议

- 先执行 `help`，确认命令是否已编译进当前固件。
- 命令不存在通常是对应 Kconfig 未开启。
- 网络问题先看：
  - `ifconfig`
  - `dhcp`
  - `dns status`
  - `route show`
  - `ipsec status`
  - `phy read`
- 抓包建议：
```bash
tcpdump start both icmp 0 64
ping <目标IP> 1
tcpdump stop
```

---

## 5. 文档版本历史

| 版本 | 日期 | 修改人 | 说明 |
|---|---|---|---|
| v1.1 | 2026-03-18 | AI Assistant | 增加文档版本历史章节。 |
| v1.0 | 2026-03-18 | 项目组 | 初版命令手册。 |
