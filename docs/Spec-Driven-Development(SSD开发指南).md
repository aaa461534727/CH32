# Google Antigravity 的 Spec-Driven Development (SDD) 开发指南

## 文档修订历史

| 版本 | 日期 | 修改作者 | 描述 |
| :--- | :--- | :--- | :--- |
| v1.0 | 2026-02-24 | lintel | 初始创建。添加 SDD 理念、使用流程、`antigravity.config.json` 配合范例以及实施方案样例。 |

---

## 1. 什么是规范驱动开发 (Spec-Driven Development, SDD)?

规范驱动开发（SDD）是一种软件工程方法论。在这种方法中，开发的核心是首先定义清晰、机器可读和人类可读的“规范（Specification）”或“设计文档”，然后由 AI 智能体（如 Google Antigravity）根据这些规范来生成代码、测试和文档。

传统开发模式下，开发者直接编写代码；而在 SDD 模式下，开发者转变为“架构师”和“产品经理”的角色，专注于“要实现什么功能（What）”和“系统的设计结构（How）”，具体的代码实现（Implementation）交给 Antigravity 来完成。

## 2. SDD 与 Google Antigravity 的结合

Google Antigravity 是一个强大的智能编程助手（Agentic Coding Assistant）。它的核心优势在于能够理解复杂的上下文、进行工程规划，并在现有代码库中自主实施大范围的修改。

使用 Antigravity 进行 SDD 开发，可以将开发效率提升到一个新的维度。你只需要撰写一份出色的 Markdown 规范，Antigravity 就能自动完成：
- 解析你的需求和目标
- 生成详细的实施计划（Implementation Plan）
- 编写或修改源代码和测试用例
- 验证代码并提供演练汇报（Walkthrough）

## 3. SDD 的标准工作流

### 第 1 步：构思与需求整理 (The Idea)
在开始之前，明确你要解决的问题或添加的功能。不要急于打开代码文件，而是打开一个空白的 Markdown 文档。

### 第 2 步：编写规范文档 (Write the Spec)
规范文档通常是一个 `.md` 文件。一个好的 SDD 规范应当包含以下部分：
*   **目标与背景 (Objective & Context)**：说明这个功能的目的是什么。
*   **架构设计 (Architecture)**：涉及的核心模块、数据结构、接口协议。
*   **具体需求 (Requirements)**：
    *   **核心功能**：必须实现的功能点。
    *   **边界条件与异常处理**：错误情况如何处理。
*   **验收标准 (Acceptance Criteria)**：如何证明这个功能做完了、做对了。

### 第 3 步：把任务交给 Antigravity
在你的编辑器或终端中，通过提示词唤起 Antigravity，并附上你写好的规范文档。例如：
> "请阅读 `doc/features/my-new-feature-spec.md` 规范，并按照其中的要求在项目中实现该功能。请先生成 `implementation_plan.md` 供我 Review。"

### 第 4 步：评审实施计划 (Review the Plan)
Antigravity 会进入 **PLANNING (规划)** 模式，输出它的实现计划（Artifact: `implementation_plan.md`）。
作为开发者，你需要仔细审查这份计划：
- 它理解对了吗？
- 它打算修改的文件和设计的类合理吗？
如果不对，直接指出修改意见；如果没问题，批准它继续。

### 第 5 步：AI 自动执行与验证 (Execution & Verification)
Antigravity 会进入 **EXECUTION (执行)** 模式，自动书写代码。然后进入 **VERIFICATION (验证)** 模式运行测试。最终它可能会生成一个 `walkthrough.md` 告诉你所有的修改细节和验证结果。

### 第 6 步：人工代码审查与合并 (Human Review)
检查生成的代码质量，运行你自己的测试，然后提交 (Commit)。

## 4. 编写高质量 Spec 的技巧

跟 AI 合作，输入质量决定输出质量 (Garbage in, garbage out)。

*   **适度具体**：不要写伪代码让 AI 照抄（失去 AI 工具的意义），但也别太抽象（例如只写“做一个登录功能”）。写清楚输入输出格式、依赖的数据库表、API 路径规范。
*   **提供上下文**：如果新功能依赖于某个已有文件，在规范中明确提出来（如：“参考 `src/utils/auth.h` 中的接口”）。
*   **分解复杂任务**：如果任务庞大，将一个大 Spec 拆分成 3 个子卡片或阶段，让 Antigravity 帮你一步步做，这比让它一口气写 2000 行代码成功率高得多。
*   **定义明确的“不做什么 (Non-Goals)”**：防止 AI 发散思维，修改不相关的文件。

## 5. 常见问题 (FAQ)

**Q: 如果 Antigravity 代码写错了怎么办？**
A: 提供具体的错误日志、报错信息，或者指出逻辑缺陷。告诉它：“在某某文件中处理的边界条件不对，请参考规范中的 X 章节进行修正。”

**Q: SDD 是否意味着我不需要看代码了？**
A: 绝对不是。你需要拥有能评估代码好坏、识别安全漏洞和架构问题的能力。你减少了“打字”的时间，增加了“Code Review”的时间。

