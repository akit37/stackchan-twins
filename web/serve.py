#!/usr/bin/env python3
"""Static file server with an LM Studio proxy under /v1.

Usage:
  cd web && python3 serve.py
  open http://localhost:8000/hakalien/
"""

from __future__ import annotations

import argparse
import http.client
import http.server
import socketserver
import urllib.error
import urllib.request

LM_HOST = "127.0.0.1"
LM_PORT = 1234


class Handler(http.server.SimpleHTTPRequestHandler):
    def do_OPTIONS(self) -> None:
        if self.path.startswith("/v1"):
            self.send_response(204)
            self.send_header("Access-Control-Allow-Origin", "*")
            self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
            self.send_header("Access-Control-Allow-Headers", "Content-Type, Authorization")
            self.send_header("Access-Control-Max-Age", "86400")
            self.end_headers()
            return
        self.send_error(404)

    def do_GET(self) -> None:
        if self.path.startswith("/v1"):
            self._proxy("GET")
            return
        super().do_GET()

    def do_POST(self) -> None:
        if self.path.startswith("/v1"):
            self._proxy("POST")
            return
        self.send_error(405, "Method Not Allowed")

    def _proxy(self, method: str) -> None:
        length = int(self.headers.get("Content-Length", "0") or "0")
        body = self.rfile.read(length) if length > 0 else None
        url = f"http://{LM_HOST}:{LM_PORT}{self.path}"
        req = urllib.request.Request(url, data=body, method=method)
        content_type = self.headers.get("Content-Type")
        if content_type:
            req.add_header("Content-Type", content_type)
        authorization = self.headers.get("Authorization")
        if authorization:
            req.add_header("Authorization", authorization)
        try:
            with urllib.request.urlopen(req, timeout=60) as res:
                payload = res.read()
                self.send_response(res.status)
                ctype = res.headers.get("Content-Type", "application/json")
                self.send_header("Content-Type", ctype)
                self.send_header("Content-Length", str(len(payload)))
                self.send_header("Access-Control-Allow-Origin", "*")
                self.end_headers()
                self.wfile.write(payload)
        except urllib.error.HTTPError as err:
            payload = err.read()
            self.send_response(err.code)
            self.send_header("Content-Type", err.headers.get("Content-Type", "application/json"))
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            self.wfile.write(payload)
        except (urllib.error.URLError, TimeoutError, ConnectionError, http.client.HTTPException) as err:
            msg = f'{{"error":"lm studio unreachable: {err}"}}'.encode()
            self.send_response(502)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(msg)))
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            self.wfile.write(msg)

    def log_message(self, fmt: str, *args) -> None:
        if self.path.startswith("/v1"):
            super().log_message(fmt, *args)
            return
        # Keep ordinary asset noise quieter.
        if args and isinstance(args[0], str) and args[0].startswith("GET") and " 200 " in fmt % args:
            return
        super().log_message(fmt, *args)


def main() -> None:
    parser = argparse.ArgumentParser(description="Serve web/ and proxy /v1 to LM Studio")
    parser.add_argument("--port", type=int, default=8000)
    parser.add_argument("--bind", default="127.0.0.1")
    args = parser.parse_args()

    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.ThreadingTCPServer((args.bind, args.port), Handler) as httpd:
        print(f"Serving http://{args.bind}:{args.port}/hakalien/")
        print(f"Proxying /v1 -> http://{LM_HOST}:{LM_PORT}/v1")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            print("\nStopped.")


if __name__ == "__main__":
    main()
