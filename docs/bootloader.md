完整的CH32V30X Bootloader开发需求：

* 参考./reference-project/CH32V307EVT/EVT/EXAM/IAP目录的代码, 为本项目重新构建一个bootloader。
* 支持CH32V307/CH32V317 系列MCU。
* bootloader仅使用C语言和汇编语言编写。
* bootloader 源码完全独立，整个源码限制在仓库根目录 `./bootloader/` 下，不能引用其他目录源码。
* 整个bootloader大小不能超过4KB。
* 默认OrayOS-Tiny系统存放在bootloader的4KB之后开始，启动的时候跳该地址执行代码。
* 代码使用Linux内核代码风格，禁止使用驼峰和匈牙利命名法。
* 支持通过USB 和UART1串口更新固件。
* 支持UART串口交互的开机菜单，在启动时有启动菜单，选择默认模式/UART刷机模式/USB刷机模式。
* 默认增加编译选项，可以关闭USB刷机支持。
* 编写用于UART和USB升级的测试工具。


调试说明：

* /dev/ttyUSB0连接了MCU的调试串口.
* MCU的2个USB接口都连接了本设备，dmesg可以看到本机的内核日志。
* ./tools/wlink/target/release/wlink 工具可以进行刷机或者MCU调试。
* ./tools/wlink/target/release/wlink halt可以暂停MCU。
* ./tools/wlink/target/release/wlink regs 可以dump mcu的寄存器。
* 接下来请自行开发和调试。
