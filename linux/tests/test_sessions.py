"""Fixtures contain no real threads or credentials. Run from linux/."""
import json
import sqlite3
import tempfile
import unittest
from contextlib import closing
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

from desktop import validate
from reader import Bookmark, Mark, View
from sessions import (
    Deck,
    Project,
    Store,
    Trail,
    classify,
    database,
    excerpt,
    folder,
    link,
    resolve,
)

NOW = 100000
SCOPE = "electron-owner-atoms:sample"


def tid(i):
    return f"00000000-0000-7000-8000-{i:012x}"


def make_db(path, sql, rows=()):
    with closing(sqlite3.connect(path)) as db:
        db.executescript(sql)
        for statement, data in rows:
            db.executemany(statement, data)
        db.commit()


def fixture(home):
    settings = [
        ("global", "electron-renderer-content-owner", "sample"),
        (SCOPE, "electron:last-switched-workspace", {"accountId": "a", "userId": "u"}),
        (SCOPE, "desktop-last-route-v1", {"route": "/local/" + tid(1)}),
        (SCOPE, "thread-user-activity-times-v1", {json.dumps(["local", tid(4)]): NOW*1000}),
        ("global", "local-projects", {"demo": {"name": "演示", "rootPaths": ["/work", "/work/sub"]}}),
        ("global", "projectless-thread-ids", [tid(2)]),
        ("global", "thread-project-assignments", {tid(1): {"projectKind": "local", "projectId": "demo"}})
    ]
    make_db(home/".codex-global-state.sqlite", "CREATE TABLE settings(scope,key,value)",
            [("INSERT INTO settings VALUES(?,?,?)", [(s, k, json.dumps(v)) for s, k, v in settings])])
    make_db(home/"state_5.sqlite", """
        CREATE TABLE threads(id PRIMARY KEY, name, title, cwd DEFAULT '/work/sub/a', updated_at_ms,
           updated_at DEFAULT 99000, archived DEFAULT 0, creator_account_id DEFAULT 'a',
           creator_user_id DEFAULT 'u', source DEFAULT 'vscode', thread_source DEFAULT 'user',
           attached_thread_parent_id, agent_path, originator DEFAULT 'Codex Desktop');
        CREATE TABLE thread_read_receipts(thread_id PRIMARY KEY,first_unread_turn);
    """, [("INSERT INTO threads(id,name,title) VALUES(?,?,?)",
           [(tid(i), "示例" if i == 1 else "", f"会话 {i}") for i in range(1, 361)])])
    with closing(sqlite3.connect(home/"state_5.sqlite")) as db:
        for i, change in enumerate(["archived=1", "creator_account_id='other'", "creator_user_id='other'",
                                    "source='cli'", "thread_source='automation'", "agent_path='/child'",
                                    "attached_thread_parent_id='p'", "originator='other'"], 5):
            db.execute("UPDATE threads SET "+change+" WHERE id=?", (tid(i),))
        db.execute("INSERT INTO thread_read_receipts VALUES(?,1)", (tid(3),))
        db.commit()
    make_db(home/"thread_history_1.sqlite", """
        CREATE TABLE thread_turns(thread_id,rollout_ordinal,status,started_at,completed_at,
            PRIMARY KEY(thread_id,rollout_ordinal));
    """, [("INSERT INTO thread_turns VALUES(?,?,?,?,?)",
           [(tid(i), 1, "inProgress", NOW-100, None) for i in range(1, 361)] +
           [(tid(2), 2, "waitingOnApproval", NOW-60, None),
            (tid(3), 2, "completed", NOW-50, NOW-5)] +
           [(tid(i), 2, "completed", NOW-9000, NOW-8000) for i in range(4, 51)])])


