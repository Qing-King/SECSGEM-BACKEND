# Browser GUI Dashboard

新的浏览器界面入口是 `secsgem_web_gui`，它会复用现有 `HostService` 核心，在本地起一个 HTTP 服务，并默认自动打开浏览器。

## 启动

```powershell
cmake -S . -B build
cmake --build build --target secsgem_web_gui --config Debug
.\build\Debug\secsgem_web_gui.exe --config configs/host.yaml
```

也可以直接用脚本：

```powershell
.\scripts\run_web_gui.ps1
```

常用参数：

```powershell
.\build\Debug\secsgem_web_gui.exe --config configs/host.yaml --http-port 8080
.\build\Debug\secsgem_web_gui.exe --config configs/host.yaml --http-port 8088 --no-browser
```

## 功能

- Session controls: `connect` / `disconnect` / `select` / `deselect` / `linktest`
- Quick messages: `S1F1`, `S1F15`, `S1F17`
- Message forms: `S1F13`, `S2F13`, `S2F15`, `S2F41`
- Config reload: 浏览器里直接切换配置文件
- Live logs: App / HSMS / TCP 三路日志轮询查看

## 说明

- 这个 GUI 不替换现有 `secsgem_cli`，两者共存。
- 浏览器 UI 只负责控制和展示，协议逻辑仍然走现有 `secsgem_core` / `HostService`。
- 进程启动后按 `Ctrl+C` 可停止本地 dashboard。
