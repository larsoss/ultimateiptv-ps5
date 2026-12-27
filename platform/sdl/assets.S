.section .rodata
.macro file name path
.global \name
.global \name\()_end
.balign 16
\name: .incbin "\path"
\name\()_end: .byte 0
.endm
file f400l "assets/fonts/inter-latin-400.ttf"
file f400c "assets/fonts/inter-cyrillic-400.ttf"
file f600l "assets/fonts/inter-latin-600.ttf"
file f600c "assets/fonts/inter-cyrillic-600.ttf"
file f800l "assets/fonts/inter-latin-800.ttf"
file f800c "assets/fonts/inter-cyrillic-800.ttf"
#ifdef __linux__
.section .note.GNU-stack,"",%progbits
#endif
