#!/usr/bin/env python3
"""Lime 特供版 · AI 手机助手（DeepSeek API 驱动的手机操作 Agent）

这是特供版（special-edition）功能：让 AI 通过 API 调用受控工具来查询并
操作这台 postmarketOS 手机。普通版不包含此功能（有争议）。

设计参考 DeepSeek 开源的 agent 思路（https://github.com/deepseek-ai/deepseek-harness），
但因本机运行 postmarketOS/GTK4，这里实现一个轻量的本地 Agent：
DeepSeek Chat Completions + function calling，工具全部经由本机
/usr/local/sbin/lime-query 白名单执行。

WARNING: AI 可能误操作手机（改亮度/CPU/GPU、开应用、截图等）。
"""
import json
import os
import ssl
import subprocess
import sys
import threading
import urllib.error
import urllib.request

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, GLib, Gtk  # noqa: E402

APP_ID = "io.github.lime.SpecialEdition.AI"
QUERY = "/usr/local/sbin/lime-query"
CONF_DIR = os.path.expanduser("~/.config/lime-se")
CONF = os.path.join(CONF_DIR, "ai.json")
ACK = os.path.join(CONF_DIR, "ai-warning-ack")
CA_BUNDLE = "/usr/share/lime-ai/ca-certificates.crt"

DEFAULT_BASE = "https://api.deepseek.com"
SYSTEM_PROMPT = """你是一个运行在 Xiaomi Redmi 9T（Redmi Note 9 4G，代号 lime，
postmarketOS + Phosh，aarch64）上的 AI 手机助手。你可以通过工具查询和操作
这台手机。

规则：
1. 回答使用简体中文，简洁直接。
2. 查询类问题先调用 get_device_info 获取真实状态，不要编造数据。
3. 修改类操作（亮度、CPU 档位、GPU 上限、打开应用、截图）先用一句话说明
   你要做什么，然后调用 control_device。
4. 不要执行任何不在工具列表里的操作；不要尝试读取用户隐私文件。
5. 如果工具返回错误，如实告诉用户。

可用工具：
- get_device_info(sections): 查询内核/CPU/GPU/电池/显示/温度/网络/存储/蓝牙。
- control_device(action, args): 受控操作。
  支持的 action:
    set-brightness <0-255>
    set-cpu-preset <power-save|balanced|perf>
    set-gpu-limit <mhz>（仅限设备已支持的频率）
    open-app <desktop-id>
    screenshot [path]
"""

TOOLS = [
    {
        "type": "function",
        "function": {
            "name": "get_device_info",
            "description": "查询手机当前状态（CPU/GPU/电池/显示/温度/网络/存储/蓝牙/内核）。",
            "parameters": {
                "type": "object",
                "properties": {
                    "sections": {
                        "type": "array",
                        "items": {"type": "string"},
                        "description": "可选，仅返回这些节：cpu,gpu,battery,display,thermal,net,storage,bluetooth,kernel",
                    }
                },
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "control_device",
            "description": "对手机执行受控操作。action 见系统提示。",
            "parameters": {
                "type": "object",
                "properties": {
                    "action": {"type": "string"},
                    "args": {"type": "array", "items": {"type": "string"}},
                },
                "required": ["action", "args"],
            },
        },
    },
]

MUTATING = {"set-brightness", "set-cpu-preset", "set-gpu-limit",
            "open-app", "screenshot"}


def load_conf():
    try:
        with open(CONF) as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}


