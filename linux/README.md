# 刻度 · Ubuntu X11 版

刻度在 Codex 桌面窗口右侧显示会话圆钮和阅读浮条。它使用 GTK 3 绘制独立窗口，切到其他应用时隐藏，不接管键盘焦点。已在 Ubuntu 22.04.5 x86_64、GNOME X11 和客户端 `26.1212.41233` 上测试。需要系统 Python 3.10 或更新版本。

## 运行

先用 `echo "$XDG_SESSION_TYPE"` 确认当前桌面是 `x11`。Wayland 暂不支持，需要在登录界面选择 **Ubuntu on Xorg**。安装依赖后，在解压或克隆的仓库根目录启动。

```sh
sudo apt install python3-gi python3-gi-cairo python3-dbus gir1.2-gtk-3.0 \
  gir1.2-wnck-3.0 gir1.2-atspi-2.0 gir1.2-ayatanaappindicator3-0.1
./linux/kedu
```

切回 Codex 查看浮条。重复启动会恢复显示，只保留一个实例。最后一个依赖用于系统托盘，没有托盘时仍可用命令行控制。无需安装 pip 包或修改客户端。

## 安装到当前用户

从仓库根目录选择一种方式执行，无需 sudo。

| 目的 | 命令 |
| --- | --- |
| 安装命令和应用菜单入口 | `./linux/install.sh` |
| 安装并随 Codex 桌面应用启动 | `./linux/install.sh --with-codex` |
| 取消随 Codex 启动 | `systemctl --user disable --now kedu.path` |
| 暂停、恢复或退出 | `~/.local/bin/kedu --pause`、`--resume`、`--quit` |

安装文件位于 `~/.local/share/kedu`，可在应用菜单搜索「刻度」。更新代码后重新运行安装脚本，退出旧实例再启动。已启用联动时也可用 `systemctl --user restart kedu.service`。

可选的 `kedu.path` 由当前用户的 systemd 管理，监听默认配置目录中的 `~/.config/Codex/SingletonSocket`。该文件发生变化且对应的本地套接字存在时启动刻度。安装时如果 Codex 已运行，刻度会立即启动。切走或关闭 Codex 后，刻度在后台隐藏。手动退出后，下次完整启动 Codex 会再次触发。自定义配置目录或其他打包方式可能需要修改用户单元中的路径。

## 操作

| 操作 | 效果 |
| --- | --- |
| 悬停圆钮 | 查看待确认、运行中和最近会话。数字包含当前会话，蓝点提示未读结果。 |
| 单击或右键点击圆钮 | 只有一个其他任务在运行时，单击直达。右键返回上一个会话。没有唯一目标时展开列表。 |
| 中键点击圆钮，或点「＋ 项目名」 | 在对应项目打开空白输入框，不复制或发送消息。 |
| 点「选择项目」或右键点项目名 | 为独立对话指定或更换项目。选择列表末尾可恢复自动归属。客户端原生归属优先。 |
| 悬停三条线，点击提问 | 定位到该条提问。也可滚动列表、拖动滚动条。 |
| 点击上下箭头，或按住三条线上下拖动 | 跳到开头、末尾，或按比例定位。 |
| 在三键浮条上滚动，或右键点击 | 滚轮跳到相邻提问，超出目录时翻页。右键回到刚才的阅读位置。 |

## 数据与兼容性

- 刻度本身不联网，不需要 API 密钥。只在 Codex 位于前台时查询本地会话状态。使用 `CODEX_HOME`，默认目录是 `~/.codex`。
- 以只读方式查询 `.codex-global-state.sqlite`、`state_5.sqlite` 和 `thread_history_1.sqlite` 中的账号归属、页面、项目、标题、访问时间、未读标记和最新轮次状态。不读取正文日志、登录凭证或剪贴板，不模拟键盘输入。
- 仅列出当前账号下能确认归属的本地桌面主会话。未结束的轮次超过 20 分钟没有动态且没有写入锁时不计入运行数。多窗口下，当前会话以客户端记录的最近页面为准。
- 手动项目选择写入 `$XDG_DATA_HOME/kedu/projects`，默认是 `~/.local/share/kedu/projects`。文件按账号、工作区和会话隔离，内容仅为项目标识，不改变 Codex 的项目或侧栏。
- 点击后重新核对账号、来源页面、目标和项目目录。只通过本机 Codex 客户端打开校验过的会话链接或仅包含目录参数的新建链接。
- 三键浮条需要可滚动的对话和 AT-SPI 辅助功能接口。目录仅包含客户端已加载且暴露给辅助功能的提问。内容重新排版可能造成少量偏移，重新加载或切换窗口会清除阅读位置。

## 排查

运行 `sleep 3; ~/.local/bin/kedu --status`，在三秒内切回 Codex。输出只含状态字段和数字。未安装时把命令路径换成 `./linux/kedu`。

| 状态 | 检查项 |
| --- | --- |
| `running=0` | 刻度尚未启动。联动安装后可用 `systemctl --user status kedu.path kedu.service` 检查。 |
| `visible=0` | 检查桌面会话、前台应用和暂停状态。切到其他应用时会自动隐藏并清除窗口数据。 |
| `links=0` | 在 Codex 前台时检查 `xdg-mime query default x-scheme-handler/codex`，确认本机安装的客户端注册了协议。 |
| `error=1` | 未能确认账号或读取客户端数据库。检查客户端是否登录、数据目录和版本是否匹配。 |
| `controls=0` | 短对话不显示阅读三键。如果长对话也没有，先检查 `systemctl --user status at-spi-dbus-bus.service`。若此前辅助功能服务重启过，旧客户端可能需要完整退出后再打开。 |
| `controls=3`、`marks` | 已显示三个阅读按钮，`marks` 是可定位的提问数。 |

## 开发验证

在 `linux` 目录运行单元测试。可选的桌面测试使用独立的 Xvfb、D-Bus 和运行目录。传入独立 Electron 可执行文件的绝对路径后，还会复用仓库的 `tests/window.js`。所有场景使用合成数据，不切换真实会话。

```sh
/usr/bin/python3 -B -m unittest discover -s tests -v
sudo apt install xvfb xauth xdotool dbus-daemon
./tests/check.sh
./tests/check.sh /absolute/path/to/electron
```
