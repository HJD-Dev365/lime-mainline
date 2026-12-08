# 普通版预装应用（daily apps preset）

面向普通用户的常用应用列表，随通用版镜像/安装脚本提供。私人应用不在此列。

## 已包含

| 应用 | 包名 | 说明 |
|---|---|---|
| 日历 | `gnome-calendar` | 本地/在线日历 |
| 天气 | `gnome-weather` | 需要联网（OpenWeather/系统位置） |
| 录音机 | `gnome-sound-recorder` | 依赖麦克风（见下方已知问题） |
| 相机 | `megapixels` | pmOS 相机应用；**传感器驱动尚未完成**，当前无画面 |
| 浏览器 | `firefox` | aarch64 原生 Firefox |

## 已知限制

- **相机**：megapixels 已预装，但 S5KGM2/OV8856 等传感器驱动还没做完
  （CAMSS 管线本身已通），目前打开会没有画面。
- **录音机**：应用可用，但麦克风受 DSP 数据流问题影响（见 `patches/audio-wip`），
  暂时录不到声音。
- **指南针/磁力计：不可用**。本机磁力计在 Qualcomm SSC（ADSP 传感器核）里，
  原厂 DTB 没有 AP I2C 磁力计节点，主线也没有 SSC 驱动；AP 侧 I2C 上只有
  背光芯片（LM36923）。因此没有预装指南针应用。
- **Edge / Via 浏览器**：二者均为 Android/Windows 应用，aarch64 Linux 上
  没有原生版本。普通版使用 **Firefox**（另可保留 GNOME Web/Epiphany）。

## Firefox 竖屏适配（已应用）

桌面版 Firefox 的界面在 432px 宽的手机竖屏下会溢出屏幕右侧。预置
`firefox-user.js`（安装到 Firefox profile 的 `user.js`）适配：

```sh
PROFILE=$(ls -d ~/.config/mozilla/firefox/*.default-release | head -1)
install -Dm644 firefox-user.js "$PROFILE/user.js"
```

包含：
- `layout.css.devPixelsPerPx=0.95`：界面缩放到手机宽度（0.95 是实测最大不溢出值；
  0.8 更小更保险，1.0 会超出屏幕右侧被裁）
- `security.sandbox.content.level=0`：本移植内核下 bwrap 无法挂载 /proc，
  关闭内容沙箱（Firefox 会显示一条安全提示条，属正常）
- `widget.wayland-text-input-v1/v3.enabled=true`：尝试启用 Wayland 输入法
  （见下方“已知限制”第 4 条——本机 Phosh 的自动键盘仍不工作）

## 输入法（屏幕键盘）说明

本移植的 Phosh/phoc 虽然导出了 `zwp_text_input_manager_v3`，但
**text-input → 屏幕键盘自动弹起链路不工作**（试过 phosh-osk-stevia 与
squeekboard 均无法自动弹出；已排除外接键盘干扰）。因此：

- **WebKit 壳应用**（DeepSeek、哔哩哔哩、番茄小说）内置了 focus→OSK 桥接，
  点输入框会自动弹出/收起键盘，体验正常。
- **原生 GTK 应用**（Firefox、日历、天气等）需要手动点「显示键盘」应用，
  或后续给 Phosh 修 text-input 集成。

## 安装

```sh
sudo sh apps-common.sh
```
