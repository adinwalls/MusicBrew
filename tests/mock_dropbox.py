#!/usr/bin/env python3
"""A stand-in for the parts of Dropbox's HTTP API that MusicBrew uses, for tests/dropbox_test.sh.
Files live in a folder on disk. It checks what the real service checks: the bearer token, the
PKCE code verifier, the Content-Type on content calls, and that Dropbox-API-Arg is plain ASCII.
usage: mock_dropbox.py <port> <storage folder>"""
import base64, hashlib, json, os, sys, urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

PORT, ROOT = int(sys.argv[1]), sys.argv[2]
os.makedirs(ROOT, exist_ok=True)
CODE = "the-code"            # what the approval page would show
CHALLENGE = {}               # set by a GET of /oauth2/authorize
TOKENS = {"n": 0}
SESSIONS = {}

def content_hash(data):
    blocks = b"".join(hashlib.sha256(data[i:i + 4 * 1024 * 1024]).digest() for i in range(0, len(data), 4 * 1024 * 1024))
    return hashlib.sha256(blocks).hexdigest()

def real(path):              # Dropbox paths ignore capitals: find the entry as it is written on disk
    here = ROOT
    for part in [p for p in path.split("/") if p]:
        match = [e for e in (os.listdir(here) if os.path.isdir(here) else []) if e.lower() == part.lower()]
        here = os.path.join(here, match[0] if match else part)
    return here

def display(full): return "/" + os.path.relpath(full, ROOT).replace(os.sep, "/")

