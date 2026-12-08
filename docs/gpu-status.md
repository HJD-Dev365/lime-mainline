# Adreno 610 GPU 初始化不稳定（2026-12-08 状态）

## 现象

- 部分开机 GPU 初始化失败，dmesg：
  ```
  adreno_idle: timeout waiting to drain ringbuffer 0 rptr/wptr = 0/C
  gpu hw init failed: -22
  sm6115-gpucc: sync_state() pending due to 596a000.gmu
  ```
- GPU 失败时 Phosh 起不来（phoc/GTK4 需要 GL），表现为**黑屏/无桌面**，
  greetd 最终 "crashed"。

## 当前缓解（已应用到设备与 device-files）

1. `/etc/local.d/display.start`（仓库 device-files 版本）：**sleep 20 后**再
   `modprobe panel-xiaomi-lime-nt36672d-xinli` + `msm`，避免 DSI/GPU 时序问题。
   ⚠️ 当天曾发现该文件被改名为 `.bak` 导致 msm 走 udev 冷插拔提前加载，
   GPU 连续失败；恢复后配合软件渲染，桌面恢复。
2. `run-phosh.sh` 强制软件渲染（稳定优先）：
   ```sh
   export WLR_RENDERER=pixman
   export WLR_RENDERER_ALLOW_SOFTWARE=1
   export GSK_RENDERER=cairo
   export LIBGL_ALWAYS_SOFTWARE=1
   ```
   代价：界面较慢（CPU 渲染）；好处：GPU 失败也能进桌面。
3. 已停用 `50-lime-gpu-clamp.rules`（devfreq max_freq 写入，疑似与 GPU
   初始化竞争）。

## 下次要做的（恢复硬件渲染）

1. 查明 `gpu hw init failed -22` 的根因：
   - gmu wrapper (`596a000.gmu`, compatible `qcom,adreno-gmu-wrapper`) 在
     mainline 无驱动，靠 gpu 节点 `qcom,gmu` phandle；检查 gpucc
     sync_state / GDSC (GPU_CX/GX) 是否真的打开；
   - 对比 GPU 正常启动的 boot（当天早些时候有成功案例）与失败 boot 的
     dmesg 差异；
   - 检查 GPU speed_bin nvmem 读取、OPP 表、zap shader 加载顺序。
2. GPU 稳定后删除 run-phosh.sh 里的强制软件渲染，恢复硬件加速
   （Waydroid 也需要它）。

## 已知正常时的状态

GPU 正常时 `adreno 5900000.gpu: bound ... a3xx_ops`，Phosh 通过 GLES2
渲染，界面流畅。
