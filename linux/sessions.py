"""Read the same account-scoped desktop metadata as sessions.cpp. No transcript files."""
from __future__ import annotations

import hashlib
import json
import os
import re
import sqlite3
import tempfile
import time
from contextlib import closing, contextmanager
from dataclasses import dataclass, field
from pathlib import Path
from urllib.parse import quote

ID = re.compile(r"[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}")
ROUTE = re.compile(r"(?:/local/|/threads/|codex://threads/)(" + ID.pattern + r")(?:/|[?#].*)?")
WAITING = {"waitingForInput", "waitingForApproval", "waitingOnApproval", "waitingOnUserInput"}


def excerpt(text, limit=96):
    clean = re.sub(r"[\u202a-\u202e\u2066-\u2069]", "", text)
    clean = re.sub(r"[\s\x00-\x1f\u200b\ufeff]+", " ", clean).strip()
    return clean if len(clean) <= limit else clean[:limit].rstrip() + "…"


def folder(path):
    if (not isinstance(path, str) or not path.startswith("/") or "//" in path
            or any(part in (".", "..") for part in path.split("/"))
            or any(ord(ch) < 32 for ch in path) or len(path) > 4096):
        return ""
    return path.rstrip("/")


def link(thread_id, root=None):
    if not ID.fullmatch(thread_id):
        return ""
    if root is None:
        return "codex://threads/" + thread_id
    path = folder(root)
    return "codex://threads/new?path=" + quote(path, safe="") if path else ""


def duration(seconds):
    if seconds < 60:
        return "刚刚"
    if seconds < 3600:
        return f"{seconds // 60} 分钟"
    if seconds < 86400:
        return f"{seconds // 3600} 小时"
    return f"{seconds // 86400} 天"


@dataclass(frozen=True)
class Project:
    key: str
    name: str
    roots: tuple[str, ...]


@dataclass(frozen=True)
class Folder:
    key: str = ""
    name: str = "独立对话"
    root: str = ""
    native: bool = False
    custom: bool = False


@dataclass
class Chat:
    id: str
    title: str
    phase: str
    start: int
    end: int
    updated: int
    visited: int
    unread: bool
    folder: Folder = Folder()

    @property
    def live(self):
        return self.phase in ("active", "waiting")

    def recent(self, now):
        return (not self.live and self.phase != "recent" and self.end > 0
                and -60 <= now - self.end <= 1800)

    def label(self, now):
        if self.phase == "waiting":
            return "待确认"
        if self.live:
            return "运行中" if now - self.start < 60 else "已运行 " + duration(now - self.start)
        if self.recent(now):
            if self.phase == "failed":
                return "运行失败"
            if self.phase == "stopped":
                return "已停止"
            return "刚刚完成" if now - self.end < 60 else duration(now - self.end) + "前完成"
        age = now - max(self.visited, self.updated)
        return "刚刚" if age < 60 else duration(age) + "前"


@dataclass
class Deck:
    owner: tuple = ()
    route: str = ""
    now: int = 0
    rows: list[Chat] = field(default_factory=list)
    projects: list[Project] = field(default_factory=list)
    current: str = ""
    previous: str = ""
    error: int = 0

    def get(self, key):
        return next((item for item in self.rows if item.id == key), None)

    @property
    def active(self):
        return sum(item.live for item in self.rows)

    @property
    def shortcut(self):
        other = [item.id for item in self.rows if item.live and item.id != self.current]
        return other[0] if len(other) == 1 else ""

    @property
    def context(self):
        return self.owner, self.route

    def prioritize(self, previous):
        if self.get(previous) and previous != self.current:
            self.previous = previous
        else:
            options = [x for x in self.rows if x.visited and x.id != self.current]
            self.previous = max(options, key=lambda x: x.visited).id if options else ""

        def rank(x):
            if x.live:
                return (int(x.phase != "waiting"), x.id == self.current, -x.start, x.id)
            group = (2 if x.id == self.previous else 3 if x.recent(self.now) and x.unread
                     else 4 if x.recent(self.now) else 5 if x.id == self.current else 6)
            return group, False, -max(x.visited, x.updated, x.end), x.id

        self.rows.sort(key=rank)
        old = next((i for i, x in enumerate(self.rows) if rank(x)[0] == 6), len(self.rows))
        del self.rows[old + 4:]


