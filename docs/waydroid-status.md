# 在 lime 上跑 APK（Waydroid 容器）状态

> 结论（2026-12-08）：**已搁置**。组件和镜像全部就绪，Android 也能启动到
> SurfaceFlinger/zygote，但被本移植的 **Adreno GPU 初始化不稳定**卡住：
> SurfaceFlinger 需要 GLES（Skia render engine），GPU 不可用时直接崩溃，
> Android framework 起不来。等 GPU 驱动稳定后再继续。

## 为什么用 Waydroid

Waydroid 是**LXC 容器**而不是模拟器：APK 里的 ARM64 指令直接在 SoC 上执行，
没有指令翻译，性能≈原生 Android（大量中低端机都是这么跑的）。这台机器实际
6GB RAM + 8GB swap，内存足够。

## 已完成的部分

在设备上安装并配置好了：

- Alpine `waydroid 1.6.3`（+ openrc/pyc）、`lxc 7.0.0`、`gbinder-python` 等依赖
- 内核所需功能：`CONFIG_ANDROID_BINDER_IPC=y`（/dev/binder、/dev/hwbinder、
  /dev/vndbinder 都在）、cgroup2、namespaces、memfd、overlayfs、tun、PSI 都已具备
- **未启用 `CONFIG_ANDROID_BINDERFS` / `CONFIG_ASHMEM`**：静态 binder 节点
  足够（Waydroid 检测到节点就跳过 binderfs），ashmem 由 memfd 兜底
- 镜像：`dragon-waydroid/dragon-waydroid-builds` 的 **LOS 21 / Android 14 arm64**
  构建（专为 Qualcomm mainline 设备，minigbm_gbm_mesa gralloc），解压到
  `/etc/waydroid-extra/images/{system,vendor}.img`
- `waydroid init -f` 成功（vendor_type=MAINLINE，使用预装镜像）
- `waydroid-container` + `waydroid session start` 能 RUNNING，Android 的
  init/zygote/surfaceflinger/netd/audioserver 都能拉起

## 卡住的地方：Adreno GPU

```
[lxc] surfaceflinger: SkiaRenderEngine::drawLayersInternal / primeShaderCache
      -> __android_log_assert -> abort            (SIGABRT，容器内日志)
主机 dmesg：
adreno_idle: timeout waiting to drain ringbuffer 0 rptr/wptr = 0/C
gpu hw init failed: -22
sm6115-gpucc: sync_state() pending due to 596a000.gmu
```
这次开机 GPU 初始化失败 313 次。`596a000.gmu`（GMU wrapper）在 mainline
里本来就没有驱动（靠 gpu 节点 `qcom,gmu` phandle 引用），但 gpucc 的
sync_state 一直 pending → GPU 时钟/电源状态不对 → CP ringbuffer 不响应。

**该问题同时影响主机 Phosh**：GPU 失败时 phoc 起不来（表现为开机没桌面）。

## 缓解措施（已并入 device-files）

`/usr/local/bin/run-phosh.sh` 里加：

```sh
export WLR_RENDERER_ALLOW_SOFTWARE=1
```

这样 GPU 可用时走硬件渲染，GPU 初始化失败时 wlroots 自动回退 pixman 软件渲染，
Phosh 至少能起来（慢但可用）。GTK4 应用没强制 `GSK_RENDERER`，会自动回退。

## 后续若要继续

1. 先修 GPU 初始化稳定性（受益的不止 Waydroid，普通版 UI 也受益）
2. 恢复（已从开机启动项移除，需要手动）：
   ```sh
   rc-service waydroid-container start
   # 用户会话里（需要 XDG_RUNTIME_DIR/WAYLAND_DISPLAY/DBUS_SESSION_BUS_ADDRESS）
   waydroid session start &
   waydroid show-full-ui
   ```
3. 装 APK：`waydroid app install xxx.apk`，启动：`waydroid app launch <包名>`
4. 注意：`waydroid-container` 开机自启会改变启动时序，导致 GPU 初始化更容易失败；
   建议 Phosh 起来后再手动启动。
