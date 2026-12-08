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

## 安装

```sh
sudo sh apps-common.sh
```