class Trail:
    def __init__(self):
        self.owner = ()
        self.last = self.previous = ""

    def update(self, deck):
        if deck.owner != self.owner:
            self.owner, self.last, self.previous = deck.owner, "", ""
        if deck.current and deck.current != self.last:
            self.previous, self.last = self.last, deck.current
        deck.prioritize(self.previous if deck.current else self.last)


def classify(status, start, end, updated, now, writer):
    if status == "failed":
        return "failed"
    if status in ("interrupted", "cancelled"):
        return "stopped"
    if status == "completed" or end:
        return "done"
    if not 0 < start <= now + 120 or (not writer and now - max(start, updated) > 1200):
        return "recent"
    if status in WAITING:
        return "waiting"
    return "active" if status == "inProgress" else "recent"


def resolve(projects, assigned, cwd, detached, choice):
    local = not assigned and bool(choice)
    key = assigned or choice
    path = folder(cwd)
    matches = [(len(root), p.key) for p in projects.values() for root in p.roots
               if path == root or path.startswith(root + "/")]
    if not key and not detached and matches:
        longest = max(size for size, _ in matches)
        keys = {k for size, k in matches if size == longest}
        if len(keys) == 1:
            key = keys.pop()
    project = projects.get(key)
    if not project:
        return Folder(name="项目不可用" if assigned else "独立对话",
                      native=bool(assigned), custom=local)
    root = max((r for r in project.roots if path == r or path.startswith(r + "/")),
               key=len, default=project.roots[0] if project.roots else "")
    return Folder(key, project.name, root, bool(assigned), local)


@contextmanager
def database(path):
    with closing(sqlite3.connect(path.as_uri() + "?mode=ro", uri=True, timeout=0.07)) as db:
        db.executescript("PRAGMA query_only=ON; PRAGMA trusted_schema=OFF;"
                         "PRAGMA temp_store=MEMORY; BEGIN;")
        yield db


def setting(db, key, default, scope="global"):
    row = db.execute("SELECT value FROM settings WHERE scope=? AND key=?", (scope, key)).fetchone()
    return json.loads(row[0]) if row else default


def account(db):
    token = setting(db, "electron-renderer-content-owner", "")
    if not isinstance(token, str) or not token:
        raise ValueError("owner")
    scope = "electron-owner-atoms:" + token
    workspace = setting(db, "electron:last-switched-workspace", {}, scope)
    owner = (scope, workspace["accountId"], workspace["userId"])
    if not all(isinstance(s, str) and s for s in owner):
        raise ValueError("workspace")
    route = setting(db, "desktop-last-route-v1", "", scope)
    if isinstance(route, dict):
        route = route.get("route", "")
    return owner, route or ""


THREADS = """
    SELECT t.id, substr(coalesce(nullif(trim(t.name),''),t.title,''),1,150), t.cwd,
           coalesce(t.updated_at_ms/1000,t.updated_at), rr.first_unread_turn IS NOT NULL
    FROM threads t LEFT JOIN thread_read_receipts rr ON rr.thread_id=t.id
    WHERE t.archived=0 AND t.creator_account_id=? AND t.creator_user_id=?
      AND t.source='vscode' AND t.thread_source IN ('user','agent_created_thread')
      AND t.attached_thread_parent_id IS NULL AND t.agent_path IS NULL
      AND (t.originator IS NULL OR t.originator IN ('Codex Desktop','codex_work_desktop'))
"""
LATEST = """SELECT status,started_at,completed_at FROM thread_turns
            WHERE thread_id=? ORDER BY rollout_ordinal DESC LIMIT 1"""
