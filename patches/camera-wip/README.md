# Camera work-in-progress (CAMSS on SM6115) — 2026-12-07

## Status: camera ISP pipeline probes successfully

The SM6115 camera hardware is **register/IRQ/IOMMU-compatible with QCM2290**
(verified against the vendor DTB):

| block | vendor DTB | upstream qcm2290 (agatti) |
|---|---|---|
| CPAS/top | 0x5c11000, IRQ 159 | 0x5c11000 |
| CSID0 | 0x5c6e000, IRQ 210 | same |
| CSID1 | 0x5c75000, IRQ 212 | same |
| CSIPHY0 | 0x5c52000, IRQ 72 | same |
| CSIPHY1 | 0x5c53000, IRQ 73 | same |
| TFE/VFE0 | IRQ 211 | vfe0 @0x5c6f000 |
| TFE/VFE1 | IRQ 213 | vfe1 @0x5c76000 |
| IOMMU SIDs | 0x400/0x800/0x820/0x840 | same |
| camnoc icc | hf_mnoc/sf_mnoc | same |

So the upstream `qcom,qcm2290-camss` driver can be reused as-is; only the
SM6115 GCC clock IDs / CAMSS top GDSC / SM6115 interconnect nodes are needed
(clock names in the GCC header match the upstream list).

`sm6115-lime-camss.dtsi` adds the camss node. The shipped kernel's
`qcom-camss.ko` (VIDEO_QCOM_CAMSS=m) probes it successfully:

```
qcom-camss 5c11000.camss: supply vdd-csiphy-1p2 not found, using dummy regulator
qcom-camss 5c11000.camss: supply vdd-csiphy-1p8 not found, using dummy regulator
# /dev/media0, /dev/video0..7, 12 v4l-subdevs:
msm_csiphy0/1, msm_csid0/1, msm_vfe0/1_pix, msm_vfe0/1_rdi0..2
```

Boot image with this DTB: `pmos-boot-testA4-camss.img`
(kernel unchanged; camss module blacklisted by /etc/modprobe.d/blacklist-camera.conf,
loaded manually with `modprobe qcom_camss`).

## Next steps

1. Add CSIPHY regulators to the camss node (`vdd-csiphy-1p2`, `vdd-csiphy-1p8`;
   vendor uses PM6125 rails). Check vendor DTB cam-csiphy supplies.
2. CCI (`qcom,cci` at 0x5c1b000, IRQ 206, vendor calls it "qcom,cci-v1.2"):
   mainline i2c-qcom-cci has no sm6115 compatible; map it to the v1.5/v2 data
   and build the module against the running kernel config.
3. Identify the sensors. Vendor DTB shows 5 qcom,cam-sensor nodes:
   main (csiphy0, actuator+flash+eeprom), front (csiphy2), macro/depth
   (csiphy1/2, flash). Public specs: main 48MP Samsung S5KGM2 (no mainline
   driver), ultrawide 8MP and front 8MP are likely OV8856 (mainline has an
   OV8856 driver). Mainline sensor drivers would need to be built as modules
   against the running kernel config too.
4. Power/mclk/reset GPIOs for the sensors are in the vendor DTB (see
   `qcom,cam-sensor*` nodes: CAMIF_MCLK0/1/3, CAM_RESET, AVDD/DVDD enables).

## Caveat

The test device's display/touch hardware is suspected to be failing, so
camera testing is done over SSH (capture to file) rather than on screen.
