"""Real X11 clicks on a synthetic deck, plus optional AT-SPI tests against tests/window.js."""
import os
import subprocess
import sys
from pathlib import Path
from time import monotonic
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from overlay import Overlay
from reader import Atspi, GLib, Mark, Reader, View, children, rect
from sessions import Chat, Deck, Folder, Project


def pump(ms):
    loop = GLib.MainLoop()
    GLib.timeout_add(ms, loop.quit)
    loop.run()


def wait_for(fn, timeout=5):
    stop = monotonic()+timeout
    while monotonic() < stop:
        result = fn()
        if result:
            return result
        pump(40)
    raise AssertionError(f"Timeout: {fn.__name__}")


def gestures():
    calls = []
    deck = Deck(("demo",), "/local/1", 9000, current="1", previous="3")
    deck.projects = [Project(str(i), f"演示 {i}", (f"/demo/{i}",)) for i in range(12)]
    for i in range(1, 12):
        deck.rows.append(Chat(str(i), f"模拟 {i}", "active" if i < 3 else "done",
                              8123, 0 if i < 3 else 8990, 8920, 0, False,
                              Folder("0", "演示", "/demo/0") if i == 1 else Folder()))
    reader = SimpleNamespace(marks=[Mark(str(i), "提问", i*500) for i in range(12)],
                             view=View((0, 0, 810, 850), 0, 6500), epoch=1, saved=True,
                             indexing=False, index=lambda: None,
                             move=lambda *a, **kw: calls.append((a, kw)))
    controller = SimpleNamespace(deck=deck, reader=reader, valid=lambda: True,
                                 dispatch=lambda *a: calls.append(a))
    ui = Overlay(controller)
    ui.position(reader.view.bounds, 1)
    timer = GLib.timeout_add(35, lambda: ui.hover(monotonic()) or True)
    pump(180)

    def mouse(*args):
        subprocess.run(["xdotool", *map(str, args)], check=True)
        pump(75)

    def point(kind, key="", hover=False):
        box = next((rect for rect, hit in ui.painter.hits if hit == (kind, key)), None)
        assert box, (kind, key, ui.panel, ui.start)
        x, y, w, h = box
        mouse("mousemove", ui.geometry[0]+x+w//2, ui.geometry[1]+y+h//2)
        if hover:
            pump(210)

    def click(kind, key="", button=1):
        point(kind, key)
        mouse("click", button)

    point("badge", hover=True)
    assert ui.panel == "chats"
    click("badge")
    assert calls.pop() == ("open", "2")
    click("badge", button=2)
    assert calls.pop() == ("new", "1")
    click("badge", button=3)
    assert calls.pop() == ("open", "3")
    mouse("mousemove", 10, 10)
    point("badge", hover=True)
    click("project", "2")
    assert ui.panel == "projects"
    click("choose", "1")
    assert calls.pop() == ("assign", "2", "1")
    click("project", "1")
    assert calls.pop() == ("new", "1")
    point("index", hover=True)
    assert ui.panel == "marks"
    point("thumb")
    mouse("mousedown", 1)
    mouse("mousemove_relative", 0, 200)
    mouse("mouseup", 1)
    assert ui.start == 5
    click("mark", "6")
    assert calls.pop()[0] == ("mark", "6")
    click("top")
    assert calls.pop()[0][0] == "top"
    click("bottom")
    assert calls.pop()[0][0] == "bottom"
    click("index", button=3)
    assert calls.pop()[0] == ("back", None)
    click("index", button=5)
    assert calls.pop()[0] == ("step", 1)
    point("index")
    mouse("mousedown", 1)
    mouse("mousemove_relative", 0, 100)
    mouse("mouseup", 1)
    (action, pct), flags = calls.pop()
    assert action == "seek" and .4 < pct < .5 and not flags["remember"]
    assert calls.pop()[1] == {"remember": True, "transient": True}
    point("badge")
    mouse("mousedown", 1)
    deck.route = "/changed"
    mouse("mouseup", 1)
    assert not calls
    GLib.source_remove(timer)
    ui.destroy()
    print("PASS pointer gestures and stale press guard", flush=True)


def electron(binary, scratch, mode):
    scratch.mkdir()
    fixture = Path(__file__).resolve().parents[2]/"tests/window.js"
    proc = subprocess.Popen([binary, fixture, scratch, mode])
    notices = []
    reader = Reader(lambda: proc.poll() is None, lambda: None, notices.append)

    def state():
        return (scratch/"state.txt").read_text().split()

    def locate():
        for app in children(Atspi.get_desktop(0)):
            if app.get_process_id() == proc.pid and app.get_child_count():
                return rect(app.get_child_at_index(0))

    def seek(kind, value=None):
        reader.move(kind, value)
        pump(420)
        result = state()
        assert result[3:5] == ["0", "true"], "Sidebar or draft changed"
        assert not notices, notices
        return float(result[0])

    try:
        wait_for(lambda: (scratch/"state.txt").is_file(), 10)
        frame = wait_for(locate)
        pump(360)
        initial = state()
        for _ in range(8):
            reader.poll(proc.pid, frame)
            pump(100)
            if reader.view.span:
                break
        if mode in ("empty", "unknown"):
            assert not reader.view.span, mode
            return
        reader.index()
        wait_for(lambda: not reader.indexing, 12)
        marks = reader.marks
        assert len(marks) == len(initial)-5 > 0, (mode, len(marks))
        assert all(m.title != "图片或附件" for m in marks)
        assert len({m.key for m in marks}) == len(marks)
        assert seek("top") < 2
        if float(initial[0]) > 0:
            assert abs(seek("back")-float(initial[0])) < 4
        end = float(initial[1])-float(initial[2])
        assert abs(seek("bottom")-end) < 4
        assert abs(seek("seek", .5)-end/2) < end*.04
        if len(marks) > 4:
            y = seek("mark", marks[3].key)
            assert abs(y-float(initial[8])) < 26
            assert seek("step", -1) < y
        (scratch/"cmd.txt").write_text("switch")
        pump(360)
        reader.poll(proc.pid, frame)
        assert not reader.saved, "Bookmark survived a document replacement"
    finally:
        (scratch/"cmd.txt").write_text("quit")
        proc.wait(timeout=5)


if __name__ == "__main__":
    tmp = Path(sys.argv[1])
    if str(tmp) != os.getenv("XDG_RUNTIME_DIR") or not tmp.name.startswith("tmp."):
        raise SystemExit("Use tests/check.sh in an isolated Xvfb session")
    gestures()
    if len(sys.argv) > 2:
        cases = sys.argv[3:] or ("regular", "lazy-flat", "single", "many", "repeat",
                                 "unknown", "empty", "flat-many", "zoom", "zoom-flat")
        for number, case in enumerate(cases):
            electron(sys.argv[2], tmp/str(number), case)
            print("PASS", case, flush=True)
