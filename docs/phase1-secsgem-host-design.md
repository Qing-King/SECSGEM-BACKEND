# SECS/GEM Host 后端项目第一阶段设计方案（C++17 + CMake + Windows）

## 0. 目标与范围

### 0.1 项目目标（第一阶段）
本阶段聚焦 **Host 后端核心能力**，不包含前端 UI：

1. 通过配置文件设置设备 IP、端口、超时参数。  
2. Host 主动连接 Equipment。  
3. 实现 HSMS 基础流程：TCP 连接、Select、Deselect、Linktest、Separate。  
4. 实现基础 SECS-II 消息封装与解析。  
5. 支持消息：S1F1/S1F2、S1F13/S1F14、S1F15/S1F16、S1F17/S1F18、S2F13/S2F14、S2F15/S2F16、S2F41/S2F42。  
6. 支持日志记录（应用主日志、HSMS 协议日志、TCP 原始帧日志）。  
7. 支持自动重连。  
8. 提供命令行 demo。  

### 0.2 边界说明
- 仅支持 **HSMS-SS（Single Session）**。
- 仅实现第一阶段列出的 Stream/Function，其他消息预留扩展点。
- 提供工程化结构、状态机和接口设计，优先可维护与可扩展。

---

## 1. 项目目录结构

建议结构如下：

```text
SECSGEM-BACKEND/
├─ CMakeLists.txt
├─ cmake/
│  └─ compiler_options.cmake
├─ configs/
│  ├─ host.yaml
│  └─ log.yaml
├─ docs/
│  ├─ phase1-secsgem-host-design.md
│  ├─ hsms-state-machine.md
│  └─ secs2-message-spec.md
├─ include/
│  └─ secsgem/
│     ├─ app/
│     │  ├─ host_service.hpp
│     │  └─ command_dispatcher.hpp
│     ├─ config/
│     │  ├─ config_model.hpp
│     │  └─ config_loader.hpp
│     ├─ hsms/
│     │  ├─ hsms_types.hpp
│     │  ├─ hsms_header.hpp
│     │  ├─ hsms_message.hpp
│     │  ├─ hsms_codec.hpp
│     │  ├─ hsms_connection.hpp
│     │  ├─ hsms_state_machine.hpp
│     │  └─ hsms_timer.hpp
│     ├─ secs2/
│     │  ├─ secs2_types.hpp
│     │  ├─ secs2_item.hpp
│     │  ├─ secs2_message.hpp
│     │  ├─ secs2_codec.hpp
│     │  └─ standard_messages.hpp
│     ├─ session/
│     │  ├─ transaction_manager.hpp
│     │  ├─ message_router.hpp
│     │  └─ reconnect_policy.hpp
│     ├─ infra/
│     │  ├─ logger.hpp
│     │  ├─ thread_pool.hpp
│     │  └─ error.hpp
│     └─ cli/
│        └─ demo_commands.hpp
├─ src/
│  ├─ app/
│  │  ├─ host_service.cpp
│  │  └─ command_dispatcher.cpp
│  ├─ config/
│  │  ├─ config_loader.cpp
│  │  └─ config_validator.cpp
│  ├─ hsms/
│  │  ├─ hsms_codec.cpp
│  │  ├─ hsms_connection.cpp
│  │  ├─ hsms_state_machine.cpp
│  │  └─ hsms_timer.cpp
│  ├─ secs2/
│  │  ├─ secs2_item.cpp
│  │  ├─ secs2_codec.cpp
│  │  └─ standard_messages.cpp
│  ├─ session/
│  │  ├─ transaction_manager.cpp
│  │  ├─ message_router.cpp
│  │  └─ reconnect_policy.cpp
│  ├─ infra/
│  │  ├─ logger.cpp
│  │  └─ thread_pool.cpp
│  └─ cli/
│     └─ main.cpp
├─ tests/
│  ├─ hsms/
│  ├─ secs2/
│  ├─ session/
│  └─ integration/
└─ scripts/
   ├─ run_demo.ps1
   └─ sample_send_commands.txt
```

