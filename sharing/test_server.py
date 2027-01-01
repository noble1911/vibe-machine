"""Offline integration test. Never contacts the live catalogue."""
import io
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

import server

BUILD = Path(__file__).resolve().parents[1] / "tests" / "build"


def request(tail="", data=None, client="127.0.0.1"):
    result = []
    path, _, query = (server.ROOT + tail).partition("?")
    env = {"PATH_INFO": path, "QUERY_STRING": query, "HTTP_X_VM_CLIENT": client,
           "REQUEST_METHOD": "GET" if data is None else "POST",
           "CONTENT_TYPE": "application/octet-stream", "CONTENT_LENGTH": str(len(data or b"")),
           "wsgi.input": io.BytesIO(data or b"")}
    body = b"".join(server.app(env, lambda status, headers: result.append(int(status.split()[0]))))
    return result[0], body


class Songs(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.base = Path(temp.name)
        server.DB = str(self.base / "test.db")
        server.CHECK = str(BUILD / "vm-check")
        server.buckets.clear()
        server.init()
        self.song = (fixtures / "sent.vmx").read_bytes()

    def test_publish_and_unpublish(self):
        status, receipt = request(data=self.song)
        self.assertEqual(status, 201)
        number, key = receipt.strip().split(b"\t")
        self.assertEqual((number, len(key)), (b"1", 64))
        self.assertEqual(request(data=self.song), (200, b"1\n"))
        self.assertEqual(request(), (200, f"VMS1\n1\t123\t{len(self.song)}\tSELECTED\n".encode()))
        self.assertNotIn(b"NEVER SEND", self.song)
        self.assertNotIn(b"PRIVATE", self.song)
        self.assertNotIn(key, Path(server.DB).read_bytes())
        self.assertEqual(request("/1/unpublish", b"0"*64)[0], 403)
        self.assertEqual(request("/1"), (200, self.song))
        self.assertEqual(request("/1/unpublish", key)[0], 200)
        self.assertEqual(request("/1")[0], 404)
        self.assertEqual(request(), (200, b"VMS1\n"))
        self.assertEqual(request(data=self.song)[1].split(b"\t")[0], b"2")
        self.assertEqual(request("/2/unpublish", key)[0], 403)

    def test_invalid(self):
        b = self.song
        for data in (b[:-2], b + b"!", b"BAD!" + b[4:], b[:4] + b"\xff"*4 + b[8:],
                     b[:150] + bytes([b[150] ^ 1]) + b[151:], b.replace(b"RIFF", b"junk", 1)):
            self.assertEqual(request(data=data)[0], 422)
        self.assertEqual(request(data=b)[0], 429)
        self.assertEqual(request(), (200, b"VMS1\n"))
        self.assertEqual(request("?offset=-1")[0], 400)

    def test_pages_and_removal(self):
        for i in range(7):
            data = self.song[:-1] + bytes([i])
            self.assertEqual(request(data=data, client=f"192.0.2.{i}")[0], 201)
        self.assertEqual(len(request()[1].splitlines()), 7)
        self.assertEqual(len(request("?offset=5")[1].splitlines()), 3)
        subprocess.run(["python3", "-B", server.__file__, "remove", "7"], check=True,
                       env=dict(os.environ, SONG_DB=server.DB))
        self.assertEqual(request("/7")[0], 404)
        self.assertEqual(request(data=data)[0], 403)


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as root:
        fixtures = Path(root)
        subprocess.run([BUILD / "share_probe"], cwd=root, check=True)
        unittest.main()
