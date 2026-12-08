#!/usr/bin/env python3
"""Lime Special Edition: CPU/GPU tuning application.

WARNING: overclocking can overheat or permanently damage the device.
Use at your own risk.
"""
import json
import os
import subprocess
import sys

import gi

gi.require_version("Gtk", "4.0")
gi.require_version("Adw", "1")
from gi.repository import Adw, Gtk, GLib  # noqa: E402

APP_ID = "io.github.lime.SpecialEdition"
HELPER = "/usr/local/sbin/lime-oc-ctl"
CONF_DIR = os.path.expanduser("~/.config/lime-se")
ACK_FILE = os.path.join(CONF_DIR, "warning-ack")

CPU_PRESETS = {
    "power-save": ("schedutil", "300000", "1305600", "1804800"),
    "balanced":   ("schedutil", "300000", "1804800", "2016000"),
    "perf":       ("performance", "1804800", "1804800", "2016000"),
}
GPU_OPTS = {
    "stock":  ("simple_ondemand", "950000000", "原厂 950 MHz"),
    "oc980":  ("simple_ondemand", "980000000", "980 MHz（需 OC DTB，本机不稳定）"),
    "perf":   ("performance", "950000000", "性能模式（锁定 950 MHz）"),
}

DISCLAIMER = (
    "<b>警告：超频有风险</b>\n\n"
    "本工具会修改 CPU/GPU 工作频率与调度策略。可能导致：\n"
    "• 设备过热、耗电增加\n"
    "• 系统不稳定、应用崩溃、数据丢失\n"
    "• 硬件永久损坏、失去保修\n\n"
    "GPU 1050 MHz 档位超出芯片原厂规格，长时间使用风险更高。\n"
    "一切后果自负。"
)


def run_helper(*args, check=False):
    try:
        out = subprocess.run(["sudo", "-n", HELPER, *args],
                             capture_output=True, text=True, check=check,
                             timeout=15)
        return out.stdout.strip()
    except Exception as exc:  # noqa: BLE001
        return f"error: {exc}"


class Window(Adw.ApplicationWindow):
    def __init__(self, app):
        super().__init__(application=app, title="Lime 特供版")
        self.set_default_size(420, 560)

        box = Gtk.Box(orientation=Gtk.Orientation.VERTICAL, spacing=0)
        header = Adw.HeaderBar()
        box.append(header)

        warn = Gtk.Label()
        warn.set_markup(
            "<span foreground='#c01c28'><b>⚠ 超频可能导致设备损坏 / 数据丢失 — 风险自负</b></span>")
        warn.set_wrap(True)
        warn.set_margin_top(8)
        warn.set_margin_bottom(8)
        warn.set_margin_start(12)
        warn.set_margin_end(12)
        box.append(warn)

        page = Adw.PreferencesPage()
        box.append(page)

        cpu_group = Adw.PreferencesGroup(title="CPU")
        cpu_group.set_description(
            "本机 CPU 频率由硬件 LUT 固定（只读），无法真正超频；"
            "这里提供调度与频率策略调整。")
        self.cpu_row = Adw.ActionRow(title="性能档位")
        self.cpu_drop = Gtk.DropDown.new_from_strings(
            ["省电", "均衡（默认）", "性能（固定最高频）"])
        self.cpu_row.add_suffix(self.cpu_drop)
        cpu_group.add(self.cpu_row)
        page.add(cpu_group)

        gpu_group = Adw.PreferencesGroup(title="GPU")
        gpu_group.set_description(
            "Adreno 610 原厂最高 950 MHz。实验性的 980/1050 MHz 档位需要额外 OC DTB，且本机实测不稳定（GPU 初始化失败），默认不提供。")
        self.gpu_row = Adw.ActionRow(title="GPU 最高频率")
        self.gpu_drop = Gtk.DropDown.new_from_strings(list(
            o[2] for o in GPU_OPTS.values()))
        self.gpu_row.add_suffix(self.gpu_drop)
        gpu_group.add(self.gpu_row)
        page.add(gpu_group)

        apply_btn = Gtk.Button(label="应用")
        apply_btn.add_css_class("suggested-action")
        apply_btn.set_margin_top(12)
        apply_btn.set_margin_bottom(12)
        apply_btn.set_margin_start(12)
        apply_btn.set_margin_end(12)
        apply_btn.connect("clicked", self.on_apply)
        box.append(apply_btn)

        restore_btn = Gtk.Button(label="恢复默认")
        restore_btn.set_margin_bottom(12)
        restore_btn.set_margin_start(12)
        restore_btn.set_margin_end(12)
        restore_btn.connect("clicked", self.on_restore)
        box.append(restore_btn)

        self.status = Gtk.Label(label="")
        self.status.set_wrap(True)
        self.status.set_margin_bottom(12)
        self.status.set_margin_start(12)
        self.status.set_margin_end(12)
        box.append(self.status)

        self.set_content(box)
        self.refresh_status()

    def refresh_status(self):
        out = run_helper("status")
        self.status.set_text(out or "(无状态)")

    def on_apply(self, _btn):
        preset = list(CPU_PRESETS.values())[self.cpu_drop.get_selected()]
        run_helper("cpu", *preset)
        gpu = list(GPU_OPTS.values())[self.gpu_drop.get_selected()]
        run_helper("gpu", gpu[0], gpu[1])
        self.refresh_status()

    def on_restore(self, _btn):
        run_helper("restore")
        self.refresh_status()


class App(Adw.Application):
    def __init__(self):
        super().__init__(application_id=APP_ID)

    def do_activate(self):
        win = Window(self)
        if not os.path.exists(ACK_FILE):
            os.makedirs(CONF_DIR, exist_ok=True)
            dlg = Adw.MessageDialog(
                transient_for=win, heading="风险警告",
                body=DISCLAIMER.replace("\n", "\n"))
            dlg.add_response("cancel", "取消")
            dlg.add_response("ok", "我已知晓，继续")
            dlg.set_response_appearance("ok", Adw.ResponseAppearance.DESTRUCTIVE)

            def on_resp(_d, resp):
                if resp == "ok":
                    with open(ACK_FILE, "w") as f:
                        f.write("ack\n")
                else:
                    win.close()

            dlg.connect("response", on_resp)
            dlg.present()
        win.present()


if __name__ == "__main__":
    App().run(sys.argv)