目录原则：
- `hsms`：传输层与连接控制。
- `secs2`：SECS-II 数据模型与编解码。
- `session`：事务、路由、自动重连策略。
- `app`：对外业务服务编排。
- `cli`：命令行 demo 入口与交互。

---

## 2. 模块划分

## 2.1 Config 模块
**职责**：加载并校验配置。

建议配置项：
- `equipment.ip`
- `equipment.port`
- `timeouts.t3/t5/t6/t7/t8`
- `reconnect.enabled`
- `reconnect.initial_delay_ms`
- `reconnect.max_delay_ms`
- `reconnect.backoff_factor`
- `logging.level`
- `logging.file`
- `logging.console`
- `logging.protocol_console`

**输出**：统一 `ConfigModel`，供其他模块只读使用。

## 2.2 HSMS 模块
**职责**：
- TCP 建连与断连。
- HSMS 控制消息（Select/Deselect/Linktest/Separate）打包与处理。
- 会话状态维护、超时处理。

**边界**：
- 不关心具体 SECS-II 业务语义。
- 将 Data Message 透传给 Session 层。

## 2.3 SECS-II 模块
**职责**：
- SECS-II Item 抽象（List/Binary/ASCII/U1/U2/U4/I4/F8 等基础类型）。
- 消息头（SxFy、W-bit、SystemBytes）表示。
- 编解码（对象 <-> 二进制）。

**边界**：
- 不负责网络发送。

## 2.4 Session 模块
**职责**：
- 请求/响应事务管理（System Bytes 对应关系）。
- 路由到标准消息处理器（S1F1/S1F13/S1F15/S1F17/S2F13/S2F15/S2F41 等）。
- T3 请求超时处理。
- 自动重连策略协调。

## 2.5 Infra 模块
**职责**：
- 日志封装（第一阶段至少支持 console + file，滚动切分可作为后续扩展）。
- 错误码与异常模型。
- 线程与任务基础设施。

### 日志需求（第一阶段）

**目标**：
- 为运行维护、联调排障、协议回放提供可追踪日志。
- 将“业务事件”和“协议细节”分层记录，避免单一日志混杂难以定位。

**日志分类**：
- 主日志：记录 Host 生命周期、状态变化、异常、超时、重连、命令发送与响应摘要。
- HSMS 协议日志：记录控制消息与 Data Message 摘要，便于按 `SxFy`、`System Bytes`、方向追踪会话。
- TCP 原始帧日志：记录收发方向、总字节数和十六进制字节流，便于定位编解码或底层传输问题。

**文件输出规则**：
- `logging.file` 作为日志基准路径，例如 `logs/host.log`。
- 主日志输出到 `logging.file` 指定文件。
- HSMS 协议日志由主日志路径派生，例如 `logs/host.hsms.log`。
- TCP 原始帧日志由主日志路径派生，例如 `logs/host.tcp.log`。
- 若父目录不存在，系统应自动创建。

**主日志内容要求**：
- 启动、停止、配置生效、TCP 建连成功/失败、断开连接。
- HSMS 状态迁移，例如 `DISCONNECTED -> CONNECTING -> SELECTED`。
- 控制消息发送/接收摘要，例如 `tx control SELECT_REQ`、`rx control SELECT_RSP`。
- SECS-II 请求/响应摘要，例如 `tx S1F1`、`rx S1F2`、`tx S1F15`、`rx S1F16`、`tx S1F17`、`rx S1F18`、`tx S2F41`、`rx S2F42`。
- 超时与恢复事件，例如控制事务超时、T3 事务超时、自动重连调度与重连执行。
- 错误与异常，例如自动 Select 异常、发送失败、配置错误。

