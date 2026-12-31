    .section .rodata
    .macro font name, file
    .global \name, \name\()_end
    .balign 4
\name:
    .incbin "\file"
\name\()_end:
    .byte 0
    .endm
    font rk_font_medium, "assets/fonts/rhd-medium.ttf"
    font rk_font_bold, "assets/fonts/rhd-bold.ttf"
    font rk_font_black, "assets/fonts/rhd-black.ttf"
    font rk_font_icons, "assets/fonts/ikon.otf"
    font rk_update_key, "assets/pembaruan.pub"
    font rk_news, "assets/yang-baru.txt"
    .section .note.GNU-stack,"",%progbits
