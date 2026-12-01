== Device status update (November 2026) ==

The device now boots Nura with the following functionality:

* Screen works (NT36672D Xinli v2 panel + PM6125 LPG backlight).
* USB networking and SSH work.
* Touch driver (Novatek NT36672A over SPI) probes and registers an input device;
  firmware download for the host-download part is still being debugged.
* WiFi power rails fixed; WCN3990 QMI service still missing.

UART: the two test pads (T = MSM_UART_TX, R = MSM_UART_RX) were confirmed; 115200 8N1.
Connect T to the adapter RX (1.8 V logic, use a divider for the adapter TX if needed).

More details and patches: https://github.com/HJD-Dev365/lime-mainline
