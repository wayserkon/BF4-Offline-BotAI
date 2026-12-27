"""Loopback viewer for an explicitly selected anonymous infantry recording."""
from __future__ import annotations

import argparse
import json
import math
import mimetypes
import re
import shutil
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlsplit

CORE = "sec count slot life team x y z yaw hp".split()
STATE = "tx ty tz wx wy wz sx sz mode enemy manual medic partner sprint hold cover give place".split()
PHASES = ("rawx rawy rawz planx planz bendx bendz fine pk pn vault jump "
          "escape egress wallpass decision pursuit lipprobe lipvault").split()
STATIC = set(".html .js .mjs .css .json .bin .png .jpg .jpeg .webp .svg .ico .woff .woff2 "
             ".wasm .data .map .gz .webmanifest".split())
PAGE = 512 * 1024
TAIL = 256 * 1024


def map_id(value):
    if not re.fullmatch(r"[A-Za-z0-9_]{1,64}", value):
        raise ValueError("Invalid map identifier")
    return value.removesuffix("_ConquestLarge0")


def numeric(raw):
    try:
        value = float(raw)
    except ValueError:
        return None
    if not math.isfinite(value):
        return None
    return int(value) if value.is_integer() else value


def vector(row, keys):
    vals = [row.get(key) for key in keys]
    return vals if None not in vals else None


def append_row(frame, row):
    bot = {key: row.get(key) for key in CORE[2:] + STATE}
    if "rawx" in row:
        bot["phases"] = [row.get(key) for key in PHASES]
    if "hit" not in row:
        # Legacy wY refers to a different point than the steering XZ.
        bot["wx"] = bot["wy"] = bot["wz"] = None
        if row.get("mode") == 0 or row.get("enemy"):
            bot["tx"] = bot["ty"] = bot["tz"] = None
    bot["route"] = [point for j in range(1, 5)
                    if (point := vector(row, [f"q{j}{axis}" for axis in "xyz"]))]
    blocked = row.get("hit")
    bot["clear"] = 1 - blocked if blocked in (0, 1) else None
    bot["hit"] = vector(row, ["hx", "hy", "hz"]) if blocked == 1 else None
    bot["ray"] = None
    if bot["clear"] is not None and bot["sx"] is not None and bot["sz"] is not None:
        dx, dz = bot["sx"] - bot["x"], bot["sz"] - bot["z"]
        scale = min(1, 4 / max(.01, math.hypot(dx, dz)))
        start = [bot["x"], bot["y"] + 1.15, bot["z"]]
        end = bot["hit"] or [start[0] + dx*scale, start[1], start[2] + dz*scale]
        bot["ray"] = [start, end]
    frame["bots"].append(bot)
    point = vector(row, ["fx", "fy", "fz"])
    if point and row.get("flag") is not None and row.get("owner") in (0, 1, 2):
        frame["flags"].append(dict(id=row["flag"], team=row["owner"], x=point[0], y=point[1], z=point[2]))


