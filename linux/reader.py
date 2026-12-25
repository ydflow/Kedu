"""AT-SPI navigation scoped to a foreground Codex transcript, never the composer."""
from dataclasses import dataclass
from time import monotonic

import gi

gi.require_version("Atspi", "2.0")
from gi.repository import Atspi, GLib

from sessions import excerpt

TIMELINES = {"thread-scroll-container", "conversation-scroll-container", "chat-scroll-container",
             "paragen-scroll-root", "action-timeline-scroll", "conversation-turns-scroll"}
BUBBLES = {"bg-user-message", "user-message-bubble", "bg-token-message-surface", "markdown-user-message"}
SKIP = {"app-shell-left-panel", "shell-header-controls", "sidebar", "monaco-editor",
        "xterm", "file-tree", "diff-view", "composer", "code-block", "ProseMirror"}
CONTAINERS = {Atspi.Role.APPLICATION, Atspi.Role.FRAME, Atspi.Role.PANEL, Atspi.Role.DOCUMENT_WEB,
              Atspi.Role.SECTION, Atspi.Role.LANDMARK, Atspi.Role.LIST, Atspi.Role.LIST_ITEM,
              Atspi.Role.GROUPING, Atspi.Role.ARTICLE, Atspi.Role.SCROLL_PANE}
GONE = (GLib.Error, AttributeError, IndexError, TypeError, RuntimeError)


def children(node):
    for i in range(node.get_child_count()):
        child = node.get_child_at_index(i)
        if child:
            yield child


def classes(node):
    return set(node.get_attributes().get("class", "").split())


def rect(node):
    b = node.get_extents(Atspi.CoordType.SCREEN)
    return b.x, b.y, b.width, b.height


def find_timeline(pid, window):
    # Match the actual X window. A second, hidden Electron frame may share the PID.
    desktop = Atspi.get_desktop(0)
    for app in children(desktop):
        if app.get_process_id() != pid:
            continue
        for frame in children(app):
            if max(abs(a - b) for a, b in zip(rect(frame), window)) > 10:
                continue
            pending = [frame]
            for _ in range(220):
                if not pending:
                    break
                node = pending.pop()
                if node.get_role() not in CONTAINERS:
                    continue
                css = classes(node)
                if css & TIMELINES:
                    return node
                if css & SKIP or node.get_child_count() > 80:
                    continue
                pending.extend(reversed(list(children(node))))
    return None


def flat_prompt(section, width):
    # Some Chromium versions drop the unnamed bubble wrapper. Only accept
    # a right-aligned first paragraph inset into a wide turn, before a heading.
    if section.get_role() != Atspi.Role.SECTION or section.get_child_count() < 2:
        return None
    first = section.get_child_at_index(0)
    if (first.get_role() != Atspi.Role.PARAGRAPH
            or section.get_child_at_index(1).get_role() != Atspi.Role.HEADING):
        return None
    x, y, w, h = rect(section)
    a, b, c, d = rect(first)
    if (w >= width/3 and a-x >= w/7 and 0 <= x+w-a-c <= w/12
            and 0 <= b-y <= w/12 and 0 < d < h/2):
        return first
    return None


def prompt(node):
    # Read names only on text leaves below a positively identified user bubble.
    parts = []
    pending = [node]
    for _ in range(60):
        if not pending or sum(map(len, parts)) >= 140:
            break
        item = pending.pop()
        role = item.get_role()
        if role in (Atspi.Role.STATIC, Atspi.Role.LINK):
            title = item.get_name()
            if title:
                parts.append(title[:140])
                continue
        if role not in (Atspi.Role.ENTRY, Atspi.Role.PUSH_BUTTON, Atspi.Role.PASSWORD_TEXT):
            pending.extend(reversed(list(children(item))[:60]))
    return excerpt(" ".join(parts)) or "图片或附件"


@dataclass(frozen=True)
class Mark:
    key: str
    title: str
    y: int


@dataclass(frozen=True)
class View:
    bounds: tuple = (0, 0, 0, 0)
    offset: int = 0
    span: int = 0

    @property
    def fraction(self):
        return self.offset / self.span if self.span else 0

    def target(self, mark):
        return min(self.span, max(0, mark.y - 18))

    def current(self, marks):
        if self.span - self.offset < 3:
            return len(marks) - 1
        return max((i for i, mark in enumerate(marks) if self.target(mark) <= self.offset + 6),
                   default=0 if marks else -1)

    def step(self, marks, direction):
        for mark in (marks if direction > 0 else reversed(marks)):
            y = self.target(mark)
            if (y - self.offset) * direction > 6:
                return y
        return self.offset + direction * round(self.bounds[3] * .88)


@dataclass
class Bookmark:
    view: View
    anchor: Mark | None

    @classmethod
    def capture(cls, view, marks):
        return cls(view, next((m for m in reversed(marks) if m.y <= view.offset + 4), None))

    def resolve(self, view, marks):
        if self.view.offset == 0:
            return 0
        if self.view.span - self.view.offset <= 2:
            return view.span
        if abs(self.view.bounds[2] - view.bounds[2]) > 3:
            return round(view.span * self.view.fraction)
        if self.anchor:
            for mark in marks:
                if mark.key == self.anchor.key:
                    return self.view.offset + mark.y - self.anchor.y
        return self.view.offset