class Sessions(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.home = Path(temp.name)
        self.store = Store(self.home, self.home/"prefs")
        fixture(self.home)

    def test_account_scope_priority_and_no_running_limit(self):
        deck = self.store.read(NOW)
        self.assertEqual(deck.error, 0)
        self.assertEqual(len(deck.rows), 352)
        for i in range(5, 13):
            self.assertIsNone(deck.get(tid(i)))
        self.assertEqual(deck.get(tid(1)).title, "示例")
        self.assertEqual(deck.get(tid(2)).phase, "waiting")
        self.assertTrue(deck.get(tid(3)).unread)
        Trail().update(deck)
        self.assertEqual((deck.current, deck.previous), (tid(1), tid(4)))
        self.assertEqual(deck.rows[0].id, tid(2))
        self.assertEqual(deck.active, 312)
        self.assertEqual(len(deck.rows), 318)
        self.assertFalse(deck.shortcut)
        self.assertEqual(deck.context, self.store.context())

    def test_shortcut_and_trail(self):
        trail = Trail()
        deck = self.store.read(NOW)
        deck.rows = deck.rows[:4]
        trail.update(deck)
        self.assertEqual(deck.shortcut, tid(2))
        deck.current = tid(2)
        trail.update(deck)
        self.assertEqual((deck.shortcut, deck.previous), (tid(1), tid(1)))
        trail.update(Deck())
        trail.update(deck)
        self.assertEqual(deck.previous, tid(4))

    def test_preferences_are_local_and_scoped(self):
        deck = self.store.read(NOW)
        self.assertEqual(deck.get(tid(1)).folder.root, "/work/sub")
        self.assertFalse(self.store.save(deck, deck.get(tid(1)), "demo"))
        chat = deck.get(tid(2))
        self.assertFalse(chat.folder.root)
        self.assertFalse(self.store.save(deck, chat, "missing"))
        self.assertTrue(self.store.save(deck, chat, "demo"))
        self.assertFalse(self.store.choice(("another",), chat.id))
        self.assertEqual(self.store.preference(deck.owner, chat.id).stat().st_mode & 0o777, 0o600)
        fresh = self.store.read(NOW)
        self.assertTrue(fresh.get(chat.id).folder.custom)
        self.assertEqual(fresh.get(chat.id).folder.root, "/work/sub")
        self.assertTrue(self.store.save(fresh, fresh.get(chat.id), ""))
        self.assertFalse(self.store.read(NOW).get(chat.id).folder.root)

    def test_recheck_intents(self):
        old, fresh = self.store.read(NOW), self.store.read(NOW)
        self.assertTrue(validate(old, fresh, "open", tid(2), ""))
        self.assertFalse(validate(old, fresh, "open", tid(1), ""))
        self.assertTrue(validate(old, fresh, "new", tid(1), ""))
        self.assertTrue(validate(old, fresh, "assign", tid(2), "demo"))
        self.assertFalse(validate(old, fresh, "assign", tid(1), "demo"))
        fresh.get(tid(1)).folder = fresh.get(tid(2)).folder
        self.assertFalse(validate(old, fresh, "new", tid(1), ""))
        fresh.route = "/other"
        self.assertFalse(validate(old, fresh, "open", tid(2), ""))
        fresh.route, fresh.owner = old.route, ("different",)
        self.assertFalse(validate(old, fresh, "open", tid(2), ""))

    def test_fail_closed(self):
        path = self.home/".codex-global-state.sqlite"
        with database(path) as db, self.assertRaises(sqlite3.OperationalError):
            db.execute("DELETE FROM settings")
        with closing(sqlite3.connect(path)) as db:
            db.execute("DELETE FROM settings WHERE key='electron:last-switched-workspace'")
            db.commit()
        self.assertFalse(self.store.read(NOW).rows)
        self.assertIsNone(self.store.context())
        self.assertTrue(self.store.read(NOW).error)

    def test_invalid_route_is_not_a_target(self):
        with closing(sqlite3.connect(self.home/".codex-global-state.sqlite")) as db:
            db.execute("UPDATE settings SET value=? WHERE key='desktop-last-route-v1'",
                       (json.dumps("/local/"+tid(1)+"/extra"),))
            db.commit()
        self.assertFalse(self.store.read(NOW).current)


class Rules(unittest.TestCase):
    def test_folders(self):
        roots = {"a": Project("a", "A", ("/proj", "/proj/child"))}
        self.assertEqual(resolve(roots, "", "/proj/child/sub", False, "").root, "/proj/child")
        self.assertFalse(resolve(roots, "", "/project", False, "").root)
        self.assertFalse(resolve(roots, "", "/proj", True, "").root)
        self.assertFalse(resolve(roots, "gone", "/proj", False, "a").root)
        self.assertEqual(resolve(roots, "a", "/tmp/worktree", False, "").root, "/proj")
        roots["b"] = Project("b", "B", ("/proj",))
        self.assertFalse(resolve(roots, "", "/proj", False, "").root)

    def test_links(self):
        for unsafe in ("", "/", "//host/path", "../x", "/a/../b", "https://host", "/x\n"):
            self.assertFalse(folder(unsafe))
            self.assertFalse(link(tid(1), unsafe))
        self.assertFalse(link(tid(1)+"?prompt=bad"))
        self.assertEqual(link(tid(2)), "codex://threads/"+tid(2))
        value = "/项目/space + #?&prompt=oops%"
        uri = urlsplit(link(tid(1), value))
        self.assertEqual((uri.scheme, uri.netloc, uri.path, uri.fragment), ("codex", "threads", "/new", ""))
        self.assertEqual(parse_qs(uri.query), {"path": [value]})
        self.assertEqual(excerpt(" a\u200b\u202eb\n\t"), "a b")

    def test_stale_and_waiting(self):
        self.assertEqual(classify("inProgress", 1, 0, 2, NOW, False), "recent")
        self.assertEqual(classify("inProgress", 1, 0, 2, NOW, True), "active")
        self.assertEqual(classify("waitingForInput", NOW, 0, NOW, NOW, False), "waiting")
        self.assertEqual(classify("inProgress", NOW+900, 0, NOW, NOW, True), "recent")

    def test_bookmark_and_steps(self):
        view = View((0, 0, 800, 600), 345, 1800)
        marks = [Mark(str(i), "相同标题", i*300) for i in range(6)]
        self.assertEqual(view.step(marks, 1), 582)
        self.assertEqual(view.step(marks, -1), 282)
        saved = Bookmark.capture(view, marks)
        self.assertEqual(saved.resolve(view, [Mark("1", "相同标题", 400)]), 445)
        self.assertEqual(saved.resolve(View((0, 0, 600, 600), 0, 3600), marks), 690)


if __name__ == "__main__":
    unittest.main()
