"""Bind Kedu to the active native X11 window and the desktop's Codex handler."""
import os
import shutil
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from time import monotonic

import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
gi.require_version("Wnck", "3.0")
from gi.repository import Gdk, Gio, GLib, Gtk, Wnck

from overlay import Overlay
from reader import Reader
from sessions import Deck, Store, Trail, link


def executable(pid):
    try:
        return Path(os.readlink(f"/proc/{pid}/exe"))
    except OSError:
        return None


def codex_window(window):
    if not window or window.is_minimized() or window.get_window_type() != Wnck.WindowType.NORMAL:
        return False
    group = (window.get_class_group_name() or "").lower()
    if group not in ("codex", "chatgpt", "codex-desktop"):
        return False
    binary = executable(window.get_pid())
    return binary is not None and binary.name.lower() in ("codex", "chatgpt", "codex-desktop")


def handler(pid):
    app = Gio.AppInfo.get_default_for_uri_scheme("codex")
    binary = executable(pid)
    if not app or not binary or app.get_id() not in ("chatgpt.desktop", "codex.desktop", "codex-desktop.desktop"):
        return None
    launcher = shutil.which(app.get_executable())
    if not launcher or not app.supports_uris():
        return None
    # The Ubuntu package ships /usr/bin/chatgpt -> .../codex-launcher
    # alongside the ChatGPT binary. Do not open links in a generic browser.
    path = Path(launcher).resolve()
    if path == binary or (path.parent == binary.parent and path.name == "codex-launcher"):
        return app
    return None


def validate(old, fresh, kind, key, choice):
    """A click belongs to one owner, route and target, even during a refresh."""
    before, after = old.get(key), fresh.get(key)
    if (not old.owner or fresh.context != old.context or not before or not after
            or fresh.current != old.current):
        return False
    if kind == "open":
        return key != fresh.current
    if before.folder != after.folder:
        return False
    if kind == "new":
        return bool(after.folder.root)
    if kind != "assign" or after.folder.native:
        return False
    if not choice:
        return after.folder.custom
    selected = next((p for p in old.projects if p.key == choice), None)
    return selected is not None and selected in fresh.projects


