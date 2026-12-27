.section .rodata
.macro file name path
.global \name
.global \name\()_end
.balign 16
\name: .incbin "\path"
\name\()_end: .byte 0
.endm
file app_elf "build/app.elf"
file icon_png "starter/sce_sys/icon0.png"
file param_json "starter/sce_sys/param.json"
