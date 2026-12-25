# 刻度 Kedu

[English](README.en.md) · [Windows 指南](docs/guide.zh-CN.md) · [Ubuntu 指南](linux/README.md) · [MIT](LICENSE)

Codex 桌面应用的会话导航浮条，支持 Windows 和 Ubuntu X11。找正在跑的任务，跳回很久以前的提问，或在同一项目里另开一条对话。

**[下载 Kedu.exe · Windows x64](https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe)**　[发布说明与校验值](https://github.com/ydflow/Kedu/releases/latest)

**[Ubuntu X11 安装与使用](linux/README.md)**　[下载最新源码](https://github.com/ydflow/Kedu/archive/refs/heads/main.zip)

![左侧是运行中的会话和项目入口，右侧是长对话的提问目录](docs/overview.png)

*图为 Windows 版，使用模拟会话。*

## 开始使用

- **Windows x64**　双击 `Kedu.exe`。
- **Ubuntu X11**　安装[桌面依赖](linux/README.md)后，在源码根目录运行 `./linux/kedu`。执行 `./linux/install.sh --with-codex` 可安装到当前用户并随 Codex 启动。

把 Codex 桌面窗口切到前台。右侧圆钮显示运行中的会话数，长对话下方还会出现三个阅读按钮。切到其他应用时浮条自动隐藏。

| 想做的事 | 操作 |
| --- | --- |
| 找到正在运行的会话 | 悬停圆钮，按项目名和标题选择。只有一个其他任务时，直接点圆钮就能切过去。 |
| 在同一项目新建会话 | **中键点圆钮**，或在列表中点 **＋ 项目名**。只打开空白输入框。 |
| 给独立对话指定项目 | 点「选择项目」，之后可右键点项目名更换。手动归属只保存在刻度中。 |
| 找回之前的提问 | 悬停三条线，从提问目录选择。按住上下拖动也可以快速定位。 |
| 去开头、看最新进展 | 点上、下箭头。 |
| 回到刚才 | 右键点圆钮回到上个会话，右键点三键浮条回到刚才的阅读位置。 |

没有运行任务时，圆钮变成叠框，仍可查看最近会话。可在系统托盘暂停或退出。Windows 版为免安装的未签名程序。两版默认都不设置自启动。

## 支持范围与隐私

- Windows 版在 Windows 11 x64 和客户端 `26.1218.6710.0` 上开发验证。Ubuntu 版在 Ubuntu 22.04 x86_64、GNOME X11 和客户端 `26.1212.41233` 上测试，暂不支持 Wayland。
- 通过 Windows UI Automation 或 Linux AT-SPI 读取可用的提问摘要和滚动位置，以只读方式查询本地 Codex 会话与项目元数据。程序本身不联网，不需要 API 密钥。
- 仅列出当前账号下能确认归属的本地桌面主会话。提问目录受客户端已加载内容限制，状态可能稍有延迟。客户端更新可能影响识别或跳转。
- 手动项目关联在 Windows 上保存在 `%LOCALAPPDATA%\Kedu\Projects`，在 Ubuntu 上默认保存在 `~/.local/share/kedu/projects`。

## 从源码构建 Windows 版

需要 Visual Studio 2022 的 C++ 桌面开发工具和 Windows SDK。在项目根目录打开 PowerShell。

```powershell
.\build.cmd
.\build.cmd test
.\build\Kedu.exe
```

测试使用合成数据。可选的 Electron 模拟窗口测试见[Windows 指南](docs/guide.zh-CN.md)。反馈问题时请附 Windows 和 Codex 版本，隐去真实会话标题、目录、账号和其他个人信息。

刻度是独立的第三方开源工具，与 OpenAI 没有隶属关系。