def entry(full):
    d = display(full)
    if os.path.isdir(full): return {".tag": "folder", "name": os.path.basename(full), "path_lower": d.lower(), "path_display": d}
    data = open(full, "rb").read()
    return {".tag": "file", "name": os.path.basename(full), "path_lower": d.lower(), "path_display": d, "size": len(data), "content_hash": content_hash(data), "rev": "1", "server_modified": "2026-01-01T00:00:00Z"}

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def reply(self, status, obj=None, raw=None):
        body = raw if raw is not None else json.dumps(obj).encode()
        self.send_response(status); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def fail(self, summary, status=409): self.reply(status, {"error_summary": summary, "error": {".tag": summary.split("/")[0]}})
    def do_GET(self):
        u = urllib.parse.urlparse(self.path); q = urllib.parse.parse_qs(u.query)
        if u.path == "/oauth2/authorize":
            ok = q.get("response_type") == ["code"] and q.get("code_challenge_method") == ["S256"] and q.get("token_access_type") == ["offline"] and "redirect_uri" not in q
            CHALLENGE["value"] = q.get("code_challenge", [""])[0]
            return self.reply(200 if ok else 400, raw=CODE.encode())
        self.reply(404, raw=b"")
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        ctype = self.headers.get("Content-Type", "")
        if self.path == "/oauth2/token":
            if not ctype.startswith("application/x-www-form-urlencoded"): return self.reply(400, {"error_description": "bad content type"})
            f = {k: v[0] for k, v in urllib.parse.parse_qs(body.decode()).items()}
            if f.get("grant_type") == "authorization_code":
                made = base64.urlsafe_b64encode(hashlib.sha256(f.get("code_verifier", "").encode()).digest()).decode().rstrip("=")
                if f.get("code") != CODE or made != CHALLENGE.get("value") or "client_secret" in f or not f.get("client_id"):
                    return self.reply(400, {"error": "invalid_grant", "error_description": "code or verifier wrong"})
                TOKENS["n"] += 1
                return self.reply(200, {"access_token": "short-%d" % TOKENS["n"], "refresh_token": "long-lived", "expires_in": 14400, "account_id": "dbid:1"})
            if f.get("grant_type") == "refresh_token" and f.get("refresh_token") == "long-lived" and f.get("client_id"):
                TOKENS["n"] += 1
                return self.reply(200, {"access_token": "short-%d" % TOKENS["n"], "expires_in": 14400})
            return self.reply(400, {"error": "invalid_grant", "error_description": "bad refresh"})
        # Every other call needs the newest access token: an older one is "expired", as after four hours.
        if self.headers.get("Authorization") != "Bearer short-%d" % TOKENS["n"]:
            return self.reply(401, {"error_summary": "expired_access_token/", "error": {".tag": "expired_access_token"}})
        if os.path.exists(os.path.join(ROOT, ".expire-next")):       # the test asks for one expiry
            os.remove(os.path.join(ROOT, ".expire-next")); TOKENS["n"] += 1
            return self.reply(401, {"error_summary": "expired_access_token/", "error": {".tag": "expired_access_token"}})
        if self.path.startswith("/2/files/upload") or self.path == "/2/files/download":
            if ctype != "application/octet-stream": return self.reply(400, raw=b'Bad HTTP "Content-Type" header')
            raw = self.headers.get("Dropbox-API-Arg", "")
            if any(ord(ch) > 126 for ch in raw): return self.reply(400, raw=b"Dropbox-API-Arg is not header-safe JSON")
            arg = json.loads(raw)
            if self.path == "/2/files/download":
                if body: return self.reply(400, raw=b"download takes no body")
                if os.path.exists(os.path.join(ROOT, ".drop-next")):       # the test asks for one connection to drop, as on shaky Wi-Fi
                    os.remove(os.path.join(ROOT, ".drop-next")); self.close_connection = True; return
                full = real(arg["path"])
                return self.reply(200, raw=open(full, "rb").read()) if os.path.isfile(full) else self.fail("path/not_found/")
            def commit(c, data):
                if len(data) > 150 * 1024 * 1024 and self.path == "/2/files/upload": return self.reply(413, raw=b"too large")
                full = real(c["path"]); os.makedirs(os.path.dirname(full), exist_ok=True)
                open(full, "wb").write(data); self.reply(200, entry(full))
            if self.path == "/2/files/upload": return commit(arg, body)
            if self.path == "/2/files/upload_session/start":
                sid = "s%d" % (len(SESSIONS) + 1); SESSIONS[sid] = bytearray(body); return self.reply(200, {"session_id": sid})
            cur = arg["cursor"]; data = SESSIONS.get(cur["session_id"])
            if data is None or cur["offset"] != len(data): return self.fail("incorrect_offset/")
            data += body
            if self.path == "/2/files/upload_session/append_v2": return self.reply(200, {})
            if self.path == "/2/files/upload_session/finish": return commit(arg["commit"], bytes(data))
            return self.reply(404, raw=b"")
        if ctype != "application/json": return self.reply(400, raw=b"RPC calls take application/json")
        arg = json.loads(body)
        if self.path == "/2/users/get_current_account":
            return self.reply(200, {"name": {"display_name": "Test Singer"}, "email": "singer@example.com"}) if arg is None else self.reply(400, raw=b"expected null")
        if self.path == "/2/files/list_folder":
            if arg["path"] == "/": return self.reply(400, raw=b'root is "" not "/"')
            full = real(arg["path"])
            if not os.path.isdir(full): return self.fail("path/not_found/")
            with open(os.path.join(ROOT, ".calls"), "a") as log:           # which folders were read, and how deep, for the test
                log.write("%s %s\n" % ("recursive" if arg.get("recursive") else "flat", arg["path"] or "/"))
            found = []
            for d, dirs, files in os.walk(full):
                found += [entry(os.path.join(d, x)) for x in dirs + files if not x.startswith(".")]
                if not arg.get("recursive"): break
            # hand the list over two at a time, so /continue is exercised
            SESSIONS["list"] = found[2:]
            return self.reply(200, {"entries": found[:2], "cursor": "c", "has_more": len(found) > 2})
        if self.path == "/2/files/list_folder/continue":
            rest = SESSIONS.get("list", []); SESSIONS["list"] = rest[2:]
            return self.reply(200, {"entries": rest[:2], "cursor": "c", "has_more": len(rest) > 2})
        if self.path == "/2/files/create_folder_v2":
            full = real(arg["path"])
            if os.path.exists(full): return self.fail("path/conflict/folder/")
            os.makedirs(full); return self.reply(200, {"metadata": entry(full)})
        self.reply(404, raw=b"")

HTTPServer(("127.0.0.1", PORT), H).serve_forever()
