
计划给本项目增加USB FS/HS的USB协议栈支持，需求如下：
* 参考./reference-project/CherryUSB移植USB协议栈，代码放在./src/drivers/usb目录下
* 支持CH32V30X系列MCU的的USB FS/HS控制器
* 支持USB Device和Host模式
* 支持通过Kconfig选择默认USB工作模式和开关相关功能等
* 默认CherryUSB启用FreeRTOS支持

调试说明：
* /dev/ttyUSB0连接了MCU的调试串口.
* MCU的2个USB接口都连接了本设备，dmesg可以看到本机的内核日志。
* ./tools/wlink/target/release/wlink 工具可以进行刷机或者MCU调试。
* ./tools/wlink/target/release/wlink halt可以暂停MCU。
* ./tools/wlink/target/release/wlink regs 可以dump mcu的寄存器。
* 执行make flash可以写入新固件
* 接下来请自行开发和调试。
