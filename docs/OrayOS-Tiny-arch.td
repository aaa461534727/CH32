graph TD
    %% ==========================================
    %% 样式定义 (Style Definitions)
    %% ==========================================
    classDef appLayer fill:#e3f2fd,stroke:#1565c0,stroke-width:2px,color:#0d47a1;
    classDef kernelLayer fill:#e8f5e9,stroke:#2e7d32,stroke-width:2px,color:#1b5e20;
    classDef portLayer fill:#fff3e0,stroke:#ef6c00,stroke-width:2px,color:#e65100;
    classDef driverLayer fill:#f3e5f5,stroke:#7b1fa2,stroke-width:2px,color:#4a148c;
    classDef hwLayer fill:#eceff1,stroke:#455a64,stroke-width:2px,color:#263238;

    %% ==========================================
    %% 1. 用户应用层 (User Application)
    %% ==========================================
    %% 修复点：在 [ ] 内的文本加上双引号
    subgraph User_Space ["用户应用层 (User Application)"]
        direction TB
        UserTask1[业务任务 A<br/>传感器采集]
        UserTask2[业务任务 B<br/>通讯与控制]
        UserConfig[配置文件<br/>FreeRTOSConfig.h]
    end

    %% ==========================================
    %% 2. OrayOS Tiny 系统层
    %% ==========================================
    subgraph OrayOS_System ["OrayOS Tiny System"]
        direction TB

        %% 2.1 FreeRTOS 标准内核
        subgraph Kernel_Core ["FreeRTOS Standard Kernel"]
            Scheduler[任务调度器<br/>Scheduler]
            IPC[进程间通信<br/>Queue/Mutex/Sem/Event]
            MemMgr[内存管理<br/>Heap_x.c]
            SoftTimer[软件定时器<br/>Software Timers]
        end

        %% 2.2 硬件适配层 (Porting Layer - 核心修改点)
        subgraph Porting_Layer ["CH32V Porting / 适配层"]
            ContextSwitch[上下文切换<br/>portASM.S]
            IntMgmt[中断管理接口<br/>Interrupt Handler]
            TickConfig[时钟源配置<br/>Systick / Mtime]
            LowPower[低功耗模式<br/>Tickless Idle]
        end

        %% 2.3 驱动层
        subgraph Drivers ["BSP / HAL Drivers"]
            PeriphDrv[外设驱动库<br/>GPIO/UART/SPI/I2C]
        end
    end

    %% ==========================================
    %% 3. 硬件层 (Hardware Layer)
    %% ==========================================
    subgraph Hardware ["RISC-V Hardware (CH32V Series)"]
        direction LR
        RV_Core[RISC-V Core<br/>QingKe V2/V3/V4]
        IntController[中断控制器<br/>PFIC / ECLIC]
        HW_Periph[片上外设<br/>Peripherals]
    end

    %% ==========================================
    %% 连接关系 (Relationships)
    %% ==========================================

    %% 用户层到内核层
    UserTask1 --> |API Call: xQueueSend| IPC
    UserTask2 --> |API Call: vTaskDelay| Scheduler
    UserConfig -.-> |Config Macros| Kernel_Core

    %% 内核层到适配层
    Scheduler --> |Trigger Switch| ContextSwitch
    SoftTimer --> |Check Time| TickConfig
    Scheduler --> |Idle Hook| LowPower

    %% 适配层到硬件层
    ContextSwitch --> |Save/Restore Regs| RV_Core
    IntMgmt --> |Ack/Mask| IntController
    TickConfig --> |Read Timer CSR| RV_Core
    LowPower --> |WFI Instruction| RV_Core

    %% 驱动交互
    UserTask1 --> |Read Data| PeriphDrv
    PeriphDrv --> |Reg Write| HW_Periph
    HW_Periph -.-> |ISR Signal| IntController

    %% ==========================================
    %% 应用样式 (Apply Styles)
    %% ==========================================
    class UserTask1,UserTask2,UserConfig appLayer;
    class Scheduler,IPC,MemMgr,SoftTimer kernelLayer;
    class ContextSwitch,IntMgmt,TickConfig,LowPower portLayer;
    class PeriphDrv driverLayer;
    class RV_Core,IntController,HW_Periph hwLayer;
