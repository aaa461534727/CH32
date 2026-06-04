# NVRAM 使用文档

OrayOS-Tiny 集成了 [FlashDB](https://github.com/armink/FlashDB) 作为 NVRAM 存储方案，使用片上 Flash 模拟 Key-Value 数据库。

## 1. 功能特性
- **Key-Value 存储**：支持字符串类型的键值对存储。
- **掉电保存**：数据存储在片上 Flash 中，重启不丢失。
- **磨损平衡**：FlashDB 内部实现了磨损平衡算法，延长 Flash 寿命。
- **Shell 交互**：提供便捷的命令行工具进行管理。

## 2. 配置选项 (Kconfig)
在 `menuconfig` 中启用 NVRAM 功能：

```text
Drivers  --->
    [*] Enable NVRAM
        [*] Enable FlashDB as NVRAM
        (0x1000) NVRAM Size                # NVRAM 分区大小 (默认 4KB)
        (0x2D000) Product Storage in Flash offset # Flash 偏移地址
```

- **Enable NVRAM**: 总开关。
- **Enable FlashDB as NVRAM**: 选用 FlashDB后端。
- **NVRAM Size**: 分配给 NVRAM 的 Flash 空间大小，建议至少 4KB (1个扇区)。
- **NVRAM Offset**: 相对于 Flash 基地址 (`0x08000000`) 的偏移量。需确保不与代码区 (`0x08000000` 开始) 或其他数据区冲突。

## 3. Shell 命令
系统启动后，可通过串口终端使用 `nvram` 命令。

### 3.1 显示所有键值对
```bash
> nvram show
key1=value1
test=123
```

### 3.2 设置/更新键值
```bash
> nvram set <key> <value>
# 示例
> nvram set wifi_ssid "MyWiFi"
Saved.
```

### 3.3 获取键值
```bash
> nvram get <key>
# 示例
> nvram get wifi_ssid
MyWiFi
```

### 3.4 删除键值
```bash
> nvram del <key>
# 示例
> nvram del wifi_ssid
Deleted.
```

### 3.5 重置 (清空所有数据)
```bash
> nvram reset
NVRAM Reset.
```

## 4. 开发指南

### 4.1 C API 调用
在代码中可以直接调用封装好的 NVRAM 接口 (需包含相关头文件):

```c
// 示例 (伪代码，具体查看 cmd_nvram.c 实现)
extern fdb_kvdb_t kvdb;

// 设置
fdb_kv_set(&kvdb, "boot_count", "10");

// 获取
char *val = fdb_kv_get(&kvdb, "boot_count");
if (val) {
    printf("Boot Count: %s\n", val);
}
```

### 4.2 启动初始化
系统在 `main.c` 中自动调用 `nvram_init()` 进行初始化：

```c
#ifdef CONFIG_NVRAM_USE_FLASHDB
    /* Initialize NVRAM (FlashDB) */
    printf("[NVRAM] Initializing...\r\n");
    extern int nvram_init(void);
    if (nvram_init() == 0) {
        printf("[NVRAM] Init Success\r\n");
    } else {
        printf("[NVRAM] Init Failed\r\n");
    }
#endif
```

## 5. 分区说明
默认配置下，FlashDB 使用 `fdb_kvdb1` 分区，该分区映射到 On-Chip Flash 的指定偏移处。

- **Flash 名称**: `onchip_flash`
- **分区名称**: `fdb_kvdb1`
- **默认偏移**: `0x2D000` (如果 Flash 总大小为 256KB 或更大，请确保此偏移在有效范围内且未被覆盖)
- **默认大小**: `4KB`
