savedcmd_vgpu_full.mod := printf '%s\n'   vgpu_full.o | awk '!x[$$0]++ { print("./"$$0) }' > vgpu_full.mod
