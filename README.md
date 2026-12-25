<h1 align="center">
  <img src="linux/kedu.svg" width="30" height="30" alt="">
  刻度 Kedu
</h1>

<p align="center">
  <strong>Codex 桌面版的会话导航浮条</strong><br>
  切换运行中的任务，在同一项目开新对话，按提问跳回原文。
</p>

<p align="center">
  <a href="https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe"><strong>下载 Windows x64 版</strong></a>
  · <a href="https://github.com/ydflow/Kedu/archive/refs/heads/main.zip"><strong>下载 Ubuntu X11 源码</strong></a>
  · <a href="README.en.md">English</a>
  · <a href="LICENSE">MIT</a>
</p>

![左侧的会话列表显示运行时长和项目入口，右侧的提问目录高亮当前阅读位置](docs/overview.png)

*左图是会话列表，右图是提问目录。图为 Windows 版，使用模拟会话。*

## 快速开始

### Windows x64

下载 [Kedu.exe](https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe)，双击运行，再切回 Codex。程序免安装，尚未签名。更新前请先从系统托盘退出旧版。

[发布说明与 SHA-256 校验值](https://github.com/ydflow/Kedu/releases/latest) · [Windows 使用指南](docs/guide.zh-CN.md)

### Ubuntu X11

需要 X11 桌面，系统自带的 Python 版本须为 3.10 或更高。运行 `echo "$XDG_SESSION_TYPE"` 应显示 `x11`。暂不支持 Wayland。

[下载源码](https://github.com/ydflow/Kedu/archive/refs/heads/main.zip)并解压，在 `Kedu-main` 目录打开终端，安装依赖。

```sh
sudo apt install python3-gi python3-gi-cairo python3-dbus gir1.2-gtk-3.0 \
  gir1.2-wnck-3.0 gir1.2-atspi-2.0 gir1.2-ayatanaappindicator3-0.1
```

- **直接试用**　运行 `./linux/kedu`，然后切回 Codex。
- **随 Codex 启动**　运行 `./linux/install.sh --with-codex`，为当前用户安装并启用自启动。

[Ubuntu 使用指南与常见问题](linux/README.md)

## 会话圆钮

把鼠标停在 Codex 右侧的圆钮上，就能看到会话标题、项目名和运行时长。点标题进入会话，点标题下方的「＋ 项目名」在该项目开新对话。

| 想做什么 | 怎么操作 |
| --- | --- |
| 在两个任务间来回切换 | 当前会话之外只有一个任务在跑时，**单击数字**就能切过去。如果两个任务都在跑，再点一次就能切回来。 |
| 回到上一个会话 | **右键点圆钮**。没有上一个可用会话时会展开列表。 |
| 在当前项目开新对话 | **中键点圆钮**，直接打开空白输入框。当前会话没有项目时，先选项目。 |
| 给独立对话指定项目 | 点「选择项目」。右键点已选的项目名可以更换或恢复自动归属。 |

圆钮上的数字是运行中的会话总数，当前会话在运行时也算一个。没有任务在跑时，点击叠框仍能查看最近会话。蓝点表示近期结束的任务有未读结果。

## 阅读浮条

想核对最初的要求时，把鼠标**停在三条线上**，从提问目录里点选当时的问题。看完后，**右键点浮条**就能回到刚才读到的位置。

| 操作 | 效果 |
| --- | --- |
| 点上箭头或下箭头 | 跳到对话开头或最新消息 |
| 鼠标移到浮条上，滚动滚轮 | 跳到上一个或下一个提问 |
| 按住三条线上下拖动 | 按比例浏览整段对话，松手停在当前位置 |

阅读浮条只在可滚动的对话中出现。刻度不抢键盘焦点，切到其他应用时自动隐藏。你可以在系统托盘中暂停或退出刻度。

## 本地数据与兼容性

- **刻度本身不联网，无需 API 密钥。** 它以只读方式查询 Codex 本地会话和项目元数据，不读取登录凭证、剪贴板或会话正文日志。
- 会话列表只显示能确认属于当前账号的本地桌面主会话。任务状态可能略有延迟。
- 新建会话时，刻度只传递项目目录，不复制原对话，也不会自动发送消息。手动选择的项目仅保存在刻度里，不改变 Codex 侧栏。
- 提问目录通过 Windows UI Automation 或 Linux AT-SPI 获取提问摘要和滚动位置。尚未加载的消息可能不在目录里。客户端更新可能影响识别和跳转。

<details>
<summary>测试环境、源码构建与问题反馈</summary>

| 平台 | 测试环境 | Codex 桌面版 |
| --- | --- | --- |
| Windows | Windows 11 x64 | `26.1218.6710.0` |
| Ubuntu | Ubuntu 22.04.5 x86_64 · GNOME X11 | `26.1212.41233` |

Windows 需要 Visual Studio 2022 的 C++ 桌面开发工具和 Windows SDK。在仓库根目录打开 PowerShell。

```powershell
.\build.cmd
.\build.cmd test
.\build\Kedu.exe
```

Ubuntu 版可直接运行 Python 源码。在仓库根目录运行单元测试。

```sh
cd linux
/usr/bin/python3 -B -m unittest discover -s tests -v
```

两版均可用模拟会话测试。详见 [Windows 测试说明](docs/guide.zh-CN.md#本地验证) 和 [Ubuntu 测试说明](linux/README.md#开发验证)。

[反馈问题](https://github.com/ydflow/Kedu/issues/new)时，请附系统版本、Codex 版本和复现步骤。截图和日志请隐去会话标题、目录和账号信息。

</details>

刻度是独立的第三方开源工具，与 OpenAI 没有隶属关系。采用 [MIT 许可](LICENSE)。
