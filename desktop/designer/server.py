#!/usr/bin/env python3
"""Serves the window designer and draws each document with the watch painter."""
import io
import os
import subprocess
import sys
import tempfile
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

BIN = sys.argv[1]
ROOT = sys.argv[2]
PORT = int(os.environ.get("PORT", "8765"))


def ppm_to_png(ppm: bytes) -> bytes:
    from PIL import Image
    # P6 header is three newline-terminated tokens, then raw RGB.
    parts = ppm.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    im = Image.frombytes("RGB", (w, h), parts[3])
    buf = io.BytesIO()
    im.save(buf, format="PNG")
    return buf.getvalue()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        sys.stderr.write("designer: " + (fmt % args) + "\n")

    def do_GET(self):
        path = self.path.split("?", 1)[0]
        if path in ("/", "/index.html"):
            self._file("index.html", "text/html; charset=utf-8")
            return
        if path == "/examples/status.wdm":
            self._file("examples/status.wdm", "text/plain; charset=utf-8")
            return
        self.send_error(404)

    def _file(self, name, ctype):
        full = os.path.join(ROOT, name)
        try:
            data = open(full, "rb").read()
        except OSError:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_POST(self):
        if self.path.split("?", 1)[0] != "/render":
            self.send_error(404)
            return
        n = int(self.headers.get("Content-Length", "0"))
        body = self.rfile.read(n)
        if len(body) > 256 * 1024:
            self._err(413, "document too large")
            return
        doc = tempfile.NamedTemporaryFile(prefix="wdm_", suffix=".wdm", delete=False)
        ppm = doc.name + ".ppm"
        try:
            doc.write(body)
            doc.close()
            run = subprocess.run(
                [BIN, "-i", doc.name, "-o", ppm, "-s", "1"],
                capture_output=True, text=True)
            if run.returncode != 0:
                msg = (run.stderr or "draw failed").strip()
                self._err(422, msg)
                return
            png = ppm_to_png(open(ppm, "rb").read())
        except Exception as e:
            self._err(500, str(e))
            return
        finally:
            for p in (doc.name, ppm):
                try:
                    os.unlink(p)
                except OSError:
                    pass
        note = (run.stderr or "").strip()
        self.send_response(200)
        self.send_header("Content-Type", "image/png")
        self.send_header("Content-Length", str(len(png)))
        self.send_header("Cache-Control", "no-store")
        if note:
            note = note.encode("ascii", "replace").decode("ascii")
            self.send_header("X-Design-Note", note.replace("\n", " ")[:400])
        self.end_headers()
        self.wfile.write(png)

    def _err(self, code, msg):
        raw = msg.encode("utf-8", "replace")
        self.send_response(code)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(raw)))
        self.end_headers()
        self.wfile.write(raw)


def main():
    httpd = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    url = "http://127.0.0.1:%d/" % PORT
    print("designer: %s" % url, flush=True)
    try:
        import webbrowser
        webbrowser.open(url)
    except Exception:
        pass
    httpd.serve_forever()


if __name__ == "__main__":
    main()
