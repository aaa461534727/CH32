# 4G 模块 AT 与拨号手册(EC200U 与 ML307系列)

本手册用于统一说明两类模块的 AT 使用方式，并明确区分：

- **通用 AT 命令**（两者都可用或语义等价）
- **EC200 独有命令**（`AT+Q...`）
- **ML307 独有命令**（`AT+M...`）

---

## 1. 快速选择：你该看哪一部分

- **你用的是 EC200U**：先看 `第2章`（通用），再看 `第3章`（EC200拨号流程）
- **你用的是 ML307 系列**：先看 `第2章`（通用），再看 `第4章`（ML307拨号流程）
- **你在迁移代码**：重点看 `第5章`（独有命令拆分对照）

---

## 2. 通用 AT 命令（EC200 / ML307 合并）

> 说明：命令返回会随固件有细微差异，以下以常见格式为准。

| 功能 | 命令 | 典型返回 | 备注 |
|---|---|---|---|
| 通信测试 | `AT` | `OK` | 串口连通性 |
| 回显开关 | `ATE0` / `ATE1` | `OK` | MCU 通常用 `ATE0` |
| 产品信息 | `ATI` | 厂商/型号/版本 | 查询模块标识 |
| 固件版本 | `AT+CGMR` | 版本字符串 | 查询版本号 |
| SIM 状态 | `AT+CPIN?` | `+CPIN: READY` | READY 表示可用 |
| IMEI 查询 | `AT+CGSN` | `86xxxxxxxxxxxx` | 部分 ML307 固件也支持 `AT+GSN=1` |
| 信号强度 | `AT+CSQ` | `+CSQ: <rssi>,<ber>` | `rssi` 越大越好 |
| 运营商状态 | `AT+COPS?` | `+COPS: ...` | 查询运营商与制式 |
| LTE 注册状态 | `AT+CEREG?` | `+CEREG: 0,1/5` | 1 本地，5 漫游 |
| APN/PDP 配置 | `AT+CGDCONT=1,"IPV4V6","CMNET"` | `OK` | 按实际 APN 修改 |
| PDP 鉴权 | `AT+CGAUTH=1,0,"",""` | `OK` | 需要鉴权时使用 |
| 查询 PDP 配置 | `AT+CGDCONT?` | `+CGDCONT: ...` | 核对配置是否生效 |

推荐最小检查序列：

```text
AT
ATE0
AT+CPIN?
AT+CSQ
AT+COPS?
AT+CEREG?
AT+CGDCONT?
```

---

## 3. EC200 拨号逻辑（Quectel `AT+Q...`）

### 3.1 流程概览

```text
基础检查 -> QICSGP 配置APN -> QIACT 激活PDP -> 业务命令(TCP/MQTT/HTTP)
```

### 3.2 拨号与地址获取

```text
// 1) 配置 APN
AT+QICSGP=1,1,"CMNET","","",1
OK

// 2) 激活 PDP
AT+QIACT=1
OK

// 3) 查询 IP
AT+QIACT?
+QIACT: 1,1,1,"10.x.x.x"
OK
```

### 3.3 常见业务命令

- **TCP/UDP**
  - `AT+QIOPEN`
  - `AT+QISEND`
  - `AT+QIRD`
  - `AT+QICLOSE`
- **MQTT**
  - `AT+QMTCFG`
  - `AT+QMTOPEN`
  - `AT+QMTCONN`
  - `AT+QMTSUB`
  - `AT+QMTPUB`
- **HTTP(S)**
  - `AT+QHTTPCFG`
  - `AT+QHTTPURL`
  - `AT+QHTTPGET`
  - `AT+QHTTPREAD`
  - `AT+QHTTPPOST`

### 3.4 EC200 扩展能力（可选）

- 小区信息：`AT+QENG="servingcell"`
- 文件系统：`AT+QFLDS` / `AT+QFLST` / `AT+QFUPL` / `AT+QFREAD` / `AT+QFDEL`
- GNSS：`AT+QGNSSC` / `AT+QGNSSRD` / `AT+QGNSSLOC`
- 关机：`AT+QPOWD=1`

---

## 4. ML307 系列拨号逻辑（CMIOT `AT+M...`）

### 4.1 流程概览

