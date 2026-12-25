"""Draw the floating controls and build their hit regions in the same pass."""
from math import pi

import cairo
import gi

gi.require_version("Pango", "1.0")
gi.require_version("PangoCairo", "1.0")
from gi.repository import Pango, PangoCairo


def contains(rect, x, y):
    left, top, width, height = rect
    return left <= x < left + width and top <= y < top + height


class Painter:
    def __init__(self, context, ui, dark):
        self.c, self.ui = context, ui
        self.deck, self.reader = ui.controller.deck, ui.controller.reader
        self.c.set_line_cap(cairo.LINE_CAP_ROUND)
        self.c.set_line_join(cairo.LINE_JOIN_ROUND)
        self.bg, self.edge, self.text, self.mute, self.soft, self.hover, self.teal, self.tint = (
            ("262829", "515455", "e8eced", "afb9bb", "676e73", "373b3c", "49d9bd", "1c443e")
            if dark else
            ("ffffff", "dce1e2", "20282c", "657176", "bdc8ca", "f1f4f5", "007f70", "e5f5f1"))
        self.blue, self.amber = ("7ab3ff", "f3b773") if dark else ("367cdc", "b36115")
        self.hits = []
        self.region = cairo.Region()
        self.track = None
        self.page = self.count = 0
        self.font = Pango.FontDescription.from_string("Noto Sans CJK SC, sans-serif")
        self.layout = PangoCairo.create_layout(context)
        self.layout.set_single_paragraph_mode(True)
        self.layout.set_ellipsize(Pango.EllipsizeMode.END)

    def color(self, value, alpha=1):
        self.c.set_source_rgba(*(v / 255 for v in bytes.fromhex(value)), alpha)

    def rounded(self, box, r, color, alpha=1):
        x, y, w, h = box
        r = min(r, w / 2, h / 2)
        self.c.new_sub_path()
        for corner, (cx, cy) in enumerate(((x+w-r, y+r), (x+w-r, y+h-r),
                                            (x+r, y+h-r), (x+r, y+r))):
            self.c.arc(cx, cy, r, (corner - 1) * pi / 2, corner * pi / 2)
        self.c.close_path()
        self.color(color, alpha)
        self.c.fill()

    def floating(self, box, radius, interactive=True):
        x, y, w, h = box
        for n in range(9, 0, -1):
            self.rounded((x-n, y+2-n, w+n*2, h+n*2), radius+n, "081014", .045 * (1-n/10))
        self.rounded(box, radius, self.edge)
        self.rounded((x+1, y+1, w-2, h-2), radius-1, self.bg)
        if interactive:
            self.region.union(cairo.RectangleInt(x, y, w, h))

    def dot(self, x, y, r, color):
        self.c.arc(x, y, r, 0, 2*pi)
        self.color(color)
        self.c.fill()

    def line(self, x, y, dx, dy, color, thickness=1.7):
        self.color(color)
        self.c.set_line_width(thickness)
        self.c.move_to(x, y)
        self.c.line_to(x+dx, y+dy)
        self.c.stroke()

    def label(self, text, box, size, color, align="left", bold=False):
        x, y, w, h = box
        if w < 5:
            return
        self.font.set_absolute_size(size * Pango.SCALE)
        self.font.set_weight(Pango.Weight.BOLD if bold else Pango.Weight.NORMAL)
        self.layout.set_font_description(self.font)
        self.layout.set_width(int(w * Pango.SCALE))
        self.layout.set_alignment({"left": Pango.Alignment.LEFT, "center": Pango.Alignment.CENTER,
                                   "right": Pango.Alignment.RIGHT}[align])
        self.layout.set_text(text, -1)
        _, height = self.layout.get_pixel_size()
        self.c.move_to(x, y + (h-height)//2)
        self.color(color)
        PangoCairo.show_layout(self.c, self.layout)

    def hit(self, rect, kind, key=""):
        self.hits.append((rect, (kind, key)))
        return self.ui.hot == (kind, key)

    def badge(self, x, y):
        box = (x, y, 36, 36)
        self.floating(box, 18)
        hot = self.hit(box, "badge")
        count, cx, cy = self.deck.active, x+18, y+18
        if hot or self.ui.panel in ("chats", "projects"):
            self.dot(cx, cy, 16, self.tint)
        if count:
            self.color(self.teal)
            self.c.set_line_width(2)
            self.c.arc(cx, cy, 12, -1, 4.35)
            self.c.stroke()
            self.dot(cx+1, cy-12, 1.6, self.teal)
            self.label(str(count) if count < 100 else "99+", box, 15 if count < 10 else 11,
                       self.teal, "center", True)
        else:
            for offset in (-2, 2):
                self.rounded((cx-6+offset, cy-5+offset, 13, 11), 3, self.teal)
                self.rounded((cx-4.5+offset, cy-3.5+offset, 10, 8), 1.5, self.bg)
        if any(x.id != self.deck.current and x.unread and x.recent(self.deck.now)
               for x in self.deck.rows):
            self.dot(cx+13, cy-14, 6, self.bg)
            self.dot(cx+13, cy-14, 4, self.blue)

    def bar(self, x, cy):
        self.floating((x, cy-57, 36, 114), 18)
        cx = x + 18
        for i, kind in enumerate(("top", "index", "bottom")):
            y = cy + (i-1)*38
            hot = self.hit((x, y-19, 36, 38), kind)
            if kind == "index" and (self.ui.panel == "marks" or self.ui.dragging):
                hot = True
            if hot:
                self.dot(cx, y, 15, self.tint)
            color = self.teal if hot else self.mute
            if i == 1:
                for dy in (-5, 0, 5):
                    self.line(cx+7, y+dy, -11 if dy else -14, 0,
                              color if dy else self.teal, 2)
                continue
            d = 1-i
            view = self.reader.view
            if not hot and (view.offset if d == 1 else view.span-view.offset) < 3:
                color = self.soft
            self.line(cx-6, y-7*d, 12, 0, color)
            self.line(cx, y-3*d, 0, 10*d, color)
            for sign in (-1, 1):
                self.line(cx, y-3*d, sign*5, 5*d, color)

    def header(self, x, y, w):
        panel = self.ui.panel
        box = (x+16, y, w-32, 40)
        if panel == "marks":
            self.label(f"提问目录   {self.count}", box, 13, self.mute)
            if self.reader.saved:
                back = (x+w-94, y+5, 82, 30)
                if self.hit(back, "back"):
                    self.rounded(back, 8, self.tint)
                self.label("回到刚才", back, 13, self.teal, "center")
                return
            help_text = "拖动中间图标定位"
        elif panel == "projects":
            back = (x+7, y+4, 100, 32)
            if self.hit(back, "cancel"):
                self.rounded(back, 8, self.hover)
            self.label("‹   选择项目", back, 14, self.teal, "center", True)
            help_text = "仅在刻度中关联"
        else:
            active = self.deck.active
            running = self.ui.start < active
            self.label(f"运行中  {active}" if running else "最近会话", box, 14,
                       self.teal if running else self.mute, bold=True)
            help_text = "点击数字直接切换" if self.deck.shortcut else (
                "右键回到上个会话" if self.deck.previous else "")
            if self.ui.hot[0] == "project":
                chat = self.deck.get(self.ui.hot[1])
                if chat:
                    f = chat.folder
                    help_text = ("在项目中新建会话" if f.native else "点击新建 · 右键换项目") if f.root else (
                        "目录不可用" if f.native else "为此会话选择项目")
        if w >= 274:
            self.label(help_text, box, 12, self.mute, "right")

    def chat(self, row, item):
        x, y, w, _ = row
        selected = item.id == self.deck.current
        if self.hit(row, "open", item.id) or selected:
            self.rounded(row, 10, self.tint if selected else self.hover)
        recent = item.recent(self.deck.now)
        dot = (self.amber if item.phase == "waiting" else self.teal if item.live else
               self.blue if item.unread and recent else self.soft)
        self.dot(x+13, y+17, 3.5, dot)
        flag = "当前" if selected else "上一个" if item.id == self.deck.previous and not item.live else ""
        self.label(flag, (x+25, y+4, w-35, 25), 12, self.teal if selected else self.mute, "right")
        self.label(item.title, (x+25, y+4, w-35-(len(flag)*13+10 if flag else 0), 25),
                   15, self.teal if selected else self.text)
        info = item.label(self.deck.now)
        stat = (self.amber if item.phase == "waiting" or (recent and item.phase == "failed")
                else self.teal if item.live else self.mute)
        reserve = min(w//2, len(info)*13+6)
        self.label(info, (x+w-10-reserve, y+31, reserve, 24), 12, stat, "right")
        f = item.folder
        name = "＋ " + f.name if f.root else "目录不可用" if f.native else "选择项目  ›"
        chip = (x+20, y+31, min(w-36-reserve, max(88, 14*len(name)+12)), 25)
        hot = self.hit(chip, "project", item.id)
        if hot:
            self.rounded(chip, 6, self.teal, .14)
        self.label(name, (chip[0]+5, chip[1], chip[2]-8, chip[3]), 13,
                   self.teal if f.root or hot else self.mute)

    def project(self, row, item, selected):
        x, y, w, h = row
        if self.hit(row, "choose", item.key if item else "") or selected:
            self.rounded(row, 9, self.tint if selected else self.hover)
        if item:
            if selected:
                self.label("已选", (x+10, y+3, w-20, 23), 12, self.teal, "right")
            self.label(item.name, (x+10, y+3, w-(55 if selected else 20), 23), 14,
                       self.teal if selected else self.text)
            self.label(item.roots[0], (x+10, y+25, w-20, 21), 12, self.mute)
        else:
            self.label("恢复自动归属", (x+10, y, w-20, h), 13, self.mute)

    def mark(self, row, mark, idx):
        x, y, w, h = row
        selected = idx == self.reader.view.current(self.reader.marks)
        if self.hit(row, "mark", mark.key) or selected:
            self.rounded(row, 8, self.tint if selected else self.hover)
        width = max(30, len(str(self.count))*9+8)
        self.label(f"{idx+1:02}", (x+10, y, width, h), 13, self.teal if selected else self.mute,
                   bold=selected)
        self.label(mark.title, (x+10+width, y, w-20-width, h), 15,
                   self.teal if selected else self.text)

    def panel(self, edge, cy, height):
        ui = self.ui
        picking, chats = ui.panel == "projects", ui.panel == "chats"
        chosen = self.deck.get(ui.choosing) if picking else None
        if picking and not chosen:
            return
        items = ((self.deck.projects + ([None] if chosen.folder.custom else [])) if picking else
                 self.deck.rows if chats else self.reader.marks)
        self.count = len(items)
        stride = 51 if picking else 61 if chats else 39
        self.page = max(0, min(6 if chats or picking else 7, self.count, (height-100)//stride))
        ui.start = max(0, min(self.count-self.page, ui.start))
        split = chats and ui.start < self.deck.active < ui.start + self.page
        w = min(edge-22, 354 if chats or picking else 330)
        h = 48 + stride*self.page + (26 if split else 0) + (0 if self.page else 36)
        x = edge-9-w
        y = max(12, min(height-h-12, cy-185 if chats or picking else cy-h//2))
        self.floating((x, y, w, h), 15)
        bridge = (x, y, w+9, h)
        self.region.union(cairo.RectangleInt(*bridge))
        self.hit(bridge, "panel")
        self.header(x, y, w)
        top = y+40
        if not self.page:
            msg = "正在读取提问…" if self.reader.indexing else "暂无可定位的提问，可拖动三条线"
            self.label(msg, (x+14, top, w-28, 32), 13, self.mute)
        for idx in range(ui.start, ui.start+self.page):
            if split and idx == self.deck.active:
                self.label("最近会话", (x+16, top, w-32, 26), 13, self.mute)
                top += 26
            row = (x+8, top, w-(23 if self.count > self.page else 16), stride-1)
            item = items[idx]
            if chats:
                self.chat(row, item)
            elif picking:
                self.project(row, item, bool(item and item.key == chosen.folder.key))
            else:
                self.mark(row, item, idx)
            top += stride
        if self.count > self.page > 0:
            length = top-y-40
            thumb = max(22, length*self.page//self.count)
            track_y = y+40
            ty = track_y+(length-thumb)*ui.start//(self.count-self.page)
            self.track = (track_y, length-thumb, ty, thumb, self.count-self.page)
            hot = self.hit((x+w-15, track_y, 15, length), "thumb")
            self.rounded((x+w-10, ty, 4, thumb), 2, self.teal if hot else self.soft)

    def draw(self, width, height):
        self.c.set_operator(cairo.OPERATOR_CLEAR)
        self.c.paint()
        self.c.set_operator(cairo.OPERATOR_OVER)
        x, cy = width-52, height//2
        if self.deck.rows:
            self.badge(x, cy-103)
        if self.reader.view.span > 2:
            self.bar(x, cy)
        if self.ui.panel:
            self.panel(x, cy, height)
        else:
            message = self.ui.message
            if self.ui.dragging:
                message = f"{self.ui.fraction:.0%}"
            if message:
                w = min(x-23, max(66, len(message)*14+24))
                ay = cy + {"top": -38, "bottom": 38}.get(self.ui.hot[0], 0)
                if self.reader.view.span <= 2:
                    ay = cy-85
                rect = (x-w-9, ay-16, w, 32)
                self.floating(rect, 10, False)
                self.label(message, rect, 13, self.text, "center")
