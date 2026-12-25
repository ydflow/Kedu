# Kedu · 刻度

[简体中文](README.md) · [MIT](LICENSE)

A small overlay for Codex Desktop on Windows and Ubuntu X11. Switch between running conversations, open a fresh chat in the same project, and jump back to an earlier prompt without scrolling through the full transcript.

**[Download Kedu.exe for Windows x64](https://github.com/ydflow/Kedu/releases/latest/download/Kedu.exe)** · [Release notes and checksums](https://github.com/ydflow/Kedu/releases/latest)

**[Ubuntu X11 source and instructions](linux/README.md)** · [Download the source](https://github.com/ydflow/Kedu/archive/refs/heads/main.zip)

![A running-session list with project shortcuts and a prompt index, shown with synthetic data](docs/overview.png)

## Getting started

On Windows, run the portable executable. On Ubuntu 22.04 or newer with an Xorg session and Python 3.10+, run these commands from the source root.

```sh
sudo apt install python3-gi python3-gi-cairo python3-dbus gir1.2-gtk-3.0 gir1.2-wnck-3.0 gir1.2-atspi-2.0 gir1.2-ayatanaappindicator3-0.1
./linux/kedu
```

To install for the current user and start Kedu when Codex opens, run `./linux/install.sh --with-codex`. The optional systemd path unit watches the default Codex profile socket. To disable this behavior, run `systemctl --user disable --now kedu.path`.

Switch to Codex Desktop. A round button appears on the right. A three-button navigation bar appears when the conversation can scroll. The overlay hides when you switch apps. The interface is in Simplified Chinese.

| Goal | Gesture |
| --- | --- |
| Find a running task | Hover over the round button. The number includes the current conversation. Click the number to jump directly when only one other task is running. |
| Start another chat in a project | Middle-click the round button for the current project, or click **＋** next to a project name. The new composer opens without a prompt. |
| Assign a project to an independent chat | Click **选择项目**. Right-click the assigned project to change it. This preference is local to Kedu. |
| Jump to an earlier prompt | Hover over the three lines and choose a prompt. Drag the lines to scrub through the conversation. |
| Go to the first or latest message | Click the up or down arrow. |
| Go back | Right-click the round button for the previous conversation or the navigation bar for the previous reading position. |

When no task is running, the stacked squares still open recent conversations. Use the tray icon to pause or quit. The Windows executable is unsigned. Startup is opt-in on Ubuntu.

## Compatibility and privacy

- Checked on Windows 11 x64 with Codex Desktop `26.1218.6710.0` and Ubuntu 22.04 x86_64 with GNOME X11 and client `26.1212.41233`. Wayland sessions are not supported.
- Kedu uses Windows UI Automation or Linux AT-SPI for scroll positions and prompt excerpts. It reads the desktop client's local SQLite metadata in read-only mode. The application itself makes no network requests and requires no API key.
- Only identifiable, local, top-level desktop conversations for the active account are listed. The prompt index depends on the content the client exposes. Task status can lag. Changes to the desktop client's UI, database schema or URL handling may affect compatibility.
- Local project preferences are stored in `%LOCALAPPDATA%\Kedu\Projects` on Windows or `$XDG_DATA_HOME/kedu/projects` (default `~/.local/share/kedu/projects`) on Linux. The overlay does not edit Codex conversations or rearrange the native sidebar.

## Build and test on Windows

Install Visual Studio 2022 with Desktop development with C++ and the Windows SDK. From PowerShell at the repository root, run

```powershell
.\build.cmd
.\build.cmd test
.\build\Kedu.exe
```

The default tests use synthetic data. An optional integration suite runs against a local Electron fixture. Pass the path to a standalone Electron runtime to `tests\check.ps1`. Please remove personal information from issue reports, including chat titles, paths and account details.

Kedu is an independent project with no affiliation to OpenAI.
