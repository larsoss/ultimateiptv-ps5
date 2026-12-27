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
file f400x "assets/fonts/inter-latin-ext-400.ttf"
file f400g "assets/fonts/inter-greek-400.ttf"
file f400a "assets/fonts/noto-arabic-400.ttf"
file f600x "assets/fonts/inter-latin-ext-600.ttf"
file f600g "assets/fonts/inter-greek-600.ttf"
file f600a "assets/fonts/noto-arabic-600.ttf"
file f800x "assets/fonts/inter-latin-ext-800.ttf"
file f800g "assets/fonts/inter-greek-800.ttf"
file f800a "assets/fonts/noto-arabic-800.ttf"
file fsym "assets/fonts/noto-symbols.ttf"
#ifdef __linux__
.section .note.GNU-stack,"",%progbits
#endif
