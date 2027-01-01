"""Vibe Machine public song protocol, v1. No public admin routes."""
import hashlib
import ipaddress
import os
import re
import secrets
import sqlite3
import subprocess
import sys
import tempfile
import threading
import time
from contextlib import closing
from http import HTTPStatus
from pathlib import Path

DB = os.getenv("SONG_DB", "/data/library.sqlite")
CHECK = os.getenv("SONG_CHECK", "/app/vm-check")
LIMIT = 16 * 1024 * 1024
CAPACITY = 1024 * 1024 * 1024
ROOT = "/v1/songs"
lock = threading.Lock()
buckets = {}


def init():
    with closing(sqlite3.connect(DB)) as db:
        db.executescript("""
            CREATE TABLE IF NOT EXISTS songs (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                digest TEXT UNIQUE NOT NULL, title TEXT NOT NULL, bpm INTEGER NOT NULL,
                bytes INTEGER NOT NULL, body BLOB NOT NULL,
                added INTEGER DEFAULT (unixepoch()));
            CREATE TABLE IF NOT EXISTS blocked (digest TEXT PRIMARY KEY);
        """)
        # Existing seed entries have no device owner and remain operator-managed.
        if "owner" not in {row[1] for row in db.execute("PRAGMA table_info(songs)")}:
            db.execute("ALTER TABLE songs ADD COLUMN owner TEXT")


def allowed(address, upload):
    # The gateway replaces this header. Never retain client IPs on disk.
    try:
        addr = ipaddress.ip_address(address)
        key = str(addr if addr.version == 4 else ipaddress.ip_network(f"{addr}/64", strict=False))
    except ValueError:
        key = "unknown"
    now = time.monotonic()
    with lock:
        for k, (start, _) in list(buckets.items()):
            if now - start >= (600 if k[1] else 60):
                del buckets[k]
        if len(buckets) >= 4096 and (key, upload) not in buckets:
            return False
        bucket = buckets.setdefault((key, upload), [now, 0])
        bucket[1] += 1
        return bucket[1] <= (6 if upload else 120)


def checked(body):
    with tempfile.TemporaryDirectory() as folder:
        Path(folder, "song.vmx").write_bytes(body)
        try:
            result = subprocess.run([CHECK, "check", "song.vmx"], cwd=folder,
                                    capture_output=True, timeout=6, check=True)
        except (subprocess.CalledProcessError, subprocess.TimeoutExpired):
            return None
        match = re.fullmatch(rb"([0-9]{2,3})\t([A-Z0-9 -]{1,16})\n", result.stdout)
        if match:
            return int(match[1]), match[2].decode("ascii")
    return None


def publish(db, body):
    metadata = checked(body)
    if metadata is None:
        return 422, b"invalid song\n"
    bpm, title = metadata
    digest = hashlib.sha256(body).hexdigest()
    with db:
        db.execute("BEGIN IMMEDIATE")
        if db.execute("SELECT 1 FROM blocked WHERE digest=?", (digest,)).fetchone():
            return 403, b"removed\n"
        old = db.execute("SELECT id FROM songs WHERE digest=?", (digest,)).fetchone()
        if old:
            return 200, f"{old[0]}\n".encode()
        count, used = db.execute("SELECT count(*), coalesce(sum(bytes),0) FROM songs").fetchone()
        if count >= 10000 or used + len(body) > CAPACITY:
            return 507, b"full\n"
        token = secrets.token_hex(32)
        owner = hashlib.sha256(token.encode()).hexdigest()
        new_id = db.execute("INSERT INTO songs(digest,title,bpm,bytes,body,owner) VALUES(?,?,?,?,?,?)",
                            (digest, title, bpm, len(body), body, owner)).lastrowid
        # Only the initial publisher receives the removal key, never a duplicate.
        return 201, f"{new_id}\t{token}\n".encode()


def route(db, env):
    method = env["REQUEST_METHOD"]
    path = env["PATH_INFO"]
    query = env.get("QUERY_STRING", "")
    if not allowed(env.get("HTTP_X_VM_CLIENT", ""), method == "POST"):
        return 429, b"slow down\n"
    if method == "GET" and path == ROOT:
        m = re.fullmatch(r"(?:offset=([0-9]{1,5}))?", query)
        if not m:
            return 400, b"bad offset\n"
        rows = db.execute("SELECT id,bpm,bytes,title FROM songs ORDER BY id DESC LIMIT 6 OFFSET ?",
                          (int(m[1] or 0),))
        # Five visible rows plus one for the Next button.
        return 200, ("VMS1\n" + "".join("%d\t%d\t%d\t%s\n" % row for row in rows)).encode("ascii")
    if method == "GET" and not query and (m := re.fullmatch(ROOT + r"/([1-9][0-9]{0,8})", path)):
        row = db.execute("SELECT body FROM songs WHERE id=?", (int(m[1]),)).fetchone()
        if row:
            return 200, row[0]
    if method == "POST" and not query and (m := re.fullmatch(ROOT + r"/([1-9][0-9]{0,8})/unpublish", path)):
        if env.get("CONTENT_TYPE") != "application/octet-stream" or env.get("CONTENT_LENGTH") != "64":
            return 400, b"invalid request\n"
        token = env["wsgi.input"].read(64)
        key = hashlib.sha256(token).hexdigest()
        with db:
            removed = db.execute("DELETE FROM songs WHERE id=? AND owner=?", (int(m[1]), key)).rowcount
        return (200, b"removed\n") if removed else (403, b"not owned\n")
    if method == "POST" and path == ROOT and not query:
        if env.get("CONTENT_TYPE") != "application/octet-stream":
            return 415, b"expected VMX1\n"
        size = env.get("CONTENT_LENGTH", "")
        if not re.fullmatch(r"[0-9]{1,8}", size) or not 112 <= int(size) <= LIMIT:
            return 413, b"bad size\n"
        data = env["wsgi.input"].read(int(size))
        if len(data) != int(size):
            return 400, b"incomplete\n"
        return publish(db, data)
    return 404, b"not found\n"


def app(env, start_response):
    with closing(sqlite3.connect(DB)) as db:
        status, body = route(db, env)
    start_response(f"{status} {HTTPStatus(status).phrase}", [
        ("Content-Type", "application/octet-stream"), ("Content-Length", str(len(body))),
        ("X-Content-Type-Options", "nosniff"), ("Cache-Control", "no-store")])
    return [body]


if __name__ == "__main__":
    init()
    if len(sys.argv) == 3 and sys.argv[1] == "remove":
        # Local operator only. Block replays of this exact bundle.
        with closing(sqlite3.connect(DB)) as db, db:
            key = (int(sys.argv[2]),)
            db.execute("INSERT OR IGNORE INTO blocked SELECT digest FROM songs WHERE id=?", key)
            print(db.execute("DELETE FROM songs WHERE id=?", key).rowcount, "removed")
    elif len(sys.argv) == 1:
        from waitress import serve
        serve(app, listen="0.0.0.0:8000", threads=3, connection_limit=24,
              max_request_body_size=LIMIT + 1, max_request_header_size=16384,
              channel_timeout=30, cleanup_interval=5, expose_tracebacks=False)
    else:
        raise SystemExit("usage: server.py [remove ID]")
