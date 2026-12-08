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


def port_open(port):
    with socket.socket() as s:
        s.settimeout(0.3)
        return s.connect_ex(("127.0.0.1", port)) == 0


def ensure_server():
    if port_open(PORT):
        return None
    proc = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(PORT), "--bind", "127.0.0.1"],
        cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if port_open(PORT):
            break
        time.sleep(0.1)
    return proc


class Window(Gtk.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="DeepSeek")
        self.set_default_size(432, 800)
        self.maximize()
        self.web = WebKit.WebView()
        settings = self.web.get_settings()
        settings.set_enable_javascript(True)
        settings.set_enable_smooth_scrolling(True)
        self.web.load_uri(URL)
        # Optional debug hook: LIME_DS_JS="<js>" is evaluated after load, used
        # by the maintainer to screenshot/verify UI states remotely.
        script = os.environ.get("LIME_DS_JS")
        if script:
            def on_load(web, event):
                if event == WebKit.LoadEvent.FINISHED:
                    web.evaluate_javascript(
                        script, -1, None, None, None, None, None)
            self.web.connect("load-changed", on_load)
        self.set_child(self.web)


class App(Gtk.Application):
    def __init__(self):
        super().__init__(application_id="io.github.deepseek.ChatDemo")
        self.server = None

    def do_startup(self):
        Gtk.Application.do_startup(self)
        self.server = ensure_server()

    def do_activate(self):
        win = Window(self)
        win.present()

    def do_shutdown(self):
        Gtk.Application.do_shutdown(self)


if __name__ == "__main__":
    App().run(sys.argv)