DATA_ERRORS = (OSError, sqlite3.Error, TypeError, ValueError, KeyError, AttributeError, OverflowError)


class Store:
    def __init__(self, home, preferences):
        self.home, self.preferences = home, preferences

    def preference(self, owner, key):
        name = hashlib.sha256("\0".join((*owner, key)).encode()).hexdigest()
        return self.preferences / (name + ".pref")

    def choice(self, owner, key):
        path = self.preference(owner, key)
        try:
            if not path.is_symlink() and path.is_file() and path.stat().st_size <= 4096:
                return path.read_text(encoding="utf-8")
        except (OSError, UnicodeError):
            pass
        return ""

    def save(self, deck, chat, key):
        if (not deck.owner or deck.get(chat.id) is not chat or chat.folder.native
                or not self.preferences.is_absolute()):
            return False
        target = self.preference(deck.owner, chat.id)
        if not key and chat.folder.custom:
            target.unlink(missing_ok=True)
            return True
        if not key or not any(p.key == key for p in deck.projects):
            return False
        self.preferences.mkdir(mode=0o700, parents=True, exist_ok=True)
        with tempfile.NamedTemporaryFile(dir=self.preferences, delete=False) as tmp:
            try:
                tmp.write(key.encode())
                tmp.flush()
                os.replace(tmp.name, target)
            finally:
                Path(tmp.name).unlink(missing_ok=True)
        return True

    def context(self):
        try:
            with database(self.home / ".codex-global-state.sqlite") as db:
                return account(db)
        except DATA_ERRORS:
            return None

    def read(self, now=None):
        try:
            with (database(self.home / ".codex-global-state.sqlite") as db,
                  database(self.home / "state_5.sqlite") as state,
                  database(self.home / "thread_history_1.sqlite") as history):
                return self._read(db, state, history, int(time.time()) if now is None else now)
        except DATA_ERRORS:
            return Deck(error=1)

    def _read(self, db, state, history, now):
        owner, route = account(db)
        deck = Deck(owner, route, now)
        projects = {}
        for key, item in setting(db, "local-projects", {}).items():
            roots = tuple(filter(None, map(folder, item.get("rootPaths", []))))
            projects[key] = Project(key, excerpt(item.get("name") or "未命名项目", 40), roots)
        assignments = setting(db, "thread-project-assignments", {})
        loose = set(setting(db, "projectless-thread-ids", []))
        visits = {}
        for key, ts in setting(db, "thread-user-activity-times-v1", {}, owner[0]).items():
            try:
                host, thread = json.loads(key)
                if host == "local" and 0 < ts // 1000 <= now + 60:
                    visits[thread] = ts // 1000
            except (ValueError, TypeError):
                continue
        last = {}
        for key, title, cwd, updated, unread in state.execute(THREADS, owner[1:]):
            if not ID.fullmatch(key):
                continue
            turn = history.execute(LATEST, (key,)).fetchone()
            if not turn:
                continue
            status, start, end = turn
            start, end, updated = start or 0, end or 0, updated or 0
            stale = now - max(start, updated) > 1200
            writer = stale and not end and (self.home / "thread-writer-locks" / (key + ".lock")).is_file()
            phase = classify(status, start, end, updated, now, writer)
            if phase == "recent" and stale:
                continue
            data = assignments.get(key, {})
            assigned = data.get("projectId") if data.get("projectKind") == "local" else ""
            choice = "" if assigned else self.choice(owner, key)
            project = resolve(projects, assigned, cwd, key in loose, choice)
            visited = visits.get(key, 0)
            last[project.key] = max(last.get(project.key, 0), updated, visited)
            deck.rows.append(Chat(key, excerpt(title, 105) or "未命名对话", phase,
                                  start, end, updated, visited, bool(unread), project))
        deck.projects = sorted((p for p in projects.values() if p.roots),
                               key=lambda p: (-last.get(p.key, 0), p.name, p.key))
        match = ROUTE.fullmatch(route)
        if match and deck.get(match[1]):
            deck.current = match[1]
        return deck