```text
基础检查 -> CGDCONT 配置APN -> MDIALUPCFG 配置拨号协议 -> MDIALUP 拨号
```

### 4.2 拨号协议配置（RNDIS/ECM）

```text
// 查询当前协议
AT+MDIALUPCFG="mode"
+MDIALUPCFG: "mode",0
OK

// 设置 RNDIS
AT+MDIALUPCFG="mode",0
OK

// 设置 ECM
AT+MDIALUPCFG="mode",1
OK
```

### 4.3 上位机网卡拨号（核心命令）

```text
// 建立连接（cid=1）
AT+MDIALUP=1,1
OK
+MDIALUP: 1,1,"10.x.x.x","10.x.x.1","183.x.x.x","183.x.x.x"

// 查询状态
AT+MDIALUP?
+MDIALUP: 1,1,"10.x.x.x",...
OK

// 断开连接
AT+MDIALUP=1,0
OK
```

### 4.4 模组侧数据连接（可选）

```text
AT+MIPCALL=1,1   // 建立
AT+MIPCALL=0,1   // 断开
```

### 4.5 ML307 常用扩展命令

- 自动连网：`AT+MUECONFIG="autoconn",1`
- 无线信息：`AT+MUESTATS="radio"` / `"cell"`
- 读取 ICCID：`AT+MCCID`
- 软关机/重启：`AT+MPOF` / `AT+MREBOOT`
- 频点相关：`AT+MLOCKFREQ` / `AT+MCSEARFCN`

> 注意：ML307 子型号差异较大，建议先执行：
> - `AT+MDIALUPCFG=?`
> - `AT+MUECONFIG=?`

---

## 5. 独有命令拆分对照（重点）

### 5.1 EC200 独有（主要 `AT+Q...`）

- PDP 快捷配置与激活：`QICSGP` / `QIACT`
- Socket：`QIOPEN` / `QISEND` / `QIRD` / `QICLOSE`
- MQTT：`QMTCFG` / `QMTOPEN` / `QMTCONN` / `QMTSUB` / `QMTPUB`
- HTTP：`QHTTPCFG` / `QHTTPURL` / `QHTTPGET` / `QHTTPREAD` / `QHTTPPOST`
- GNSS：`QGNSSC` / `QGNSSRD` / `QGNSSLOC`
- 文件系统：`QFLDS` / `QFLST` / `QFUPL` / `QFREAD` / `QFDEL`

### 5.2 ML307 独有（主要 `AT+M...`）

- 拨号协议：`MDIALUPCFG`
- 上位机拨号：`MDIALUP`
- 模组数据连接：`MIPCALL`
- UE 行为配置：`MUECONFIG`
- 无线统计：`MUESTATS`
- 维护控制：`MPOF` / `MREBOOT` / `MLOCKFREQ` / `MCSEARFCN`

---

## 6. 典型问题与排查

### 6.1 拨号失败或无网

1. `AT+CPIN?` 不是 `READY`
2. `AT+CSQ` 信号差（如 `99`）
3. APN 配置错误（`CGDCONT/QICSGP`）
4. 运营商未注册（`CEREG` 非 1/5）
5. 主机网卡未配置 IP / 路由 / DNS（尤其 ML307 的 ECM/RNDIS 场景）

### 6.2 命令能执行但业务不通

- EC200：确认 `QIACT` 成功，再做 `QMTOPEN/QIOPEN/QHTTP...`
- ML307：确认 `MDIALUP?` 已有有效 IP/DNS，再做上层协议
- 注意 URC：很多命令 `OK` 仅表示命令受理，结果需看后续 URC

---

## 7. MCU 串口调试注意事项

1. 所有 AT 命令以 `\r\n` 结尾
2. 建议关闭回显 `ATE0`
3. 发送变长数据时，结束符为 `0x1A`（Ctrl+Z）
4. 不同模块电平可能不同，需确认串口电平匹配

---

## 8. 参考文档

- `docs/ML307C/ML307C_拨号上网用户手册_V1.0.0.pdf`
- `docs/ML307C/扩展AT用户手册_4G系列_V1.7.4.pdf`
- 其余协议文档（TCP/IP、MQTT、HTTP、SSL）见 `docs/ML307C` 目录