**HSMS 协议日志内容要求**：
- 每条日志必须标识方向：`TX` 或 `RX`。
- 控制消息需记录 `Control` 类型、控制功能、状态码、`System Bytes`、`payload_len`。
- Data Message 需记录 `Data` 类型、`SxFy`、`W-bit`、`System Bytes`、`payload_len`。
- 若已成功解析 SECS-II 消息，建议追加 `| SECS ...` 摘要，便于协议摘要与消息语义对照。

**TCP 原始帧日志内容要求**：
- 每条日志必须标识方向：`TX` 或 `RX`。
- 记录帧总长度 `len`。
- 记录完整十六进制字节序列 `bytes=...`，字节之间以空格分隔。
- 原始帧日志不要求解析语义，但需能与 HSMS 日志按时间和方向进行对照。

**格式与行为要求**：
- 每行日志带本地时间戳，格式建议为 `YYYY-MM-DD HH:MM:SS`。
- 主日志带级别标签，例如 `[INFO]`、`[WARN]`、`[ERROR]`。
- HSMS 与 TCP 日志带通道标签，例如 `[HSMS]`、`[TCP]`。
- 日志文件采用追加写入；每条写入后及时 flush，降低异常退出导致的丢失风险。
- 日志组件需线程安全，允许连接线程、定时器线程、主线程并发写入。

**配置要求**：
- `logging.level`：控制主日志级别，第一阶段支持 `trace/debug/info/warn/error`。
- `logging.file`：主日志文件路径，同时作为协议日志派生基准路径。
- `logging.console`：是否将主日志同步输出到控制台。
- `logging.protocol_console`：是否将 HSMS/TCP 协议日志同步输出到控制台。

**第一阶段暂不强制要求**：
- 日志滚动切分、归档压缩、保留天数控制。
- 远程日志上报、结构化 JSON 日志、可观测平台接入。
- 按模块单独配置不同日志级别。

## 2.6 CLI Demo 模块
**职责**：
- 启动 Host。
- 接收命令（如 `connect`, `select`, `s1f1`, `s2f41 START`, `disconnect`）。
- 打印消息与状态变化。

---

## 3. 关键类设计

## 3.1 配置与启动

### `ConfigModel`
- 字段：设备地址、端口、HSMS 超时、重连策略、日志策略。
- 特性：不可变（构造后只读）。

### `ConfigLoader`
- `load(path) -> ConfigModel`
- `validate(ConfigModel) -> ValidationResult`

### `HostService`
- 生命周期：`init()`, `start()`, `stop()`
- 聚合：`HsmsConnection`, `HsmsStateMachine`, `TransactionManager`, `MessageRouter`

## 3.2 HSMS 核心

### `HsmsConnection`
- 负责 socket connect/read/write/close。
- 提供回调：`on_connected`, `on_disconnected`, `on_packet_received`。

### `HsmsHeader`
- 字段：`session_id`, `stream`, `function`, `p_type`, `s_type`, `system_bytes`, `w_bit`。
- 方法：`is_control_message()`, `is_data_message()`。

### `HsmsMessage`
- 组合：`HsmsHeader + payload(bytes)`。

### `HsmsCodec`
- `encode(HsmsMessage) -> bytes`
- `decode(bytes) -> HsmsMessage`
- 负责 4-byte length + 10-byte header + payload。

### `HsmsStateMachine`
- 管理 HSMS 连接/选择状态。
- 处理事件：连接成功、连接断开、收到 SelectRsp、收到 LinktestReq 等。

### `HsmsTimer`
- 定时触发 T5/T6/T7/T8 相关超时事件。

## 3.3 SECS-II 核心

### `Secs2Item`（抽象基类）
- 子类：`ListItem`, `AsciiItem`, `BinaryItem`, `U1Item`, `U2Item`, `U4Item`, `I4Item`, `F8Item`。
- 接口：`format_code()`, `encoded_length()`, `encode()`。

### `Secs2Message`
- 字段：`stream`, `function`, `wbit`, `system_bytes`, `root_item`。

