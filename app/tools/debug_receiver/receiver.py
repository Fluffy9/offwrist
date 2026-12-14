"""Band Relay server: debug log receiver and encrypted backup store.
Endpoints (all need 'Authorization: Bearer <DEBUG_TOKEN>'):
  POST /log          append text lines to the debug log
  PUT  /backup       store an encrypted backup (the server cannot read it)
  GET  /backup       return the newest backup
  GET  /backup/info  "<unix time> <size>" of the newest backup, 404 if none
Run it behind a TLS proxy (see docker-compose.yml)."""
import glob, hmac, os, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DATA = os.environ.get("DATA_DIR", "/data")
LOG = os.environ.get("LOG_FILE", os.path.join(DATA, "debug.log"))
BACKUPS = os.path.join(DATA, "backups")
TOKEN = os.environ.get("DEBUG_TOKEN", "")
KEEP = int(os.environ.get("KEEP_BACKUPS", "10"))
MAX_LOG = 64 * 1024
MAX_BACKUP = 200 * 1024 * 1024

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def _auth(self):
        got = self.headers.get("Authorization", "")
        if not TOKEN or not hmac.compare_digest(got, "Bearer " + TOKEN):
            self._reply(401)
            return False
        return True

    def _reply(self, code, body=b"", ctype="application/octet-stream"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if body:
            self.wfile.write(body)

    def _newest(self):
        files = sorted(glob.glob(os.path.join(BACKUPS, "backup-*.bin")))
        return files[-1] if files else None

    def do_POST(self):
        if self.path != "/log":
            return self._reply(404)
        if not self._auth():
            return
        n = int(self.headers.get("Content-Length", "0") or 0)
        if n <= 0 or n > MAX_LOG:
            return self._reply(413)
        body = self.rfile.read(n).decode("utf-8", "replace")
        ts = time.strftime("%Y-%m-%d %H:%M:%S")
        with open(LOG, "a", encoding="utf-8") as f:
            for line in body.splitlines():
                out = f"{ts} {line}"
                print(out, flush=True)
                f.write(out + "\n")
        self._reply(204)

    def do_PUT(self):
        if self.path != "/backup":
            return self._reply(404)
        if not self._auth():
            return
        n = int(self.headers.get("Content-Length", "0") or 0)
        if n <= 0 or n > MAX_BACKUP:
            return self._reply(413)
        os.makedirs(BACKUPS, exist_ok=True)
        name = os.path.join(BACKUPS, time.strftime("backup-%Y%m%d-%H%M%S.bin"))
        tmp = name + ".part"
        left = n
        with open(tmp, "wb") as f:
            while left > 0:
                chunk = self.rfile.read(min(left, 1 << 20))
                if not chunk:
                    break
                f.write(chunk)
                left -= len(chunk)
        if left:
            os.remove(tmp)
            return self._reply(400)
        os.replace(tmp, name)
        for old in sorted(glob.glob(os.path.join(BACKUPS, "backup-*.bin")))[:-KEEP]:
            os.remove(old)
        print(f"backup stored: {os.path.basename(name)} {n} bytes", flush=True)
        self._reply(204)

    def do_GET(self):
        if self.path not in ("/backup", "/backup/info"):
            return self._reply(404)
        if not self._auth():
            return
        path = self._newest()
        if not path:
            return self._reply(404)
        if self.path == "/backup/info":
            st = os.stat(path)
            return self._reply(200, f"{int(st.st_mtime)} {st.st_size}".encode(), "text/plain")
        with open(path, "rb") as f:
            self._reply(200, f.read())

if __name__ == "__main__":
    if not TOKEN or len(TOKEN) < 8:
        sys.exit("set DEBUG_TOKEN (8+ characters)")
    os.makedirs(DATA, exist_ok=True)
    print("listening on :8080", flush=True)
    ThreadingHTTPServer(("0.0.0.0", 8080), Handler).serve_forever()