## 6. Antigravity SDD 真实案例参考

**场景**：给 OrayOS-Tiny 增加一个基于 LwIP 的简单 NTP 客户端。

**👎 反面模式 (非 SDD，传统 Prompt)**
> "用 LwIP 写一个 NTP 客户端。"
*(结果：AI 可能会乱查网上的代码片段，没有考虑项目的现有目录结构，命名不符合项目规范，也没有处理超时等边界情况。)*

**👍 正面模式 (SDD 规范示例片段)**
```markdown
# 规范：OrayOS-Tiny NTP 客户端

## 目标
实现一个后台任务，在网络连接成功后定期向 NTP 服务器请求时间，并更新系统的 RTC。

## 架构
- 文件位置：`src/net/ntp_client.c` 和 `src/net/ntp_client.h`
- 依赖：LwIP 的 UDP 模块（`lwip/udp.h`）和 OS RTC 接口（`src/drivers/rtc.h`）。

## 具体需求
1. **初始化**：创建一个名为 `ntp_task` 的 FreeRTOS 任务，优先级设为 `osPriorityNormal`。
2. **服务器地址**：默认使用 `pool.ntp.org`，使用 LwIP DNS 解析获取 IP。
3. **轮询机制**：启动时立刻请求一次，之后每隔 1 小时请求一次。
4. **异常处理**：
   - 如果 DNS 解析失败，重试 3 次后进入 1 小时休眠。
   - 如果发送请求后 5 秒内未收到回复，记录日志 `Log_Warning("NTP timeout")` 并重试。
```
*(结果：Antigravity 会根据这个详细的设计，精确创建相应的源文件和头文件，使用正确的日志规范和系统依赖，并严格按照你的意图实现异常处理和重试机制，一次性生成高质量的可运行代码。)*

## 7. 结合 `antigravity.config.json` 开发的威力

在项目根目录下的 `antigravity.config.json` 定义了大量的工程上下文和约束，这使得你在编写 SDD 规范时，可以**极大地省略环境相关的细节**，只需关注业务逻辑本身。

由于配置文件中已经声明了：
- **微控制器型号**：`WCH-CH32V317(V30X Series)`
- **代码规范**：`Linux_Kernel` 风格、`snake_case`、含版权头。
- **构建方式**：`make firmware`。

在你的 Markdown 规范中，**无需重复描述上述内容**。例如，你只需要在 Spec 中写：

> *"创建一个串口接收驱动模块 `uart_driver.c`。"*

Antigravity 在阅读 Spec 并在执行前会自动结合 `antigravity.config.json` 环境进行补全：
1. 它知道你用的是 `CH32V317`，于是它会自动引入 `<ch32v30x.h>` 等相应的官方库头文件，而不是去写 STM32 或者 Linux 驱动代码。
2. 它会主动使用四空格的 Linux Kernel 缩进风格，并使用下划线命名 (`uart_init` 而不是 `UartInit`)。
3. 输出文件的顶部自动带上 `/* (c) 2026 OrayOS-Tiny. All rights reserved. */` 的版权信息。
4. 代码写完后它会自动执行你配置项中的 `make firmware` 进行编译验证，不需要你额外嘱咐。

**总结**：`antigravity.config.json` 是这个项目的“宪法”，而 SDD Specification (`.md`) 是每次开发的“施工图纸”。两者配合使用，是这套智能体编码辅助流程成功运作的核心秘诀。

## 8. 进阶：配置约束与复杂任务拆解示例

当面对复杂的工程需求时，强有力的全局约束 (`antigravity.config.json`) 和化繁为简的**任务拆解 (Task Breakdown)** 是让 AI 稳定输出的关键。

### 示例 1: `antigravity.config.json` 的关键配置
为了让 Antigravity 彻底理解项目，我们需要在配置文件中提供**上帝视角**，告知底层架构和操作习惯：

```json
{
  "hardware_context": {
    "mcu_family": "WCH-CH32V317(V30X Series)",
    "peripherals_mapping": {
      "UART1": "Debug_Console",
      "USB_HS": "4G_LTE_Module"
    }
  },
  "build_settings": {
    "build_system": "Makefile",
    "build_firmware": "make firmware"
  },
  "coding_standard": {
    "style_guide": "Linux_Kernel",
    "mandatory_header": "/* (c) 2026 OrayOS-Tiny. All rights reserved. */"
  }
}
```
*（配置好后，你在写 Spec 时再也不用强调“记得带上版权头”或“请使用 CH32V317 的库”这些啰嗦的话了，它成了隐式知识。）*

### 示例 2: 复杂任务降维与拆解
假设我们要实现一个“4G模块 AT 指令交互系统”。如果用一个 Prompt 让 AI 去写整个系统，非常容易失败（AI 会忘记头文件、弄错依赖或者设计出难以测试的代码）。

正确的做法是将其拆解为多个递进的独立任务（规范文件），我们可以在主 `Task.md` 中进行规划，分阶段交给 Antigravity：

