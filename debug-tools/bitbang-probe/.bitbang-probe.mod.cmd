savedcmd_bitbang-probe.mod := printf '%s\n'   bitbang-probe.o | awk '!x[$$0]++ { print("./"$$0) }' > bitbang-probe.mod
