#!/usr/bin/env python3
"""Dependency-free client for the Vulkan engine agent API.

Start the engine as a server first (from the repository root):

    make serve-debug                 # or: cd bin && ./app --serve --headless
    ./bin/app --serve --headless --local --scene assets/scenes/main.vkscene

Examples:

    python3 scripts/agent_client.py state
    python3 scripts/agent_client.py render /tmp/frame.png --pos 900,1200,1800 --target 0,0,0
    python3 scripts/agent_client.py cmd '{"cmd":"camera.lookAt","target":[0,0,0]}'
    python3 scripts/agent_client.py cmd '{"cmd":"brush.stroke","from":[-90,0,0],"to":[90,0,0],"radius":26}'

The API is described in docs/specs/agent-api.md.
"""
from __future__ import annotations

import argparse
import base64
import json
import os
import socket
import struct
import sys
import urllib.parse
import urllib.request


class WebSocket:
    def __init__(self, url: str):
        parsed = urllib.parse.urlparse(url)
        if parsed.scheme not in ("ws", "http", ""):
            raise SystemExit(f"unsupported WebSocket URL: {url}")
        host = parsed.hostname or "127.0.0.1"
        port = parsed.port or 80
        path = parsed.path or "/ws"
        if not path.startswith("/"):
            path = "/" + path
        key = base64.b64encode(os.urandom(16)).decode()
        self.sock = socket.create_connection((host, port), timeout=60)
        request = (
            f"GET {path} HTTP/1.1\r\nHost: {host}:{port}\r\n"
            "Upgrade: websocket\r\nConnection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\n\r\n"
        )
        self.sock.sendall(request.encode())
        response = b""
        while b"\r\n\r\n" not in response:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise SystemExit("WebSocket handshake closed by peer")
            response += chunk
        if b" 101 " not in response.split(b"\r\n", 1)[0]:
            raise SystemExit(response.decode(errors="replace"))

    def _read_exact(self, n: int) -> bytes:
        data = b""
        while len(data) < n:
            chunk = self.sock.recv(n - len(data))
            if not chunk:
                raise SystemExit("WebSocket closed")
            data += chunk
        return data

    def send(self, obj) -> None:
        payload = json.dumps(obj).encode()
        mask = os.urandom(4)
        n = len(payload)
        header = bytes([0x81])
        if n < 126:
            header += bytes([0x80 | n])
        elif n < 65536:
            header += bytes([0x80 | 126]) + struct.pack(">H", n)
        else:
            header += bytes([0x80 | 127]) + struct.pack(">Q", n)
        masked = bytes(payload[i] ^ mask[i % 4] for i in range(n))
        self.sock.sendall(header + mask + masked)

    def recv(self):
        while True:
            h = self._read_exact(2)
            opcode = h[0] & 0x0F
            n = h[1] & 0x7F
            if n == 126:
                n = struct.unpack(">H", self._read_exact(2))[0]
            elif n == 127:
                n = struct.unpack(">Q", self._read_exact(8))[0]
            payload = self._read_exact(n) if n else b""
            if opcode == 0x9:  # ping
                continue
            if opcode == 0x8:
                raise SystemExit("WebSocket closed by server")
            if opcode in (0x1, 0x0):
                return json.loads(payload.decode())

    def call(self, command) -> dict:
        self.send(command)
        return self.recv()


def base_url(url: str) -> str:
    parsed = urllib.parse.urlparse(url)
    scheme = "https" if parsed.scheme in ("https", "wss") else "http"
    host = parsed.hostname or "127.0.0.1"
    port = parsed.port or 80
    return f"{scheme}://{host}:{port}"


def ws_url(url: str) -> str:
    parsed = urllib.parse.urlparse(url)
    scheme = "wss" if parsed.scheme in ("https", "wss") else "ws"
    host = parsed.hostname or "127.0.0.1"
    port = parsed.port or 80
    return f"{scheme}://{host}:{port}/ws"


def parse_csv_vec(text: str | None):
    if text is None:
        return None
    return [float(v) for v in text.replace(" ", "").split(",") if v != ""]


def cmd_state(args) -> None:
    with urllib.request.urlopen(base_url(args.url) + "/state", timeout=30) as response:
        print(json.dumps(json.load(response), indent=2))


def cmd_render(args) -> None:
    query = {"format": args.format}
    if args.ui:
        query["ui"] = "1"
    if args.pos:
        query["pos"] = ",".join(str(v) for v in parse_csv_vec(args.pos))
    if args.quat:
        query["quat"] = ",".join(str(v) for v in parse_csv_vec(args.quat))
    if args.target:
        query["target"] = ",".join(str(v) for v in parse_csv_vec(args.target))
    if args.fov is not None:
        query["fov"] = str(args.fov)
    url = base_url(args.url) + "/render?" + urllib.parse.urlencode(query)
    with urllib.request.urlopen(url, timeout=60) as response:
        data = response.read()
        content_type = response.headers.get("Content-Type", "?")
        width = response.headers.get("X-Render-Width", "?")
        height = response.headers.get("X-Render-Height", "?")
    with open(args.path, "wb") as handle:
        handle.write(data)
    print(f"saved {args.path}: {len(data)} bytes, {width}x{height}, {content_type}")


def cmd_ws(args) -> None:
    websocket = WebSocket(ws_url(args.url))
    command = json.loads(args.json)
    response = websocket.call(command)
    if args.out and isinstance(response, dict) and response.get("image_base64"):
        with open(args.out, "wb") as handle:
            handle.write(base64.b64decode(response["image_base64"]))
        response = dict(response)
        response["image_base64"] = f"<{len(response['image_base64'])} base64 chars; written to {args.out}>"
    print(json.dumps(response, indent=2))


def main() -> None:
    parser = argparse.ArgumentParser(description="Vulkan engine agent API client")
    parser.add_argument(
        "--url",
        default=os.environ.get("AGENT_URL", "http://127.0.0.1:8090"),
        help="server base URL (default: %(default)s)",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    state = subparsers.add_parser("state", help="GET /state")
    state.set_defaults(func=cmd_state)

    render = subparsers.add_parser("render", help="GET /render into a file")
    render.add_argument("path", help="output file")
    render.add_argument("--format", default="png", choices=["png", "jpg", "jpeg"])
    render.add_argument("--pos", help="camera position x,y,z")
    render.add_argument("--quat", help="camera orientation x,y,z,w")
    render.add_argument("--target", help="look-at target x,y,z")
    render.add_argument("--fov", type=float)
    render.add_argument("--ui", action="store_true", help="include ImGui")
    render.set_defaults(func=cmd_render)

    ws = subparsers.add_parser("cmd", help="send one WebSocket JSON command")
    ws.add_argument("json", help="JSON command object")
    ws.add_argument("--out", help="save a base64 render response to this file")
    ws.set_defaults(func=cmd_ws)

    args = parser.parse_args()
    try:
        args.func(args)
    except urllib.error.HTTPError as error:
        print(error.read().decode(errors="replace"), file=sys.stderr)
        raise SystemExit(1)
    except urllib.error.URLError as error:
        print(f"cannot reach {args.url}: {error}", file=sys.stderr)
        raise SystemExit(1)


if __name__ == "__main__":
    main()