*   **[第一阶段] 串口底层驱动交互 (`specs/uart-dma-spec.md`)**
    *   **目标**：基于 DMA 实现定长/不定长的串口接收和发送模块，暴露 `uart_send()` 和相应的接收回调。
*   **[第二阶段] AT 指令解析器 (`specs/at-parser-spec.md`)**
    *   **目标**：创建一个独立于硬件的纯逻辑解析器，接收字符串队列，能提取 `+OK` 或 `+ERROR` 状态，并且**不包含**任何底层外设依赖，以保证可测试性。
*   **[第三阶段] 业务层集成进程 (`specs/4g-business-spec.md`)**
    *   **目标**：利用第一阶段的通讯能力和第二阶段的解析能力，创建一个 FreeRTOS 后台守护进程，完成 4G 模组的网络注册与定时心跳维持。

**实际工作流**：
你写完这三个 Markdown 规范后，依次将它们交给 Antigravity：
1. "请查阅 `specs/uart-dma-spec.md`，执行驱动层开发并运行编译检查。" *(等待 AI 完成，并 Code Review)*
2. "现在的底层驱动已经就绪，请查阅 `specs/at-parser-spec.md`，完成逻辑层开发并在模拟器中验证。" *(Review 没问题后继续)*
3. "最后，请根据 `specs/4g-business-spec.md` 完成顶层业务组装。"

通过这种**模块化、增量式**的 SDD 工作流，你可以带领 AI 平稳地完成数万行代码的大型复杂系统。

## 9. 揭秘：AI 生成的实施计划 (Implementation Plan) 长什么样？

在标准工作流的 **第 4 步 (Review the Plan)** 中，Antigravity 不会立刻写代码，而是先输出一份 `implementation_plan.md` 供你审查。这相当于它向你提交的技术方案设计图。

一份优秀的实施计划通常长这样：

```markdown
# 实施计划：OrayOS-Tiny NTP 客户端

## 1. 目标描述
根据您提供的规范，本项目旨在为 OrayOS-Tiny 增加一个基于 LwIP 的独立 NTP 客户端。该客户端以 FreeRTOS 任务形式运行，支持 DNS 解析，处理超时重传，并将获取到的时间同步至操作系统的 RTC 模块。

## 2. 需用户确认的事项 (User Review Required)
> [!WARNING]
> 本功能依赖于 `pool.ntp.org` 解析。如果目标运行环境处于纯内网，将导致解析失败循环挂起。请确认是否需要在 `antigravity.config.json` 或 `lwipopts.h` 中提供一个备用的局域网 NTP IP 地址？

## 3. 提议的变更列表 (Proposed Changes)

### 核心网络代码
新增加 NTP 客户端的业务逻辑实现。

#### [NEW] [ntp_client.h](file:///home/lintel/OrayOS-Tiny/src/net/ntp_client.h)
- 声明 `ntp_init()` 函数接口。
- 定义必要的 NTP 数据包结构体和常量宏（如 5 秒超时时间等）。

#### [NEW] [ntp_client.c](file:///home/lintel/OrayOS-Tiny/src/net/ntp_client.c)
- 包含 `<lwip/udp.h>`、`<lwip/dns.h>`、`<src/drivers/rtc.h>` 等。
- 实现 `ntp_task` FreeRTOS 任务。
- 封装 DNS 解析回调、UDP 发送和接收回调逻辑。
- 加入规定的超时重试机制（3 次失败休眠 1 小时）和日志打印。

### 系统集成与任务注册
将新建的 NTP 任务融入系统启动流程。

#### [MODIFY] [main.c](file:///home/lintel/OrayOS-Tiny/src/main/main.c)
```diff
  #include "lwip_init.h"
+ #include "src/net/ntp_client.h"
  
  int main(void) {
      ...
      SystemCoreClockUpdate();
      freertos_init();
      lwip_init();
+     ntp_init(); // 初始化并注册 ntp_task
      osKernelStart();
  }
```

## 4. 验证计划 (Verification Plan)
代码实现后，我将执行以下验证步骤：
1. **编译检查**：在终端运行 `make firmware` 确保没有任何未解决的符号引用和语法错误。
2. **链路测试 (需用户配合)**：由于这是网络功能，需要将固件刷入目标板 (CH32V317)，连接外网，运行 `dmesg -w` 观察串口打印。
3. **预期结果**：能看到类似 `[INFO]: NTP time synced: 2026-02-24 12:00:00` 的输出，且 RTC 寄存器数值发生改变。
```

### 为什么这一步至关重要？
看到这份计划，作为开发者的你就拥有了**绝对的把控力**：
*   如果它修改的文件不对，你可以立刻纠正（"别放 `main.c` 里，统一放在 `network_daemon.c` 中启动"）。
*   如果它提出了局域网备用 IP 的漏洞，你可以在这时候决定补充逻辑。
*   只有当你确认这份设计图是完美无瑕的，再让它去生成代码，从而避免了“写了几千行垃圾代码又要全盘推翻重写”的惨剧。

---
开始你的第一次 Spec-Driven 开发吧！把枯燥的搬砖工作交给 Antigravity，把创造力的工作留给自己。
