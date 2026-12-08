#!/usr/bin/env python3
"""Lime AI backend for the embedded DeepSeek assistant panel.

Runs a tiny local HTTP server (127.0.0.1:8093) that:
  POST /api/chat  -> DeepSeek chat/completions with phone-control tools
  POST /api/tool  -> executes a whitelisted tool via lime-query
  GET  /api/status-> device info (read-only)

Only loopback clients can reach it; the DeepSeek app's WebView loads the
assistant page from the same local origin.
"""
import json
import os
import ssl
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

QUERY = "/usr/local/sbin/lime-query"
CONF = os.path.expanduser("~/.config/lime-se/ai.json")
CA_BUNDLE = "/usr/share/lime-ai/ca-certificates.crt"
DEFAULT_BASE = "https://api.deepseek.com"

SYSTEM_PROMPT = """你是运行在 Xiaomi Redmi 9T（Redmi Note 9 4G，代号 lime，
postmarketOS + Phosh，aarch64）上的 AI 手机助手。你可以通过工具查询和操作
这台手机。

规则：
1. 回答使用简体中文，简洁直接。
2. 查询类问题先调用 get_device_info 获取真实状态，不要编造数据。
3. 修改类操作（亮度、CPU 档位、GPU 上限、打开应用、截图）先用一句话说明，
   然后调用 control_device；界面会弹窗让用户确认。
4. 不要执行工具列表以外的操作。
5. 工具返回错误时如实告诉用户。
"""

MUTATING = {"set-brightness", "set-cpu-preset", "set-gpu-limit", "open-app",
            "screenshot"}

TOOLS = [
    {"type": "function", "function": {
        "name": "get_device_info",
        "description": "查询手机状态（内核/CPU/GPU/电池/显示/温度/网络/存储/蓝牙）",
        "parameters": {"type": "object", "properties": {
            "sections": {"type": "array", "items": {"type": "string"}}}}}},
    {"type": "function", "function": {
        "name": "control_device",
        "description": "对手机执行受控操作",
        "parameters": {"type": "object", "properties": {
            "action": {"type": "string"}, "args": {"type": "array",
                                                    "items": {"type": "string"}}},
            "required": ["action", "args"]}}},
]


def load_conf():
    try:
        with open(CONF) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def ssl_ctx():
    ctx = ssl.create_default_context()
    if os.path.exists(CA_BUNDLE):
        ctx.load_verify_locations(cafile=CA_BUNDLE)
    return ctx


def api_request(conf, messages):
    base = (conf.get("base_url") or DEFAULT_BASE).rstrip("/")
    key = conf.get("api_key") or ""
    body = json.dumps({
        "model": conf.get("model") or "deepseek-chat",
        "messages": messages,
        "tools": TOOLS,
        "tool_choice": "auto",
        "temperature": 0.3,
    }).encode()
    import urllib.request
    req = urllib.request.Request(
        base + "/chat/completions", data=body,
        headers={"Content-Type": "application/json",
                 "Authorization": "Bearer " + key})
    with urllib.request.urlopen(req, timeout=120, context=ssl_ctx()) as r:
        return json.loads(r.read().decode())


def run_query(args):
    return subprocess.run(["sudo", "-n", QUERY, "info"] + args,
                          capture_output=True, text=True, timeout=20)


def run_control(action, args):
    if action not in MUTATING:
        return {"error": f"action not allowed: {action}"}
    out = subprocess.run(["sudo", "-n", QUERY, "do", action] + args,
                         capture_output=True, text=True, timeout=20)
    return {"exit": out.returncode, "stdout": out.stdout[-3000:],
            "stderr": out.stderr[-500:]}


def execute_tool(name, args):
    if name == "get_device_info":
        sections = [str(s) for s in (args.get("sections") or [])]
        out = run_query(sections)
        return {"exit": out.returncode, "stdout": out.stdout[-8000:]}
    if name == "control_device":
        return run_control(str(args.get("action", "")),
                           [str(a) for a in (args.get("args") or [])])
    return {"error": f"unknown tool {name}"}


class Handler(BaseHTTPRequestHandler):
    server_version = "lime-ai/1.0"

    def _cors(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")

    def _json(self, obj, code=200):
        data = json.dumps(obj, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self._cors()
        self.end_headers()
        self.wfile.write(data)

    def do_OPTIONS(self):
        self.send_response(204)
        self._cors()
        self.send_header("Content-Length", "0")
        self.end_headers()

    def log_message(self, fmt, *args):
        sys.stderr.write("lime-ai: " + (fmt % args) + "\n")

    def _body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return json.loads(self.rfile.read(n).decode() or "{}")

    def do_GET(self):
        if self.path == "/api/status":
            conf = load_conf()
            out = run_query(["cpu", "gpu", "battery", "display"])
            self._json({"has_key": bool(conf.get("api_key")),
                        "model": conf.get("model"),
                        "device": out.stdout})
        else:
            self._json({"error": "not found"}, 404)

    def do_POST(self):
        try:
            body = self._body()
        except ValueError:
            return self._json({"error": "bad json"}, 400)
        if self.path == "/api/chat":
            conf = load_conf()
            if not conf.get("api_key"):
                return self._json({"error": "no api key"})
            messages = [{"role": "system", "content": SYSTEM_PROMPT}]
            messages += body.get("messages", [])
            try:
                resp = api_request(conf, messages)
            except Exception as exc:  # noqa: BLE001
                return self._json({"error": str(exc)})
            msg = resp["choices"][0]["message"]
            self._json({"content": msg.get("content") or "",
                        "tool_calls": msg.get("tool_calls") or [],
                        "reasoning": msg.get("reasoning_content") or ""})
        elif self.path == "/api/tool":
            self._json(execute_tool(body.get("name", ""), body.get("args") or {}))
        else:
            self._json({"error": "not found"}, 404)


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8093
    srv = ThreadingHTTPServer(("127.0.0.1", port), Handler)
    print(f"lime-ai server on 127.0.0.1:{port}", flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
