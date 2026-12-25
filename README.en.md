<h1 align="center">
  <img src="linux/kedu.svg" width="30" height="30" alt="">
  Kedu · 刻度
</h1>

<p align="center">
  <strong>A navigation overlay for Codex Desktop</strong><br>
  Switch between running tasks, start a chat in the same project, and jump back to an earlier prompt.
</p>

<p align="center">
  <a href="https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe"><strong>Download for Windows x64</strong></a>
  · <a href="https://github.com/ydflow/Kedu/archive/refs/heads/main.zip"><strong>Get the source for Ubuntu X11</strong></a>
  · <a href="README.md">简体中文</a>
  · <a href="LICENSE">MIT</a>
</p>

![The chat list on the left shows projects and elapsed time. The prompt index on the right highlights the current reading position.](docs/overview.png)

*Windows preview with sample chats. The interface is in Simplified Chinese.*

## Quick start

### Windows x64

Download [Kedu.exe](https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe), run it, and switch back to Codex. The executable is portable and unsigned. Before updating, quit the previous version from the system tray.

[Release notes and SHA-256 checksum](https://github.com/ydflow/Kedu/releases/latest) · [Windows guide in Chinese](docs/guide.zh-CN.md)

### Ubuntu X11

Kedu requires an X11 session and system Python 3.10 or newer. Run `echo "$XDG_SESSION_TYPE"` and check that it prints `x11`. Wayland sessions are currently unsupported.

[Download the source](https://github.com/ydflow/Kedu/archive/refs/heads/main.zip), unzip it, and open a terminal in `Kedu-main` to install the dependencies.

```sh
sudo apt install python3-gi python3-gi-cairo python3-dbus gir1.2-gtk-3.0 \
  gir1.2-wnck-3.0 gir1.2-atspi-2.0 gir1.2-ayatanaappindicator3-0.1
```

- **Try it now.** Run `./linux/kedu` and switch back to Codex.
- **Start Kedu with Codex.** Run `./linux/install.sh --with-codex` to install for the current user and enable automatic startup.

To disable automatic startup, run `systemctl --user disable --now kedu.path`. [Ubuntu guide in Chinese](linux/README.md)

## Switch chats

Hover over the round button on the right side of Codex to see chat titles, projects, and elapsed times. Click a title to open that chat, or click **＋** beside the project name underneath to start a new chat in that project.

| Goal | Gesture |
| --- | --- |
| Switch between two running tasks | **Click the number** when exactly one other task is running. If both tasks are still running, click again to switch back. |
| Return to the previous chat | **Right-click the round button.** If no previous chat is available, the list opens. |
| Start a chat in the same project | **Middle-click the round button** to open a blank chat. If the current chat has no project, choose one first. |
| Assign a project to a standalone chat | Click **选择项目** (Choose project). Right-click the assigned project to change it or restore automatic matching. |

The number counts all running chats, including the current chat if it is running. When the count drops to zero, click the stacked squares to see recent chats. A blue dot marks an unread result from a recently finished task.

## Navigate a long conversation

To check your original instructions, **hover over the three lines** and select the prompt you wrote. **Right-click the reading bar** to return to where you were reading.

| Gesture | Result |
| --- | --- |
| Click the up or down arrow | Jump to the beginning or the latest message |
| Scroll over the bar | Move to the previous or next prompt |
| Drag the three lines up or down | Scrub through the conversation and release to stop |

Kedu keeps keyboard focus in Codex and hides when you switch apps. The reading bar appears only when Kedu detects a scrollable conversation. Use the system tray to pause or quit.

## Local data and compatibility

- **Kedu makes no network requests and requires no API key.** It opens local Codex databases in read-only mode for chat and project metadata. It does not read login credentials, the clipboard, or transcript logs.
- Only local, top-level desktop chats that Kedu can match to the current account appear in the list. Status updates can lag briefly.
- When opening a new chat, Kedu passes only the project path. It never copies the conversation or sends a prompt. Manual project choices stay in Kedu and leave the Codex sidebar unchanged.
- The prompt index uses Windows UI Automation or Linux AT-SPI to read prompt excerpts and scroll positions. Prompts that Codex has yet to load may be missing. Client updates can affect detection and navigation.

<details>
<summary>Tested environments, building from source, and reporting issues</summary>

| Platform | Tested environment | Codex Desktop |
| --- | --- | --- |
| Windows | Windows 11 x64 | `26.1218.6710.0` |
| Ubuntu | Ubuntu 22.04.5 x86_64 · GNOME X11 | `26.1212.41233` |

On Windows, install Visual Studio 2022 with Desktop development with C++ and the Windows SDK. Open PowerShell at the repository root.

```powershell
.\build.cmd
.\build.cmd test
.\build\Kedu.exe
```

On Ubuntu, Kedu runs directly from Python source. Run the unit tests from the repository root.

```sh
cd linux
/usr/bin/python3 -B -m unittest discover -s tests -v
```

Both platforms offer integration tests with simulated chats. See the [Windows](docs/guide.zh-CN.md#本地验证) and [Ubuntu](linux/README.md#开发验证) test instructions in Chinese.

When [reporting an issue](https://github.com/ydflow/Kedu/issues/new), include your OS version, Codex version, and steps to reproduce the problem. Remove chat titles, paths, and account details from screenshots and logs.

</details>

Kedu is an independent project with no affiliation to OpenAI. Released under the [MIT License](LICENSE).