def save_conf(conf):
    os.makedirs(CONF_DIR, exist_ok=True)
    fd = os.open(CONF, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        json.dump(conf, f, indent=1)


class SSLContext:
    @staticmethod
    def make():
        ctx = ssl.create_default_context()
        # The device's CA store is incomplete (pmOS hobby port); ship a full
        # bundle next to the app.
        if os.path.exists(CA_BUNDLE):
            ctx.load_verify_locations(cafile=CA_BUNDLE)
        return ctx


def api_chat(base, key, model, messages):
    url = base.rstrip("/") + "/chat/completions"
    body = json.dumps({
        "model": model,
        "messages": messages,
        "tools": TOOLS,
        "tool_choice": "auto",
        "temperature": 0.3,
    }).encode()
    req = urllib.request.Request(
        url, data=body,
        headers={"Content-Type": "application/json",
                 "Authorization": "Bearer " + key})
    with urllib.request.urlopen(req, timeout=120,
                                context=SSLContext.make()) as resp:
        return json.loads(resp.read().decode())


class ToolRunner:
    """Executes the only allowed tools; everything routes through lime-query.

    Runs on the main (GTK) thread so confirmation dialogs work naturally.
    """

    def __init__(self, confirm_cb):
        self.confirm_cb = confirm_cb

    def run(self, name, args):
        if name == "get_device_info":
            sections = args.get("sections") or []
            cmd = ["sudo", "-n", QUERY, "info"] + [str(s) for s in sections]
            return self._exec(cmd)
        if name == "control_device":
            action = args.get("action", "")
            targs = [str(a) for a in (args.get("args") or [])]
            if action not in MUTATING:
                return {"error": f"action not allowed: {action}"}
            if not self.confirm_cb(
                    f"AI 请求执行：{action} {' '.join(targs)}\n\n允许吗？"):
                return {"error": "user denied"}
            return self._exec(["sudo", "-n", QUERY, "do", action] + targs)
        return {"error": f"unknown tool {name}"}

    @staticmethod
    def _exec(cmd):
        try:
            out = subprocess.run(cmd, capture_output=True, text=True,
                                 timeout=20)
            return {"exit": out.returncode,
                    "stdout": out.stdout[-4000:],
                    "stderr": out.stderr[-1000:]}
        except Exception as exc:  # noqa: BLE001
            return {"error": str(exc)}


class AIChat(Adw.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="Lime AI 助手")
        self.conf = load_conf()
        self.messages = [{"role": "system", "content": SYSTEM_PROMPT}]
        self.busy = False

        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        header = Adw.HeaderBar()
        settings_btn = Gtk.Button.new_from_icon_name("emblem-system-symbolic")
        settings_btn.connect("clicked", self.on_settings)
        header.pack_end(settings_btn)
        box.append(header)

        banner = Gtk.Label()
        banner.set_markup(
            "<span foreground='#c01c28'><b>AI 操作手机 · 特供版功能 · 可能误操作，风险自负</b></span>")
        banner.set_wrap(True)
        banner.set_margin_top(6)
        banner.set_margin_bottom(6)
        box.append(banner)

        self.view = Gtk.TextView()
        self.view.set_editable(False)
        self.view.set_wrap_mode(Gtk.WrapMode.WORD_CHAR)
        self.buf = self.view.get_buffer()
        scroller = Gtk.ScrolledWindow()
        scroller.set_child(self.view)
        scroller.set_vexpand(True)
        box.append(scroller)

        bottom = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=6)
        bottom.set_margin_top(6)
        bottom.set_margin_bottom(6)
        bottom.set_margin_start(6)
        bottom.set_margin_end(6)
        self.entry = Gtk.Entry()
        self.entry.set_hexpand(True)
        self.entry.set_placeholder_text("让 AI 查询或操作手机，例如：现在手机多热？")
        self.entry.connect("activate", self.on_send)
        bottom.append(self.entry)
        self.send_btn = Gtk.Button(label="发送")
        self.send_btn.add_css_class("suggested-action")
        self.send_btn.connect("clicked", self.on_send)
        bottom.append(self.send_btn)
        box.append(bottom)
        self.set_content(box)

        self._append("[系统] 使用前请在右上角设置 DeepSeek API Key。\n")
        if not os.path.exists(ACK):
            self._show_warning()

    def _show_warning(self):
        dlg = Adw.MessageDialog(
            transient_for=self, heading="AI 操作手机 · 风险提示",
            body=("这是特供版功能（普通版不包含，因为允许 AI 操作设备存在争议）。\n\n"
                  "AI 可能误操作：调亮度、改 CPU/GPU 策略、打开应用、截图等。\n"
                  "所有操作都会先弹窗确认；请勿在涉及隐私/重要数据时使用。\n\n"
                  "继续表示你已知晓并自行承担风险。"))
        dlg.add_response("cancel", "退出")
        dlg.add_response("ok", "我已知晓")
        dlg.set_response_appearance("ok", Adw.ResponseAppearance.SUGGESTED)

        def on_resp(_d, r):
            if r == "ok":
                os.makedirs(CONF_DIR, exist_ok=True)
                open(ACK, "w").write("ack\n")
            else:
                self.close()
        dlg.connect("response", on_resp)
        dlg.present()

    def on_settings(self, _b):
        dlg = Adw.MessageDialog(transient_for=self, heading="DeepSeek API 设置",
                                body="API Key 保存在本机 ~/.config/lime-se/ai.json (0600)")
        dlg.add_response("cancel", "取消")
        dlg.add_response("save", "保存")
        entry_box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=6)
        entry_box.set_margin_start(12)
        entry_box.set_margin_end(12)
        e_base = Gtk.Entry()
        e_base.set_text(self.conf.get("base_url", DEFAULT_BASE))
        e_base.set_placeholder_text("API base URL")
        e_key = Gtk.Entry()
        e_key.set_visibility(False)
        e_key.set_text(self.conf.get("api_key", ""))
        e_key.set_placeholder_text("DeepSeek API Key")
        e_model = Gtk.Entry()
        e_model.set_text(self.conf.get("model", "deepseek-chat"))
        e_model.set_placeholder_text("model (deepseek-chat)")
        for w in (e_base, e_key, e_model):
            entry_box.append(w)
        dlg.set_extra_child(entry_box)

        def on_resp(_d, r):
            if r == "save":
                self.conf = {"base_url": e_base.get_text().strip() or DEFAULT_BASE,
                             "api_key": e_key.get_text().strip(),
                             "model": e_model.get_text().strip() or "deepseek-chat"}
                save_conf(self.conf)
                self._append("[系统] API 设置已保存。\n")
        dlg.connect("response", on_resp)
        dlg.present()

    def _append(self, text):
        end = self.buf.get_end_iter()
        self.buf.insert(end, text + "\n")
        mark = self.buf.create_mark(None, self.buf.get_end_iter(), False)
        self.view.scroll_mark_onscreen(mark)

    def _confirm(self, prompt):
        loop = GLib.MainLoop()
        result = {"ok": False}
        dlg = Adw.MessageDialog(transient_for=self, heading="AI 请求操作",
                                body=prompt)
        dlg.add_response("deny", "拒绝")
        dlg.add_response("allow", "允许")
        dlg.set_response_appearance("allow", Adw.ResponseAppearance.DESTRUCTIVE)

        def on_resp(_d, r):
            result["ok"] = (r == "allow")
            loop.quit()
        dlg.connect("response", on_resp)
        dlg.present()
        loop.run()
        return result["ok"]

    def on_send(self, _w):
        if self.busy:
            return
        text = self.entry.get_text().strip()
        if not text:
            return
        if not self.conf.get("api_key"):
            self._append("[系统] 请先在右上角设置 API Key。")
            return
        self.entry.set_text("")
        self._append("你: " + text)
        self.messages.append({"role": "user", "content": text})
        self.busy = True
        self.send_btn.set_sensitive(False)
        self._round = 0
        self._step()

    def _step(self):
        if self._round >= 8:
            self._done()
            return
        self._round += 1
        threading.Thread(target=self._request_worker, daemon=True).start()

    def _request_worker(self):
        try:
            resp = api_chat(self.conf["base_url"], self.conf["api_key"],
                            self.conf.get("model", "deepseek-chat"),
                            self.messages)
            GLib.idle_add(self._on_response, resp, None)
        except Exception as exc:  # noqa: BLE001
            GLib.idle_add(self._on_response, None, str(exc))

    def _on_response(self, resp, err):
        if err:
            self._append("[错误] " + err)
            self._done()
            return False
        msg = resp["choices"][0]["message"]
        self.messages.append(msg)
        content = msg.get("content") or ""
        if content:
            self._append("AI: " + content)
        calls = msg.get("tool_calls") or []
        if not calls:
            self._done()
            return False
        runner = ToolRunner(self._confirm)
        for call in calls:
            fn = call["function"]
            name = fn["name"]
            try:
                args = json.loads(fn.get("arguments") or "{}")
            except ValueError:
                args = {}
            self._append(f"[工具] {name} {json.dumps(args, ensure_ascii=False)}")
            result = runner.run(name, args)
            self.messages.append({
                "role": "tool", "tool_call_id": call.get("id", ""),
                "content": json.dumps(result, ensure_ascii=False)})
            self._append("[结果] " +
                         json.dumps(result, ensure_ascii=False)[:1200])
        GLib.idle_add(self._step)
        return False

    def _confirm(self, prompt):
        result = {"ok": False}
        loop = GLib.MainLoop()
        dlg = Adw.MessageDialog(transient_for=self, heading="AI 请求操作",
                                body=prompt)
        dlg.add_response("deny", "拒绝")
        dlg.add_response("allow", "允许")
        dlg.set_response_appearance("allow", Adw.ResponseAppearance.DESTRUCTIVE)

        def on_resp(_d, r):
            result["ok"] = (r == "allow")
            loop.quit()
        dlg.connect("response", on_resp)
        dlg.present()
        loop.run()
        return result["ok"]

    def _done(self):
        self.busy = False
        self.send_btn.set_sensitive(True)
        return False


class App(Adw.Application):
    def __init__(self):
        super().__init__(application_id=APP_ID)

    def do_activate(self):
        AIChat(self).present()


if __name__ == "__main__":
    App().run(sys.argv)
