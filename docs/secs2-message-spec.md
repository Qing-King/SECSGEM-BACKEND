# 第一阶段支持消息集

## S1F1 / S1F2

- `S1F1 W`：Host 发送空消息体，用于 `Are You There?`
- `S1F2`：Equipment 返回通用 `Secs2Item`，当前 demo 采用 `<L [2] <A MDLN> <A SOFTREV>>`

## S1F13 / S1F14

- `S1F13 W`：支持空消息体，或 `<L [2] <A MDLN> <A SOFTREV>>`
- `S1F14`：返回通信建立确认码，demo 采用 `<B 0x00>`

## S2F13 / S2F14

- `S2F13 W`：`<L [n] <U4 ECID> ...>`
- `S2F14`：返回设备常量数据，demo 采用 `<L [n] <L [2] <U4 ECID> <A VALUE>>>`

## S2F15 / S2F16

- `S2F15 W`：`<L [n] <L [2] <U4 ECID> <A ECV>>>`
- `S2F16`：返回设置结果，demo 采用 `<B 0x00>`

## S2F41 / S2F42

- `S2F41 W`：`<L [2] <A RCMD> <L [n] <L [2] <A CPNAME> <A CPVAL>>>>`
- `S2F42`：返回 `<L [2] <B HCACK> <L [0]>>`

## 编码规则

- HSMS 数据报文负载为 SECS-II Item 编码结果；无 body 的消息负载为空。
- Item 头字节低 2 bit 表示长度字段字节数减 1。
- `L` 的长度表示子项个数；其他基础类型的长度表示后续 payload 字节数。