### `Secs2Codec`
- `encode(Secs2Message) -> bytes`
- `decode(bytes, header_ctx) -> Secs2Message`

### `StandardMessages`
- 静态构造器：`build_s1f1()`, `build_s1f13()`, `build_s2f41(cmd, params)` 等。
- 解析器：`parse_s1f2(...)`, `parse_s2f42(...)`。

## 3.4 会话与路由

### `TransactionManager`
- 分配 System Bytes（原子递增，循环）。
- `register_request(sb, context)`。
- `complete_response(sb, msg)`。
- 定期扫描超时请求（T3）。

### `MessageRouter`
- 输入：`Secs2Message`
- 根据 `SxFy` 分派到处理器。
- 支持 unsolicited 消息与响应消息分流。

### `ReconnectPolicy`
- 指数退避：`delay = min(max_delay, initial * factor^n)`。
- 支持抖动（可选，降低雪崩）。

### `CommandDispatcher`（CLI）
- 解析命令行输入。
- 转换为 HostService 调用。

---

## 4. HSMS 状态机设计

## 4.1 状态定义

建议状态：
- `DISCONNECTED`：未连接。
- `CONNECTING`：TCP 建连中。
- `CONNECTED_NOT_SELECTED`：TCP 已连，尚未 Select。
- `SELECTING`：已发 Select.req，等待 Select.rsp。
- `SELECTED`：会话可传输 Data Message。
- `DESELECTING`：已发 Deselect.req，等待 Deselect.rsp。
- `SEPARATING`：发送/收到 Separate，准备断开。
- `RECONNECT_WAIT`：等待下一次重连。

## 4.2 核心事件
- `EV_START`
- `EV_TCP_CONNECTED`
- `EV_TCP_CONNECT_FAIL`
- `EV_SELECT_REQ_SENT`
- `EV_SELECT_RSP_OK`
- `EV_SELECT_RSP_FAIL_OR_TIMEOUT`
- `EV_LINKTEST_TIMER`
- `EV_LINKTEST_RSP_TIMEOUT`
- `EV_DESELECT_REQ_SENT`
- `EV_DESELECT_RSP`
- `EV_SEPARATE_SENT_OR_RECV`
- `EV_TCP_DISCONNECTED`
- `EV_STOP`

## 4.3 关键状态迁移（摘要）
1. `DISCONNECTED --EV_START--> CONNECTING`  
2. `CONNECTING --EV_TCP_CONNECTED--> CONNECTED_NOT_SELECTED`  
3. `CONNECTED_NOT_SELECTED --(auto select)--> SELECTING`  
4. `SELECTING --EV_SELECT_RSP_OK--> SELECTED`  
5. `SELECTING --timeout/fail--> SEPARATING -> DISCONNECTED/RECONNECT_WAIT`  
6. `SELECTED --EV_LINKTEST_TIMER--> SELECTED`（发 Linktest.req 并等待 rsp）  
7. `SELECTED --EV_LINKTEST_RSP_TIMEOUT--> SEPARATING -> DISCONNECTED/RECONNECT_WAIT`  
8. `SELECTED --EV_DESELECT_REQ_SENT--> DESELECTING`  
9. `DESELECTING --EV_DESELECT_RSP--> CONNECTED_NOT_SELECTED`  
10. 任意状态收到/触发 `Separate`：`SEPARATING -> DISCONNECTED`。

## 4.4 超时参数建议（第一阶段）
- T3（事务响应）：45s
- T5（连接重试间隔下限）：10s
- T6（控制事务超时，如 Select/Deselect/Linktest）：5s
- T7（Not Selected 超时）：10s
- T8（网络字节间超时/通信超时）：5s

> 实际值需按设备厂商协议手册可配置化。

---

## 5. SECS-II 消息模型设计

## 5.1 通用模型

### Header 维度
- `stream`（S）
- `function`（F）
- `wbit`（是否期望回复）
- `system_bytes`（事务关联）

