"""A non-activating X11 popup. Only the painted controls receive pointer events."""
from time import monotonic

import cairo
import gi

gi.require_version("Gtk", "3.0")
gi.require_version("Gdk", "3.0")
from gi.repository import Gdk, Gtk

from paint import Painter, contains

NONE = ("", "")


class Overlay(Gtk.Window):
    def __init__(self, controller):
        super().__init__(type=Gtk.WindowType.POPUP)
        self.controller = controller
        self.set_title("刻度 · Kedu")
        self.set_accept_focus(False)
        self.set_focus_on_map(False)
        self.set_skip_pager_hint(True)
        self.set_skip_taskbar_hint(True)
        self.set_app_paintable(True)
        screen = self.get_screen()
        visual = screen.get_rgba_visual()
        if visual:
            self.set_visual(visual)
        self.dark = False
        self.pointer = self.get_display().get_default_seat().get_pointer()
        self.add_events(Gdk.EventMask.BUTTON_PRESS_MASK | Gdk.EventMask.BUTTON_RELEASE_MASK |
                        Gdk.EventMask.POINTER_MOTION_MASK | Gdk.EventMask.SCROLL_MASK |
                        Gdk.EventMask.SMOOTH_SCROLL_MASK)
        self.connect("draw", self.draw_overlay)
        self.connect("button-press-event", self.press)
        self.connect("button-release-event", self.release)
        self.connect("motion-notify-event", self.motion)
        self.connect("scroll-event", self.wheel)
        self.geometry = None
        self.reset()

    def reset(self):
        self.start = self.saved_start = self.wheel_delta = 0
        self.fraction = self.hover_at = self.leave_at = self.expires = 0
        self.panel = self.message = self.choosing = self.blocked = ""
        self.hot, self.down, self.painter = NONE, None, None
        self.dragging = self.clicked = self.center_when_ready = False
        self.queue_draw()

    def hide_overlay(self):
        self.hide()
        self.geometry = None
        self.reset()

    def position(self, frame, scale):
        view = self.controller.reader.view
        x, y, w, h = (v//scale for v in (view.bounds if view.span > 2 else frame))
        display = self.get_display()
        area = display.get_monitor_at_point(x+w//2, y+h//2).get_workarea()
        width, height = min(428, area.width), min(514, area.height)
        if w < 145 or h < 128 or width < 290 or height < 242:
            self.hide_overlay()
            return
        right = min(area.x+area.width, max(area.x+width, x+w))
        cy = min(area.y+area.height-height//2, max(area.y+height//2, y+h//2))
        geometry = (right-width, cy-height//2, width, height)
        if geometry != self.geometry:
            self.geometry = geometry
            self.resize(width, height)
            self.move(*geometry[:2])
        if not self.get_visible():
            self.realize()
            self.get_window().input_shape_combine_region(cairo.Region(), 0, 0)
            self.show()
        self.queue_draw()

    def draw_overlay(self, widget, context):
        p = Painter(context, self, self.dark)
        p.draw(self.get_allocated_width(), self.get_allocated_height())
        self.painter = p
        window = self.get_window()
        window.input_shape_combine_region(p.region, 0, 0)
        if not self.get_screen().is_composited():
            window.shape_combine_region(p.region, 0, 0)
        return True

    def hit(self, x, y):
        if self.painter:
            for box, hit in reversed(self.painter.hits):
                if contains(box, x, y):
                    return hit
        return NONE

    def notice(self, text):
        self.message, self.expires = text, monotonic()+1.6
        self.queue_draw()

    def close_panel(self):
        self.panel = self.choosing = ""
        self.leave_at = 0
        self.blocked = self.hot[0]
        self.queue_draw()

    def open_panel(self, panel, clicked=False):
        if panel != self.panel:
            self.start = 0
            if panel == "marks":
                reader = self.controller.reader
                reader.index()
                self.start = max(0, reader.view.current(reader.marks)-3)
                self.center_when_ready = reader.indexing
            self.panel, self.choosing = panel, ""
        self.clicked, self.leave_at, self.message = clicked, 0, ""
        self.queue_draw()

    def indexed(self):
        if self.panel == "marks" and self.center_when_ready:
            r = self.controller.reader
            self.start = max(0, r.view.current(r.marks)-3)
            self.center_when_ready = False
        self.queue_draw()

    def hover(self, now):
        if self.down or not self.geometry:
            return
        _, px, py = self.pointer.get_position()
        hit = self.hit(px-self.geometry[0], py-self.geometry[1])
        if hit != self.hot:
            self.hot, self.hover_at, self.blocked = hit, now, ""
            self.wheel_delta = 0
            if self.expires == 0:
                self.message = ""
            self.queue_draw()
        if self.expires and now >= self.expires:
            self.expires, self.message = 0, ""
            self.queue_draw()
        kind = hit[0]
        if self.panel:
            anchor = "index" if self.panel == "marks" else "badge"
            if kind in ("", "badge", "index", "top", "bottom") and kind != anchor:
                self.leave_at = self.leave_at or now
                if now-self.leave_at > (.36 if self.clicked else .19):
                    self.close_panel()
            else:
                self.leave_at = 0
        if now-self.hover_at < .145 or self.blocked == kind:
            return
        if kind == "badge" and self.panel not in ("chats", "projects"):
            self.open_panel("chats")
        elif kind == "index" and self.panel != "marks":
            self.open_panel("marks")
        elif (not self.panel and not self.message and now-self.hover_at > .28
              and kind in ("top", "bottom")):
            self.message = "回到开头" if kind == "top" else "回到最新"
            self.queue_draw()

    def choose_for(self, chat):
        if chat.folder.native or not (self.controller.deck.projects or chat.folder.custom):
            self.close_panel()
            self.notice("项目目录不可用" if chat.folder.native else "尚无本地项目")
            return
        self.saved_start = self.start if self.panel == "chats" else 0
        self.open_panel("projects", True)
        self.choosing = chat.id

    def project(self, chat):
        if not chat:
            self.notice("当前会话不可用")
        elif not chat.folder.root:
            self.choose_for(chat)
        else:
            self.close_panel()
            self.controller.dispatch("new", chat.id)

    def activate(self, hit, button):
        kind, key = hit
        deck = self.controller.deck
        if button == 2:
            if kind == "badge":
                self.project(deck.get(deck.current))
            return
        if kind == "cancel" or (button == 3 and self.panel == "projects"):
            self.open_panel("chats", True)
            self.start = self.saved_start
        elif kind == "project":
            chat = deck.get(key)
            if chat and button == 3:
                self.choose_for(chat)
            elif button == 1:
                self.project(chat)
        elif kind == "badge" or (button == 3 and self.panel == "chats" and kind in ("open", "panel")):
            target = deck.previous if button == 3 else deck.shortcut
            if target:
                self.close_panel()
                self.controller.dispatch("open", target)
            else:
                self.open_panel("chats", True)
        elif button == 3:
            self.travel("back")
        elif kind == "choose":
            chat_id = self.choosing
            self.open_panel("chats", True)
            self.start = self.saved_start
            self.controller.dispatch("assign", chat_id, key)
        elif kind == "open":
            self.close_panel()
            if key != deck.current:
                self.controller.dispatch("open", key)
        elif kind == "index":
            self.open_panel("marks", True)
        elif kind in ("top", "bottom", "back", "mark"):
            self.travel(kind, key)

    def travel(self, action, value=None):
        self.close_panel()
        self.message = ""
        self.controller.reader.move(action, value)

    def signature(self, hit):
        kind, key = hit
        deck = self.controller.deck
        chat = deck.get(self.choosing if kind == "choose" else deck.current if kind == "badge" else key)
        return (deck.context, hit, chat.folder if chat else None,
                (deck.previous, deck.shortcut) if kind == "badge" else None,
                self.controller.reader.epoch)

    def press(self, widget, event):
        if (self.down or event.button not in (1, 2, 3) or not self.controller.valid()
                or event.type != Gdk.EventType.BUTTON_PRESS):
            return True
        hit = self.hit(event.x, event.y)
        if hit == NONE:
            return True
        self.down = (event.button, hit, self.signature(hit), event.y_root,
                     self.controller.reader.view.fraction)
        if hit[0] == "thumb" and self.painter.track:
            _, _, top, size, _ = self.painter.track
            self.thumb_offset = event.y-top if top <= event.y < top+size else size/2
            self.motion(widget, event)
        return True

    def motion(self, widget, event):
        if not self.down or self.down[0] != 1 or not self.painter:
            return True
        _, (kind, _), _, pos, fraction = self.down
        if kind == "thumb" and self.painter.track:
            y, span, _, _, count = self.painter.track
            offset = round((event.y-y-self.thumb_offset)*count/max(1, span))
            self.start = min(count, max(0, offset))
            self.queue_draw()
        elif kind == "index" and (self.dragging or abs(event.y_root-pos) >= 5):
            reader = self.controller.reader
            distance = min(225, max(48, reader.view.bounds[3]*.41/self.get_scale_factor()))
            target = min(1, max(0, fraction+(event.y_root-pos)/distance))
            if self.dragging and abs(self.fraction-target) < .001:
                return True
            self.fraction = target
            self.close_panel()
            reader.move("seek", target, remember=not self.dragging, transient=True)
            self.dragging = True
        return True

    def release(self, widget, event):
        if not self.down or self.down[0] != event.button:
            return True
        button, hit, signature, _, _ = self.down
        self.motion(widget, event)
        dragged, self.dragging, self.down = self.dragging, False, None
        self.queue_draw()
        if not self.controller.valid() or signature != self.signature(hit):
            return True
        if dragged:
            self.controller.reader.move("seek", self.fraction, remember=False)
        elif self.hit(event.x, event.y) == hit and hit[0] != "thumb":
            self.activate(hit, button)
        return True

    def wheel(self, widget, event):
        if self.down or not self.controller.valid():
            return True
        if event.direction == Gdk.ScrollDirection.SMOOTH:
            self.wheel_delta += event.delta_y
        elif event.direction in (Gdk.ScrollDirection.UP, Gdk.ScrollDirection.DOWN):
            self.wheel_delta += -1 if event.direction == Gdk.ScrollDirection.UP else 1
        steps = int(self.wheel_delta)
        if steps:
            self.wheel_delta -= steps
            kind, _ = self.hit(event.x, event.y)
            if kind == "badge":
                self.open_panel("chats")
            elif kind in ("top", "bottom", "index"):
                self.travel("step", 1 if steps > 0 else -1)
            elif self.panel:
                self.center_when_ready = False
                self.start = max(0, self.start + steps*3)
                self.queue_draw()
        return True
