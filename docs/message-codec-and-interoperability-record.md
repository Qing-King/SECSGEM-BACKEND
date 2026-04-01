# 支持消息集的编码/解码与联调记录

## 覆盖范围

当前代码已实现并在集成测试中验证以下消息：

- HSMS 控制消息：`Select.req/rsp`、`Deselect.req/rsp`、`Linktest.req/rsp`、`Separate.req`
- SECS-II 数据消息：`S1F1/S1F2`、`S1F13/S1F14`、`S2F13/S2F14`、`S2F15/S2F16`、`S2F41/S2F42`

核心实现入口：

- HSMS 编解码：[src/hsms/hsms_codec.cpp](/c:/Build/Demo/src/hsms/hsms_codec.cpp)
- SECS-II Item 编解码：[src/secs2/secs2_codec.cpp](/c:/Build/Demo/src/secs2/secs2_codec.cpp)
- 标准消息构造：[src/secs2/standard_messages.cpp](/c:/Build/Demo/src/secs2/standard_messages.cpp)
- 会话编排：[src/app/host_service.cpp](/c:/Build/Demo/src/app/host_service.cpp)
- 联调 mock 设备：[tests/support/mock_equipment.cpp](/c:/Build/Demo/tests/support/mock_equipment.cpp)

## 编解码说明

- HSMS 帧格式：`4-byte Length + 10-byte Header + Payload`
- HSMS Data Message 使用 `stream/function/w-bit/system-bytes`
- HSMS Control Message 使用 `s_type + control_status + system_bytes`
- SECS-II Item 支持：`L / A / B / U1 / U2 / U4 / I4 / F8`
- `List` 长度字段表示子项个数，标量类型长度字段表示 payload 字节数

## 联调记录

联调方式：

- 执行文件：[build/Debug/secsgem_tests.exe](/c:/Build/Demo/build/Debug/secsgem_tests.exe)
- 日志文件：[logs/test.log](/c:/Build/Demo/logs/test.log)
- 运行日期：`2026-03-31`
- 对端：本仓库内置 mock equipment

联调观察到的关键顺序如下：

1. TCP 连接建立后，Host 自动发送 `Select.req`，收到 `Select.rsp` 后进入 `SELECTED`
2. 手动 `Linktest.req/rsp` 成功
3. 业务消息顺序完成：`S1F1 -> S1F2`、`S1F13 -> S1F14`、`S2F13 -> S2F14`、`S2F15 -> S2F16`、`S2F41 -> S2F42`
4. `Deselect.req/rsp` 与再次 `Select.req/rsp` 成功
5. mock 设备主动断开后，Host 记录 `tcp disconnected`，按配置 `200 ms` 退避重连，并重新回到 `SELECTED`

联调日志摘录：

```text
2026-03-31 16:54:57 [INFO] tcp connected
2026-03-31 16:54:57 [INFO] tx control Control SELECT_REQ status=0 SB=0x1
2026-03-31 16:54:57 [INFO] rx control Control SELECT_RSP status=0 SB=0x1
2026-03-31 16:54:57 [INFO] tx S1F1 W SB=0x3
2026-03-31 16:54:57 [INFO] rx S1F2 SB=0x3 <L[2] <A "MOCK-EQP"> <A "1.0.0">>
2026-03-31 16:54:57 [INFO] tx S2F41 W SB=0x7 <L[2] <A "START"> <L[2] <L[2] <A "LOT"> <A "A001">> <L[2] <A "COUNT"> <U4 25>>>>
2026-03-31 16:54:57 [INFO] rx S2F42 SB=0x7 <L[2] <B 0x00> <L[0]>>
2026-03-31 16:54:57 [WARN] tcp disconnected
2026-03-31 16:54:57 [INFO] scheduled reconnect in 200 ms
2026-03-31 16:54:57 [INFO] attempting reconnect
2026-03-31 16:54:57 [INFO] tcp connected
```

## 结论

- 第一阶段消息集已具备对象模型、编码、解码、事务匹配与联调闭环
- `System Bytes` 在请求/响应之间按事务正确复用
- 自动重连在 mock 设备断链后可恢复到 `SELECTED`