class Reader:
    def __init__(self, valid, changed, notice):
        Atspi.set_timeout(250, 700)
        self.valid, self.changed, self.notice = valid, changed, notice
        self.serial = self.epoch = 0
        self.clear()

    def clear(self):
        self.epoch += 1
        self.serial += 1
        self.root = self.content = self.body = self.saved = None
        self.view, self.marks = View(), []
        self.indexing = False
        self.indexed = self.bias = 0

    def measure(self):
        x, y, w, h = rect(self.root)
        _, cy, cw, ch = rect(self.content)
        if min(w, h, cw, ch) <= 0 or self.root.get_child_at_index(0) != self.content:
            raise RuntimeError("detached")
        # Electron reserves the last child for the composer. Its height is
        # part of the scroll range, but we never visit the editor beneath it.
        count = self.root.get_child_count()
        self.body = self.content
        if count > 1:
            last = self.root.get_child_at_index(count - 1)
            if any(c.startswith("footer-") for c in classes(last)):
                h -= min(h, rect(last)[3])
            elif not any(c.startswith("transcriptContent-") for c in classes(self.content)):
                # Some clients expose the turns as siblings without a wrapper.
                self.body = self.root
                _, tail, _, height = rect(last)
                ch = max(ch, tail + height - cy)
        offset = max(0, y - cy)
        self.view = View((x, y, w, h), offset, max(offset, ch - h))
        return self.view

    def poll(self, pid, window):
        try:
            if self.root is None:
                node = find_timeline(pid, window)
                if not node:
                    return
                self.root = node
                self.content = node.get_child_at_index(0)
            old = self.view
            view = self.measure()
            if old.bounds[2] != view.bounds[2] or old.span != view.span:
                self.indexed = 0
        except GONE:
            self.clear()

    def index(self):
        if not self.content or self.indexing or (self.indexed and monotonic() - self.indexed < 2):
            return
        self.indexing = True
        epoch, results = self.epoch, []
        # Yield between short batches so a long transcript cannot monopolize GTK.
        stack = [iter([self.body])]

        def batch():
            if epoch != self.epoch:
                return False
            if not self.valid():
                self.indexing = False
                return False
            try:
                deadline = monotonic() + .009
                while stack and monotonic() < deadline:
                    node = next(stack[-1], None)
                    if node is None:
                        stack.pop()
                        continue
                    if node.get_role() not in CONTAINERS:
                        continue
                    css = classes(node)
                    if css & BUBBLES:
                        y = rect(node)[1] - rect(self.content)[1]
                        results.append(Mark(node.path, prompt(node), y))
                    elif not css & SKIP and len(stack) < 36:
                        flat = flat_prompt(node, self.view.bounds[2]) if not css else None
                        if flat:
                            y = rect(node)[1] - rect(self.content)[1]
                            results.append(Mark(node.path, prompt(flat), y))
                        else:
                            stack.append(children(node))
                if stack:
                    return True
                if self.marks and results and self.marks[0].key != results[0].key:
                    self.saved = None
                self.marks, self.indexed = results, monotonic()
                self.indexing = False
                self.changed()
            except GONE:
                self.clear()
            return False

        if batch():
            GLib.idle_add(batch)

    def move(self, action, value=None, remember=True, transient=False):
        if not self.content or not self.valid():
            return
        try:
            view = self.measure()
            if not view.span:
                return
            if action == "back":
                if not self.saved:
                    self.notice("跳转后可右键返回")
                    return
                target = self.saved.resolve(view, self.marks)
            elif action == "mark":
                mark = next((m for m in self.marks if m.key == value), None)
                if not mark:
                    self.notice("位置已变化，请重试")
                    return
                target = view.target(mark)
            elif action == "step":
                target = view.step(self.marks, value)
            elif action == "seek":
                target = round(view.span * value)
            elif action in ("top", "bottom"):
                target = 0 if action == "top" else view.span
            else:
                return
            target = min(view.span, max(0, target))
            if remember and (target != view.offset or action == "seek"):
                self.saved = Bookmark.capture(view, self.marks)
            self.serial += 1
            serial = self.serial
            at_end = target == view.span
            self._scroll(target)
            if not transient:
                GLib.timeout_add(85, self._verify, serial, target, at_end, 0)
        except GONE:
            self.clear()
            self.notice("位置已变化，请重试")

    def _scroll(self, target):
        # Ask Chromium to clamp the endpoints, including any CSS padding
        # outside the first/last accessible child.
        x = rect(self.content)[0]
        _, top, _, height = self.view.bounds
        if target == 0:
            y = top + 2*height
        elif target == self.view.span:
            y = top - target - 2*height
        else:
            y = top - target - self.bias
        if not self.content.scroll_to_point(Atspi.CoordType.SCREEN, x, y):
            raise RuntimeError("scroll")

    def _verify(self, serial, target, at_end, attempt):
        if serial != self.serial or not self.valid():
            return False
        try:
            view = self.measure()
            target = view.span if at_end else min(target, view.span)
            delta = target - view.offset
            if abs(delta) > 4 and attempt < 2:
                # Chromium may add a scroll-padding inset. Measure it instead
                # of hard-coding a particular font, window size or zoom level.
                if 0 < target < view.span:
                    self.bias = max(-view.bounds[3], min(view.bounds[3], self.bias + delta))
                self._scroll(target)
                GLib.timeout_add(100, self._verify, serial, target, at_end, attempt + 1)
            elif abs(delta) > 12:
                self.notice("位置已变化，请重试")
            self.changed()
        except GONE:
            self.clear()
        return False
