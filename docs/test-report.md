# 单元测试与基础集成测试报告

## 执行环境

- 日期：`2026-03-31`
- 平台：Windows
- 构建方式：CMake + Visual Studio generator

## 执行命令

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
build\Debug\secsgem_tests.exe
```

## 测试项

1. `config_loader`
   - 验证配置模板可被正确加载
2. `hsms_codec_roundtrip`
   - 验证 HSMS 帧 `encode -> decode` 一致性
3. `secs2_codec_roundtrip`
   - 验证嵌套 `List` 与混合类型 Item 的 `encode -> decode` 一致性
4. `transaction_timeout`
   - 验证 T3 超时清理与 future 异常回传
5. `integration_host_mock_equipment`
   - 验证 Host 与 mock equipment 的 Select、Linktest、消息集往返、Deselect、断链重连

## 结果

- `ctest`：`100% tests passed, 0 tests failed out of 1`
- 自定义测试明细：`5 tests passed`

命令输出摘录：

```text
[PASS] config_loader
[PASS] hsms_codec_roundtrip
[PASS] secs2_codec_roundtrip
[PASS] transaction_timeout
[PASS] integration_host_mock_equipment
5 tests passed
```

## 备注

- 集成测试使用本仓库内置 mock equipment，不依赖外部设备
- 自动重连验证采用 `initial_delay_ms = 200` 的测试配置
- 联调细节见 [docs/message-codec-and-interoperability-record.md](/c:/Build/Demo/docs/message-codec-and-interoperability-record.md)

## 可选测速

可选的 `S2F15` 命令测速模式已集成到测试程序中，可直接执行：

```powershell
build\Debug\secsgem_tests.exe --benchmark-s2f15 --iterations 500 --warmup 50 --ecid 1 --value 123
```

或使用脚本：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\benchmark_s2f15.ps1 -Iterations 500 -Warmup 50 -Ecid 1 -Value 123
```
