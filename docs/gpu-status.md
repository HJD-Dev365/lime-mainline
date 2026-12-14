# Adreno 610 GPU / 硬件加速 — 根因已找到并修复（2026-12-14）

## 结论

**GPU 现在可以正常初始化，Phosh 跑在 freedreno FD610 GLES2 硬件渲染上，界面流畅。**

根因是 **设备树里残留的 GPU 超频改动**，不是 GMU/GDSC 或 firmware 问题：

```
arch/arm64/boot/dts/qcom/sm6115.dtsi:  gpu_opp_table
  opp-980000000 {
      opp-hz = /bits/ 64 <980000000>;
      required-opps = <&rpmpd_opp_turbo_plus>;
-     opp-supported-hw = <0x7>;   /* 把 980MHz 开放给了 speed bin 2（超频改动） */
+     opp-supported-hw = <0x3>;   /* 原版：只有 speed bin 0/1 才能跑 980MHz */
  };
```

上游注释写着 *"Speed bin 2 can reach 950 Mhz instead of 980 like the rest."*，
这台手机的 GPU 是 **speed bin 2**（最高 950MHz）。`0x7` 让 bin 2 也选到了
980MHz 这个 OPP，GPU 命令处理器（CP）在初始化锁定 980MHz 时卡死：

```
[drm:adreno_idle [msm]] *ERROR* 06010000: timeout waiting to drain ringbuffer 0 rptr/wptr = 0/C
msm_dpu 5e01000.display-controller: [drm:adreno_load_gpu [msm]] *ERROR* gpu hw init failed: -22
```

GPIO 初始化失败 → 没有可用的渲染节点 → Phosh 退回 **pixman 软件渲染**（1080×2340
全靠 CPU 画）→ 界面卡顿。改回 `<0x3>` 后：

```
phoc-wlroots-Message: [render/gles2/renderer.c] Creating GLES2 renderer
phoc-wlroots-Message: Using OpenGL ES 3.2 Mesa ...
phoc-wlroots-Message: GL vendor: freedreno
phoc-wlroots-Message: GL renderer: FD610
```

## 修复方式

1. `src/linux-7.2.3/arch/arm64/boot/dts/qcom/sm6115.dtsi`：
   `opp-980000000` 的 `opp-supported-hw` 改回 `<0x3>`（与 `linux-7.2.3-pristine` 一致）。
2. 重新生成 DTB 并打入 boot 镜像：`pmos-boot-gpu-fix.img`
   （基于 `pmos-boot-wifi-mac.img`，只替换了 DTB 里那个 u32）。
3. 刷入 `boot` 分区（`/dev/sde49`）后重启：
   ```sh
   dd if=pmos-boot-gpu-fix.img of=/dev/sde49 bs=4M conv=fsync
   reboot
   ```

验证：
```sh
dmesg | grep -c "gpu hw init failed"     # 应为 0
cat /run/gpu-status                      # 应为 ok
grep -E "GLES2|GL renderer|pixman" /tmp/phosh-session.log
```

## 其它说明

- **旧的 boot 镜像**（`pmos-boot-wifi-mac.img`、`pmos-boot-bt-final.img` 等 12-08 构建，
  以及 release v0.2 的 `lime-boot-v0.1.img` 之前的超频 DTB）里 DTB 仍是 `0x7`，
  刷它们 GPU 会再次初始化失败（只是回退到软件渲染，不会变砖）。
  请使用 `pmos-boot-gpu-fix.img`。
- `run-phosh.sh` 仍保留自适应兜底：`zz-phosh.start` 在 root 下检查 dmesg 并把结果
  写到 `/run/gpu-status`，GPU 真的失败时 `run-phosh.sh` 才切 pixman+cairo
  （`dmesg` 对普通用户不可读，不能在 run-phosh.sh 里直接查）。
- CPU 频率调度本身正常（schedutil：小核 300M–1.8G、大核 300M–2.0G）；
  之前的“CPU 调度有问题”的体感来自软件渲染，GPU 恢复后不再卡。
- 历史上还出现过 `sm6115-gpucc: sync_state pending due to 596a000.gmu` 的告警，
  但它是噪声，GPU 正常时也存在，与本次故障无关。
