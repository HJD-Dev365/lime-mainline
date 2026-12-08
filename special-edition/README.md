# Lime 特供版（超频/性能控制）— 单开分支

> ⚠️ **严重警告：本分支的 GPU 超频功能超出芯片原厂规格，可能造成设备过热、
> 电池鼓包、系统崩溃、数据丢失、硬件永久损坏，并使保修失效。使用风险完全
> 自负。如果不能接受，请留在 `main` 分支。**

本分支基于主线移植成果（pmOS 7.2.3 内核 + lime DTB），额外提供：

1. **GPU 超频（实验性，本机不稳定）**：Adreno 610 原厂最高 950 MHz
   （本机 speed bin 2）。DTS 中已加入 980 / 1050 MHz OPP
   （`kernel/gpu-oc.patch`），但**本机实测 980/1050 会导致 Adreno
   初始化超时（`adreno_idle timeout` / `gpu hw init failed: -22`），
   Phosh 无法启动**。因此默认 DTB 不启用 OC，App 也不默认提供这两档；
   补丁与实验记录保留在本分支，供换机或后续研究使用。
2. **CPU 性能调优**：CPU **不能真正超频** —— SM6115 的 CPU 频率来自
   EPSS 硬件 LUT，LUT 寄存器经实测为**只读**（见下文诊断记录），所以只
   提供调度策略/频率上下限调整（省电/均衡/性能档）。
3. **系统应用**：“Lime 特供版” GTK4/Adw 应用，可从桌面应用列表打开，
   带风险警告与一键恢复默认。

## 为什么 CPU 不能超频（实测证据）

`/sys/kernel/lime_oc` 诊断模块（`kernel/diagnostics/lime-oc.c`）实测：

| 寄存器 | 写后读回 | 结论 |
|---|---|---|
| perf_state (0x920) | 写入 0x1 → 读回 0x1 | 可写 |
| LUT freq 行 (0x110+i*32) | 写入 0xdeadbeef → 读回原值 | **只读** |
| LUT volt 行 (0x114+i*32) | 写入 → 读回原值 | **只读** |

CPU 频率 = 19.2 MHz × LUT[lval]（LUT 见
`kernel/diagnostics/lut-dump.txt`），LUT 由引导固件填充且 AP 不可写，
因此无法通过改 LUT 增加 CPU 频率。GPU 的 OPP 表在 DTS 中，可以真正超频。

## GPU 超频改动

`kernel/gpu-oc.patch`（相对主线内核 `sm6115.dtsi`）：

```dts
opp-980000000 {
    opp-hz = /bits/ 64 <980000000>;
    required-opps = <&rpmpd_opp_turbo_plus>;
    opp-supported-hw = <0x7>;   /* was 0x3：让 speed bin 2 也能用 980 MHz */
};

opp-1050000000 {
    opp-hz = /bits/ 64 <1050000000>;
    required-opps = <&rpmpd_opp_turbo_plus>;
    opp-supported-hw = <0x7>;
};
```

构建 DTB 并刷入后，`/sys/class/devfreq/5900000.gpu/available_frequencies`
增加 `980000000 1050000000`（已实测）。

### 实测结论（本机，2026-12-08）

| 配置 | 结果 |
|---|---|
| 默认最高 980 MHz | GPU 初始化超时，Phosh 起不来 |
| 默认最高 1050 MHz | 同上（`adreno_idle timeout`） |
| 启动时用 udev 规则钳制到 950（`etc/50-lime-gpu-clamp.rules`） | 钳制执行了，但 Adreno 仍初始化失败 |
| 恢复 950（stock DTB） | GPU 正常、Phosh 正常 |

> 结论：本机（speed bin 2）的 Adreno 610 无法稳定跑 980/1050 MHz，
> GPU 超频在本机不可用。若换到 bin 0/1 机器可再试本补丁。

## 安装（设备上，root）

```sh
sh install.sh
```

安装内容：
- `/usr/local/sbin/lime-oc-ctl`（唯一允许 sudo 免密执行的 helper）
- `/usr/local/bin/lime-oc`（GTK4/Adw 应用）
- 桌面项 + 图标（应用列表里的“Lime 特供版”）
- `/etc/sudoers.d/lime-oc`（只放行上述 helper）
- 卸载：删除以上文件和 `/etc/sudoers.d/lime-oc`

## 使用

打开“Lime 特供版”：
- CPU 档位：省电 / 均衡 / 性能（固定最高频）
- GPU 最高频率：原厂 950 MHz / 性能模式（锁定 950）
- “应用”写入 sysfs；“恢复默认”回到原厂设置

命令行也可用：

```sh
sudo lime-oc-ctl status
sudo lime-oc-ctl gpu simple_ondemand 1050000000
sudo lime-oc-ctl cpu performance 1804800 2016000
sudo lime-oc-ctl restore
```

## 已知限制与风险

