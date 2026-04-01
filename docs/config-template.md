# 配置文件模板与说明

主配置文件为 [configs/host.yaml](/c:/Build/Demo/configs/host.yaml)。

## 字段说明

- `equipment.ip`：设备 IP 或主机名。
- `equipment.port`：设备监听端口。
- `timeouts.t3_ms`：数据事务超时。
- `timeouts.t5_ms`：重连等待下限。
- `timeouts.t6_ms`：控制事务超时。
- `timeouts.t7_ms`：Not Selected 等待超时。
- `timeouts.t8_ms`：字节间超时。
- `reconnect.enabled`：是否自动重连。
- `reconnect.initial_delay_ms`：首次重连等待。
- `reconnect.max_delay_ms`：最大重连等待。
- `reconnect.backoff_factor`：退避因子。
- `logging.level`：`trace/debug/info/warn/error`。
- `logging.file`：日志输出文件。
- `logging.console`：是否在控制台输出通用业务日志。
- `logging.protocol_console`：是否在控制台输出 HSMS/TCP 协议层日志。
- `secsgem.device_id`：HSMS Data Message 使用的设备 ID / Session ID。

## 使用方式

```powershell
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\secsgem_cli.exe --config configs\host.yaml
```

## 说明

- 当前解析器支持本项目模板使用到的 YAML 子集：二级层级、标量值、引号字符串、布尔值和数字。
- 如果日志目录不存在，程序会在启动时自动创建。
- 在 Windows + Visual Studio 生成器下，可执行文件默认输出到 `build\Debug\` 这样的配置目录中。
- 当主日志文件为 `logs/host.log` 时，协议日志会额外写入 `logs/host.hsms.log` 和 `logs/host.tcp.log`。
- `HSMS` 日志会记录 `TX/RX` 方向、协议头和 `SxFy` 解析内容；`TCP` 日志会记录原始帧长度和十六进制字节流。
