
计划给本项目增加USB FS/HS的USB协议栈支持，需求如下：
* 参考./reference-project/CherryUSB移植USB协议栈，代码放在./src/drivers/usb目录下.
* 参考./reference-project/CH32V307EVT/EVT/EXAM/USB/USBHS/HOST_Udisk/，这是wch原厂的代码，确认能正常工作的。
* ./docs/CH32V307-USB-Regs.md文档是USB寄存器说明.
* 支持CH32V30X系列MCU的HS控制器
* 支持USB Device和Host模式
* 支持通过Kconfig选择默认USB工作模式和开关相关功能等
* 默认CherryUSB已经启用FreeRTOS支持

调试说明：
* 参考./reference-project/CH32V307EVT/EVT/EXAM/USB/USBHS/HOST_Udisk/，这是wch原厂的USB HOST代码，确认能正常工作的。
* /dev/ttyUSB0连接了MCU的调试串口，shell登录需要先按回车键。
* MCU的USB-HS接口连接了一个ft232的usb串口。
* ./tools/wlink/target/release/wlink 工具可以进行刷机或者MCU调试。
* ./tools/wlink/target/release/wlink halt可以暂停MCU。
* ./tools/wlink/target/release/wlink regs 可以dump mcu的寄存器。
* wlink 在高速模式下容易丢数据，默认要设置速率为中速--speed medium
* 执行make flash可以写入新固件，在编译之前需要执行make clean
* 注意检查Kconfig设置和.config配置
* 接下来请自行开发和调试直到USB Host模式正常工作。