- GPU 1050 MHz 是否能在长时间高负载下稳定取决于芯片体质，可能花屏/死机。
- 本机 EPSS CPU LUT 只读，CPU 频率上限仍为 1.8048/2.016 GHz。
- 超频不改变电压档位（GPU 使用 rpmpd turbo_plus 最高档），硅片电压余量有限。
- 温度无法从该工具读取/限制；长时间高负载请自行留意机身温度。

## AI 手机助手（特供版独占功能）

普通版不含此功能（有争议），仅存在于本分支。

- `app/lime-ai-app.py`：GTK4/Adw 聊天式 Agent，使用 **DeepSeek Chat
  Completions API**（function calling）驱动，模型可以直接查询手机状态并对
  手机执行受控操作（改亮度、CPU 档位、GPU 上限、打开应用、截图）。
- `app/lime-query`：查询/控制工具层，AI 与人类共用：
  ```sh
  lime-query info              # 查询 CPU/GPU/电池/温度/网络…
  lime-query info cpu battery --json
  sudo lime-query do set-brightness 120
  sudo lime-query do set-cpu-preset perf
  sudo lime-query do set-gpu-limit 950
  sudo lime-query do screenshot /tmp/s.png
  ```
- API Key 在 App 右上角设置，保存在 `~/.config/lime-se/ai.json`（0600）；
  设备 CA 证书不完整，安装包内附 `ca-certificates.crt` 供 TLS 使用。
- 所有修改类操作都会先弹窗确认；模型只能调用白名单工具。
- 设计参考 DeepSeek 开源的 agent 体系
  （<https://github.com/deepseek-ai/deepseek-harness>），但本实现是
  postmarketOS/GTK4 上的轻量独立版本（不运行 Node/Web GUI）。

> ⚠️ 让 AI 操作设备可能导致误操作/隐私风险，本功能默认不进入普通版。

## 图形化 DeepSeek 客户端（官方开源 chat-demo，MIT）

官方开源了对话客户端前端 **deepseek-ai/chat-demo**
（<https://github.com/deepseek-ai/chat-demo>，MIT），社区的 Android APK 就是把它
套在 WebView 里。本分支把它做成 **postmarketOS/Phosh 上的图形化应用**：

- 内置官方静态构建（v0.1.4，`app/chat-demo/`）
- `app/lime-deepseek-app.py`：**原生 GTK4 + WebKitGTK 6.0 窗口**，自带
  127.0.0.1:8092 的仅本机静态服务；Phosh 应用列表里显示“DeepSeek”，
  真正的应用窗口（无浏览器界面）
- 已验证的坑：本机内核无法在 WebKit 的 bubblewrap 沙箱里挂载 /proc，
  所以启动时设置 `WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1`（与
  Epiphany 在 run-phosh.sh 里的处理一致）
- 截图见 `docs/deepseek-app-screenshot.png`
- API Key 在客户端设置里填写，保存在 WebKit 的站点数据（本机 localStorage）
- 安装脚本同时把完整 Mozilla CA bundle 装到 `/etc/ssl/certs/ca-certificates.crt`
  （原文件备份为 `.orig-broken`），这样 WebKit 才能用 TLS 连 api.deepseek.com
- 卸载：删除 `/usr/share/lime-deepseek`、`/usr/local/bin/lime-deepseek`、
  桌面项与图标

> 说明：对话客户端本身是官方 MIT 开源代码；“AI 操作手机”已**内嵌进本应用**
> （顶栏「AI 助手」按钮），属于特供版功能（普通版不包含，有争议）。

### AI 助手已合并进 DeepSeek 应用

同一个窗口内有两个页面，用顶栏按钮切换：

- **对话**：官方 DeepSeek 客户端（`app/chat-demo/`，本地 127.0.0.1:8092 服务）
- **AI 助手**：`app/assistant.html`（内嵌页面）+ `app/lime-ai-server.py`
  （本地后端 127.0.0.1:8093，仅监听 loopback，带 CORS 供页面调用）
  - 查询设备状态（CPU/GPU/电池/温度/显示/网络/存储/蓝牙）
  - 受控操作：调亮度、CPU 档位、GPU 上限、打开应用、截图
  - 修改类操作在页面内弹窗确认（不依赖 WebKit 原生 confirm）
  - 快速按钮：查看设备状态 / 调亮度 150 / CPU 性能模式 / 截屏
  - 顶栏「检查」按钮仍可校验 DeepSeek API Key
- 截图：`docs/deepseek-ai-merged.png`

后端随应用自动启动（包装器检查 8093 端口，未启动则拉起
`/usr/local/lib/lime-ai-server.py`）。

## 文件

```
app/        应用（OC 调优 + AI 助手 + 官方 DeepSeek 客户端）、helper、桌面项、图标
etc/        CA 证书 bundle、udev GPU 钳制规则
kernel/gpu-oc.patch       GPU OPP 超频补丁
kernel/diagnostics/       EPSS LUT 诊断模块与 dump（只读研究用）
install.sh   设备安装脚本
```