### Body 维度
- `root_item: Secs2Item`（可空，表示无 body）

## 5.2 Item 编码抽象
建议实现：
- `ItemFormat` 枚举：`L`, `A`, `B`, `U1`, `U2`, `U4`, `I4`, `F8`。
- `length_bytes_count` 自动选择 1/2/3 字节长度字段。
- List 递归编码/解码。

## 5.3 第一阶段支持消息定义（建议）

### S1F1 Are You There?（Host->Eqp）
- 请求：空 body，`W=1`

### S1F2 On Line Data（Eqp->Host）
- 响应：设备识别信息（厂商自定义结构，先按通用 item 透传并打印）

### S1F15 Request Off-Line（Host->Eqp）
- 请求：空 body，`W=1`
- 用途：Host 请求 Equipment 进入 Off-Line 状态

### S1F16 Off-Line Acknowledge（Eqp->Host）
- 响应：`OFLACK`

### S1F17 Request On-Line（Host->Eqp）
- 请求：空 body，`W=1`
- 用途：Host 请求 Equipment 进入 On-Line 状态

### S1F18 On-Line Acknowledge（Eqp->Host）
- 响应：`ONLACK`

### S1F13 Establish Communications Request
- 请求：可空或包含 `MDLN/SOFTREV`（按设备能力决定）

### S1F14 Establish Communications Acknowledge
- 响应：含通信建立确认码（COMMACK）

### S2F13 Equipment Constant Request（Host->Eqp）
- 请求：ECID 列表（可空表示全部，视设备实现）

### S2F14 Equipment Constant Data（Eqp->Host）
- 响应：EC 值列表

### S2F15 New Equipment Constant Send（Host->Eqp）
- 请求：`<L [n] <ECID> <ECV>>`

### S2F16 New Equipment Constant Acknowledge（Eqp->Host）
- 响应：`EAC` 或逐项结果

### S2F41 Host Command Send（Host->Eqp）
- 请求：`<L [2] <RCMD> <L [n] <L [2] <CPNAME> <CPVAL>>>>`

### S2F42 Host Command Acknowledge（Eqp->Host）
- 响应：`HCACK` + 可选参数级错误

## 5.4 System Bytes 策略
- Host 发起请求时分配唯一 System Bytes。
- 响应必须复用原 System Bytes。
- `TransactionManager` 以 `system_bytes` 为键完成关联与超时控制。

---

## 6. 第一阶段开发顺序

## Step 1：工程骨架与基础设施
- 初始化 CMake 工程、模块目录。
- 接入日志组件（主日志 + HSMS 协议日志 + TCP 原始帧日志）。
- 建立统一错误码与结果类型。

## Step 2：配置系统
- 定义 `ConfigModel`。
- 实现配置读取、默认值与校验。

## Step 3：HSMS 编解码 + TCP 基础
- 完成 HSMS Header/Message/Codec。
- 实现 socket 连接与收发线程。

## Step 4：HSMS 状态机 + 控制消息
- 实现 Select/Deselect/Linktest/Separate。
- 接入 T6/T7/T8 定时器与超时迁移。

## Step 5：SECS-II Item 与消息编解码
- 完成核心 Item 类型与递归编解码。
- 增加单元测试（边界长度、嵌套 list）。

## Step 6：事务管理与消息路由
- 完成 System Bytes 分配、请求挂起、响应匹配、T3 超时。
- 标准消息 handler 接入。

## Step 7：实现目标消息集
- 完成 S1F1/S1F2、S1F13/S1F14、S1F15/S1F16、S1F17/S1F18、S2F13/S2F14、S2F15/S2F16、S2F41/S2F42 的构造与解析。

## Step 8：自动重连
- 在断链、Select 超时、Linktest 失败后触发重连。
- 实现指数退避与最大间隔。