class Stream:
    """Byte cursors commit at frame boundaries. Partial writes are read again."""
    def __init__(self, path, level=None):
        self.path = Path(path)
        self.level = map_id(level) if level else None
        self.lock = threading.Lock()
        self.identity = None
        self.size = 0

    def current_map(self):
        tag = self.path.with_suffix(".map")
        try:
            with tag.open("rb") as f:
                return map_id(f.read(128).strip().decode("ascii"))
        except (OSError, ValueError):
            return self.level

    def read(self, after=0, tail=False):
        if after < 0:
            raise ValueError("Negative cursor")
        with self.lock:
            answer = dict(cursor=0, reset=False, map=self.current_map(), frames=[], more=False)
            try:
                source = self.path.open("rb")
            except FileNotFoundError:
                self.identity, self.size = None, 0
                answer["reset"] = bool(after)
                return answer
            with source:
                return self._read(source, answer, after, tail)

    def _read(self, source, answer, after, tail):
        import os
        stat = os.fstat(source.fileno())
        identity = (stat.st_dev, stat.st_ino)
        if after and (after > stat.st_size or self.size > stat.st_size or
                      (self.identity is not None and self.identity != identity)):
            answer["reset"] = True
            after = 0
        self.identity, self.size = identity, stat.st_size
        header = source.readline(4096)
        if not header.endswith(b"\n"):
            if len(header) >= 4096:
                raise ValueError("Invalid CSV header")
            return answer
        names = header.decode("utf-8-sig").strip().split(",")
        if names[:10] != CORE or len(set(names)) != len(names):
            raise ValueError("Expected the anonymous motion CSV format")
        marked = "end" in names
        cursor = max(after, source.tell())
        seek_tail = tail and not after and self.size - TAIL > cursor
        if seek_tail:
            source.seek(self.size - TAIL)
            source.readline(4096)
            cursor = source.tell()
        source.seek(cursor)
        page_start = cursor
        frame = None
        skip_key = None
        # Limit work per browser poll and avoid emitting half a tick.
        while True:
            pos = source.tell()
            line = source.readline(4096)
            if len(line) >= 4096:
                raise ValueError("CSV row is too long")
            if not line.endswith(b"\n"):
                if frame and not marked and not line:
                    answer["frames"].append(frame)
                    cursor = pos
                break
            if not line.strip():
                if not frame:
                    cursor = source.tell()
                continue
            values = line.rstrip(b"\r\n").split(b",")
            if len(values) != len(names):
                raise ValueError("Incorrect CSV row length")
            row = dict(zip(names, map(numeric, values)))
            if any(row[key] is None for key in CORE):
                raise ValueError("Invalid basic infantry fields")
            key = row["sec"], row.get("frame")
            if seek_tail:
                if skip_key is None:
                    skip_key = key
                if key == skip_key:
                    cursor = source.tell()
                    continue
                seek_tail = False
            if frame and (frame["sec"], frame["frame"]) != key:
                if marked:
                    raise ValueError("Unterminated sample")
                answer["frames"].append(frame)
                cursor = pos
                frame = None
            if frame is None:
                if pos - page_start > PAGE and answer["frames"]:
                    answer["more"] = True
                    break
                frame = dict(sec=key[0], frame=key[1], count=row["count"], bots=[], flags=[])
            if len(frame["bots"]) >= 128:
                raise ValueError("Too many slots")
            append_row(frame, row)
            if row.get("end") == 1:
                answer["frames"].append(frame)
                cursor = source.tell()
                frame = None
        answer["cursor"] = cursor
        return answer


def server(root, csv, port=8765, level=None):
    root = Path(root).resolve(strict=True)
    if not (root / "index.html").is_file():
        raise ValueError("Choose the generated site folder with index.html")
    stream = Stream(csv, level)

    class Viewer(BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def _headers(self, kind, length):
            self.send_response(200)
            self.send_header("Content-Type", kind)
            self.send_header("Content-Length", str(length))
            self.send_header("Cache-Control", "no-store")
            self.send_header("X-Content-Type-Options", "nosniff")
            self.send_header("Cross-Origin-Resource-Policy", "same-origin")
            self.end_headers()

        def do_GET(self):
            port = self.server.server_port
            hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
            if port == 80:
                hosts.update(("127.0.0.1", "localhost"))
            if self.headers.get("Host", "").lower() not in hosts:
                return self.send_error(403)
            parts = urlsplit(self.path)
            if parts.path == "/api/live":
                try:
                    args = parse_qs(parts.query, max_num_fields=4)
                    after = int(args.get("after", ["0"])[0])
                    tail = args.get("tail", ["0"])[0] == "1"
                    page = stream.read(after, tail)
                    payload = json.dumps(page, separators=(",", ":"), allow_nan=False).encode()
                except (ValueError, OverflowError):
                    return self.send_error(400, "Invalid cursor or recording")
                except OSError:
                    return self.send_error(503, "Recording unavailable")
                self._headers("application/json; charset=utf-8", len(payload))
                self.wfile.write(payload)
                return
            name = unquote(parts.path).lstrip("/") or "index.html"
            if any(c in name for c in ("\\", ":", "\0")) or ".." in name.split("/"):
                return self.send_error(404)
            try:
                path = (root / name).resolve(strict=True)
                if (not path.is_relative_to(root) or path.suffix.lower() not in STATIC or
                        not path.is_file() or path in {stream.path.resolve(), stream.path.with_suffix(".map").resolve()}):
                    return self.send_error(404)
                with path.open("rb") as file:
                    kind = {".js": "text/javascript", ".mjs": "text/javascript"}.get(path.suffix)
                    self._headers(kind or mimetypes.guess_type(path.name)[0] or "application/octet-stream",
                                  path.stat().st_size)
                    shutil.copyfileobj(file, self.wfile)
            except (OSError, RuntimeError, ValueError):
                self.send_error(404)

    return ThreadingHTTPServer(("127.0.0.1", port), Viewer)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--root", "--site", type=Path, required=True)
    cli.add_argument("--csv", type=Path, required=True)
    cli.add_argument("--map", dest="level", help="Map ID for older CSVs without .map metadata")
    cli.add_argument("--port", type=int, default=8765)
    args = cli.parse_args()
    with server(args.root, args.csv, args.port, args.level) as httpd:
        print(f"http://127.0.0.1:{httpd.server_port}/", flush=True)
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
