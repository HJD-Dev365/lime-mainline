#!/usr/bin/env python3
"""DeepSeek — native GTK4/WebKit window for the official open-source
DeepSeek client (deepseek-ai/chat-demo, MIT).

The client is a static SPA.  This app serves the bundled files on
127.0.0.1 and displays them in a WebKit view, so it behaves like a normal
application window in Phosh (no browser chrome, persists API key in the
WebKit data directory).
"""
import os
import socket
import subprocess
import sys
import time

# The hobby-port kernel cannot mount /proc inside WebKitGTK's bubblewrap
# sandbox ("Can't mount proc on /proc"), which also breaks xdg-dbus-proxy.
os.environ.setdefault("WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS", "1")
os.environ.setdefault("WEBKIT_FORCE_SANDBOX", "0")

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("WebKit", "6.0")
from gi.repository import Gtk, WebKit  # noqa: E402

ROOT = "/usr/share/lime-deepseek"
PORT = 8092
URL = f"http://127.0.0.1:{PORT}/"
ASSISTANT_URL = URL + "assistant.html"
AI_PORT = 8093


def port_open(port):
    with socket.socket() as s:
        s.settimeout(0.3)
        return s.connect_ex(("127.0.0.1", port)) == 0


def ensure_server(port=PORT, argv=None, cwd=None):
    if port_open(port):
        return None
    proc = subprocess.Popen(
        argv or [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1"],
        cwd=cwd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(60):
        if port_open(port):
            break
        time.sleep(0.1)
    return proc


def ensure_ai_server():
    return ensure_server(
        AI_PORT,
        argv=[sys.executable, "/usr/local/lib/lime-ai-server.py", str(AI_PORT)])


JS_OPEN_SETTINGS = """
(() => {
  const pick = (re) => [...document.querySelectorAll('button')]
    .filter((b) => re.test(b.textContent + ' ' + (b.getAttribute('aria-label') || '')))
    .pop();
  const gear = pick(/设置|Settings/);
  if (gear) { gear.click(); return 'ok'; }
  const menu = [...document.querySelectorAll('button')].find(
    (b) => /menu|菜单/i.test((b.getAttribute('aria-label') || '') + ' ' + b.textContent));
  if (menu) {
    menu.click();
    setTimeout(() => {
      const g = [...document.querySelectorAll('button')]
        .find((b) => /设置|Settings/.test(b.textContent + ' ' +
                 (b.getAttribute('aria-label') || '')));
      if (g) g.click();
    }, 400);
    return 'menu';
  }
  return 'notfound';
})()
"""

JS_CHECK_CONNECTION = """
(() => {
  const pick = (re) => [...document.querySelectorAll('button')]
    .filter((b) => re.test(b.textContent + ' ' + (b.getAttribute('aria-label') || '')))
    .pop();
  const gear = pick(/设置|Settings/);
  if (gear) gear.click();
  setTimeout(() => {
    const dataTab = pick(/数据管理|Data/);
    if (dataTab) dataTab.click();
    setTimeout(() => {
      const check = [...document.querySelectorAll('button')]
        .find((b) => /检查连接|Check connection/.test(b.textContent));
      if (check) check.click();
    }, 500);
  }, 500);
})()
"""


class Window(Gtk.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="DeepSeek")
        self.set_default_size(432, 800)
        self.maximize()

        self.web = WebKit.WebView()
        settings = self.web.get_settings()
        settings.set_enable_javascript(True)
        settings.set_enable_smooth_scrolling(True)

        # Auto show/hide the Phosh OSK.  GTK4 on this image only has the
        # ibus/uim IM modules, so WebKit never triggers Wayland text-input;
        # bridge focus events from the page to the OSK via D-Bus.
        manager = self.web.get_user_content_manager()
        manager.register_script_message_handler("limeOsk")
        manager.connect("script-message-received::limeOsk",
                        self._on_osk_message)

        def _focus_source(tag):
            return ("(function(){document.addEventListener('%s',function(e){"
                    "var t=e.target;var ok=t&&(t.tagName==='INPUT'||t.tagName==='TEXTAREA'||t.isContentEditable);"
                    "var h=window.webkit&&window.webkit.messageHandlers&&window.webkit.messageHandlers.limeOsk;"
                    "if(ok&&h)h.postMessage('show');},true);"
                    "document.addEventListener('focusout',function(){"
                    "var h=window.webkit&&window.webkit.messageHandlers&&window.webkit.messageHandlers.limeOsk;"
                    "if(h)h.postMessage('hide');},true);})();" % tag)
        script = WebKit.UserScript.new(
            _focus_source("focusin"), WebKit.UserContentInjectedFrames.ALL_FRAMES,
            WebKit.UserScriptInjectionTime.END, None, None)
        manager.add_script(script)

        root = Gtk.Box(orientation=Gtk.Orientation.VERTICAL)
        toolbar = Gtk.Box(orientation=Gtk.Orientation.HORIZONTAL, spacing=4)
        toolbar.set_margin_top(4)
        toolbar.set_margin_bottom(4)
        toolbar.set_margin_start(4)
        toolbar.set_margin_end(4)

        btn_settings = Gtk.Button.new_from_icon_name("emblem-system-symbolic")
        btn_settings.set_tooltip_text("打开设置（语言 / 模型 / API Key）")
        btn_settings.connect("clicked", self._inject, JS_OPEN_SETTINGS)
        btn_check = Gtk.Button(label="检查")
        btn_check.set_tooltip_text("测试 API Key 与 api.deepseek.com 的连通性")
        btn_check.connect("clicked", self._inject, JS_CHECK_CONNECTION)
        btn_reload = Gtk.Button.new_from_icon_name("view-refresh-symbolic")
        btn_reload.set_tooltip_text("重新加载")
        btn_reload.connect("clicked", lambda _b: self.web.reload())

        btn_chat = Gtk.Button(label="对话")
        btn_chat.set_tooltip_text("官方 DeepSeek 对话")
        btn_chat.connect("clicked", lambda _b: self.web.load_uri(URL))
        btn_ai = Gtk.Button(label="AI 助手")
        btn_ai.set_tooltip_text("内嵌的手机控制助手（查询/操作本机）")
        btn_ai.connect("clicked", lambda _b: self.web.load_uri(ASSISTANT_URL))

        title = Gtk.Label()
        title.set_hexpand(True)
        title.set_xalign(0)
        toolbar.append(title)
        toolbar.append(btn_chat)
        toolbar.append(btn_ai)
        toolbar.append(btn_settings)
        toolbar.append(btn_check)
        toolbar.append(btn_reload)
        root.append(toolbar)
        root.append(self.web)
        self.web.set_vexpand(True)

        self.web.load_uri(URL)

        # Optional debug hook: LIME_DS_JS="<js>" is evaluated after load.
        script = os.environ.get("LIME_DS_JS")
        if script:
            def on_load(web, event):
                if event == WebKit.LoadEvent.FINISHED:
                    web.evaluate_javascript(
                        script, -1, None, None, None, None, None)
            self.web.connect("load-changed", on_load)

        self.set_child(root)

    def _on_osk_message(self, _manager, js_value):
        try:
            msg = js_value.to_string()
        except Exception:  # noqa: BLE001
            msg = "show"
        action = "hide" if msg == "hide" else "show"
        try:
            subprocess.Popen(["/usr/local/bin/show-keyboard.sh", action],
                             stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        except Exception:  # noqa: BLE001
            pass

    def _inject(self, _button, script):
        self.web.evaluate_javascript(script, -1, None, None, None, None, None)


class App(Gtk.Application):
    def __init__(self):
        super().__init__(application_id="io.github.deepseek.ChatDemo")
        self.server = None

    def do_startup(self):
        Gtk.Application.do_startup(self)
        self.server = ensure_server()
        self.ai_server = ensure_ai_server()

    def do_activate(self):
        win = Window(self)
        win.present()

    def do_shutdown(self):
        Gtk.Application.do_shutdown(self)


if __name__ == "__main__":
    App().run(sys.argv)