## Step 9：CLI Demo 与联调
- 命令行交互、状态展示、消息发送。
- 与模拟 Equipment 或真实设备进行联调。

---

## 7. 每一步验收标准

## Step 1 验收
- CMake 能在 Windows 下成功生成工程并编译通过。
- 主日志可按级别输出到控制台与文件。
- 以 `logging.file=logs/host.log` 为例，系统可自动生成 `host.log`、`host.hsms.log`、`host.tcp.log` 三类日志文件。

## Step 2 验收
- 错误配置（非法 IP、端口越界、超时为负）可被拦截并给出明确错误。
- 正确配置可加载并打印生效参数。

## Step 3 验收
- 可建立 TCP 连接并稳定收发字节流。
- HSMS 报文可正确打包/解包（含 length/header/payload）。

## Step 4 验收
- Select/Deselect/Linktest/Separate 全流程可跑通。
- 控制消息超时能触发正确状态迁移与日志。

## Step 5 验收
- SECS-II 基础类型与 List 嵌套编解码一致（encode->decode->equal）。
- 异常输入（非法 format/长度不一致）能返回可诊断错误。

## Step 6 验收
- 请求响应可按 System Bytes 正确匹配。
- 超时请求能被清理并回调超时事件。
- 事务超时与重连调度可在主日志中定位到明确记录。

## Step 7 验收
- 指定消息集可构造、发送、解析并打印关键字段。
- S2F41/S2F42 命令与应答码可正确映射。

## Step 8 验收
- 人工断网/断链后可自动重连并恢复到 `SELECTED`。
- 重连间隔符合配置（含上限与退避）。

## Step 9 验收
- CLI 支持核心命令并有帮助提示。
- 可完成端到端演示：`connect -> online -> s1f1 -> s2f41 -> offline -> deselect/disconnect`。

---

## 8. 配置文件草案（示例）

```yaml
equipment:
  ip: "192.168.0.10"
  port: 5000

timeouts:
  t3_ms: 45000
  t5_ms: 10000
  t6_ms: 5000
  t7_ms: 10000
  t8_ms: 5000

reconnect:
  enabled: true
  initial_delay_ms: 1000
  max_delay_ms: 30000
  backoff_factor: 2.0

logging:
  level: "info"
  file: "logs/host.log"
  console: true
  protocol_console: true
```

补充说明：
- 协议日志文件路径由 `logging.file` 自动派生，示例中会额外生成 `logs/host.hsms.log` 与 `logs/host.tcp.log`。

---

## 9. CLI Demo 命令建议

- `help`
- `load_config <path>`
- `connect`
- `disconnect`
- `select`
- `deselect`
- `linktest`
- `offline`
- `s1f15`
- `online`
- `s1f1`
- `s1f17`
- `s1f13`
- `s2f13 [ecid...]`
- `s2f15 <ecid> <value>`
- `s2f41 <rcmd> [k=v ...]`
- `status`
- `quit`

---

## 10. 风险与缓解

1. **设备方消息体定义差异**  
   - 缓解：消息体解析采用“通用 item + 设备 profile 适配层”。

2. **超时参数不匹配导致误断线**  
   - 缓解：所有超时可配置，并在日志中打印触发源。

3. **多线程并发导致事务映射问题**  
   - 缓解：TransactionManager 使用线程安全容器/锁 + 最小共享状态。

4. **重连风暴**  
   - 缓解：指数退避 + 抖动 + 最大重试间隔。

---

## 11. 第一阶段交付物清单

- 后端可执行程序（CLI demo）。
- 配置文件模板与说明。
- HSMS 状态机文档。
- 支持消息集的编码/解码与联调记录。
- 单元测试与基础集成测试报告。

---

## 12. 第二阶段预留扩展点（仅规划）

- 报警（S5Fx）、事件报告（S6Fx）。
- 设备模型抽象（多设备连接管理）。
- 脚本化测试与回放工具。
- Northbound API（REST/gRPC）与前端控制台。