class Desktop:
    def __init__(self):
        self.screen = Wnck.Screen.get_default()
        self.screen.force_update()
        self.scale = Gdk.get_default_root_window().get_scale_factor()
        self.paused = self.busy = self.links = False
        self.tray = self.window = None
        self.deck, self.trail = Deck(), Trail()
        self.generation = 0
        self.due = self.next_view = self.next_index = self.next_check = 0
        home = Path(os.environ.get("CODEX_HOME") or Path.home()/".codex")
        prefs = Path(os.environ.get("XDG_DATA_HOME") or Path.home()/".local/share")
        self.store = Store(home, prefs/"kedu/projects")
        self.worker = ThreadPoolExecutor(max_workers=1, thread_name_prefix="metadata")
        self.overlay = Overlay(self)
        self.reader = Reader(self.valid, self.overlay.indexed, self.overlay.notice)
        self.settings = Gtk.Settings.get_default()
        self.settings.connect("notify::gtk-theme-name", self.theme)
        self.theme()
        self.screen.connect("active-window-changed", self.focus)
        self.focus()
        GLib.timeout_add(55, self.tick)

    def theme(self, *_):
        self.overlay.dark = ("dark" in self.settings.get_property("gtk-theme-name").lower()
                             or self.settings.get_property("gtk-application-prefer-dark-theme"))
        self.overlay.queue_draw()

    def focus(self, *_):
        win = self.screen.get_active_window()
        if self.paused or not codex_window(win):
            win = None
        if win == self.window:
            return
        self.window = win
        self.generation += 1
        self.reader.clear()
        self.deck = Deck()
        self.overlay.hide_overlay()
        self.links = bool(win and handler(win.get_pid()))
        self.due = self.next_view = self.next_index = 0

    def valid(self):
        if not self.window or self.paused or self.screen.get_active_window() != self.window:
            return False
        if self.deck.owner:
            return self.store.context() == self.deck.context
        return self.deck.error != 0

    def tick(self):
        if not self.window:
            # Electron may acquire its WM_CLASS after the initial focus event.
            if not self.paused and monotonic() >= self.next_check:
                self.next_check = monotonic() + 1
                self.focus()
            return True
        if self.window != self.screen.get_active_window() or self.window.is_minimized():
            self.focus()
            return True
        now = monotonic()
        if now >= self.due and not self.busy:
            self.busy, self.due = True, now+1.5
            self.worker.submit(self.store.read).add_done_callback(
                lambda task, serial=self.generation: GLib.idle_add(self.loaded, serial, task))
        if now >= self.next_view:
            self.next_view = now + (.48 if self.reader.root else 1.25)
            self.reader.poll(self.window.get_pid(), tuple(self.window.get_client_window_geometry()))
            if self.reader.view.span > 2 and now >= self.next_index:
                self.next_index = now + 3
                if not self.reader.indexed or self.overlay.panel == "marks":
                    self.reader.index()
            self.refresh()
        if self.overlay.get_visible():
            self.overlay.hover(now)
        return True

    def refresh(self):
        if not self.window:
            return
        ui = self.overlay
        if self.reader.view.span <= 2 and ui.panel == "marks":
            ui.close_panel()
        if ui.choosing and not self.deck.get(ui.choosing):
            ui.close_panel()
        if self.deck.rows or self.reader.view.span > 2:
            ui.position(tuple(self.window.get_client_window_geometry()), self.scale)
        elif ui.get_visible():
            ui.hide_overlay()

    def loaded(self, serial, task):
        self.busy = False
        if serial == self.generation and self.window:
            self.apply(task.result())
        return False

    def apply(self, deck):
        self.trail.update(deck)
        if deck.context != self.deck.context:
            self.overlay.reset()
            self.reader.clear()
            self.next_index = self.next_view = 0
        self.deck = deck
        self.refresh()

    def dispatch(self, kind, key, choice=""):
        fresh = self.store.read()
        self.screen.force_update()
        if not validate(self.deck, fresh, kind, key, choice) or not self.valid():
            self.overlay.notice("会话已变化，请重新选择")
            self.due = 0
            return
        self.generation += 1  # Discard a poll started before this click.
        item = fresh.get(key)
        if kind == "assign":
            try:
                if not self.store.save(fresh, item, choice):
                    raise ValueError()
                self.apply(self.store.read())
            except (ValueError, OSError):
                self.overlay.close_panel()
                self.overlay.notice("未能保存项目")
            return
        root = item.folder.root if kind == "new" else None
        if root is not None and not os.path.isdir(root):
            self.overlay.notice("项目目录不可用")
            return
        uri = link(key, root)
        app = handler(self.window.get_pid())
        self.links = bool(app)
        try:
            if uri and app and self.valid() and app.launch_uris([uri], None):
                self.due = monotonic()+.28
                return
        except GLib.Error:
            pass
        self.overlay.notice("会话链接不可用")

    def pause(self, value):
        self.paused = value
        self.focus()

    def status(self):
        deck, ui, reader = self.deck, self.overlay, self.reader
        chat = deck.get(deck.current)
        visible = ui.get_visible()
        fields = {
            "running": 1, "paused": self.paused, "tray": bool(self.tray), "visible": visible,
            "badge": visible and bool(deck.rows), "links": self.links, "active": deck.active,
            "list": len(deck.rows), "projects": len(deck.projects),
            "bound": sum(bool(x.folder.root) for x in deck.rows), "current": bool(chat),
            "here": bool(chat and chat.folder.root), "custom": bool(chat and chat.folder.custom),
            "controls": 3 if visible and reader.view.span > 2 else 0,
            "marks": len(reader.marks), "back": bool(reader.saved), "error": deck.error,
        }
        return " ".join(f"{k}={int(v)}" for k, v in fields.items())
