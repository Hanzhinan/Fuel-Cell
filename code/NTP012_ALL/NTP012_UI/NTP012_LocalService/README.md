# NTP012 Local Service

这是 NTP012 上位机的本地 Go 服务骨架，用来替代浏览器受限的本地能力：

- 双击 exe 后启动本地 HTTP 服务。
- 自动创建本地数据目录。
- 自动打开浏览器访问前端。
- 托管前端 `dist`。
- 接收前端写入的耗氢运行 CSV / JSON。

## 默认目录

启动后会自动创建：

```text
C:\Users\<用户名>\Documents\NTP012_mini\
  logs\
  hydrogen_runtime\
  diagnostic_packages\
  config\
```

耗氢运行 CSV / JSON 写入：

```text
Documents\NTP012_mini\hydrogen_runtime\
```

## 运行

本机需要先安装 Go。

```powershell
cd E:\NTP012_mini\code\NTP012_ALL\NTP012_LocalService
go run .
```

默认监听：

```text
http://127.0.0.1:18080
```

## 前端 dist

服务会自动查找这些目录：

- `..\NTP012_Frontend\dist`
- `NTP012_Frontend\dist`
- exe 同目录下的 `frontend`
- exe 同目录下的 `dist`

也可以手动指定：

```powershell
go run . -frontend E:\NTP012_mini\code\NTP012_ALL\NTP012_Frontend\dist
```

## UI 是否能单独运行

可以。

- Go 服务运行时：UI 会优先把耗氢运行 CSV / JSON 自动写入本地服务目录。
- Go 服务挂了或没启动：UI 仍可按原来的纯网页方式运行，Web Serial 直连仍可用；但自动写入 `Documents` 不可用。
- 如果需要保存耗氢 CSV / JSON，可以在日志页手动选择“耗氢目录”，走浏览器目录授权写入。

也就是说，本阶段 Go 服务是增强能力，不是 UI 的唯一入口。
