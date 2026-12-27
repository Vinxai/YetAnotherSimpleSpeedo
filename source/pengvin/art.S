    .section .rodata
    .global yass_art_begin, yass_art_end
    .hidden yass_art_begin, yass_art_end
    .balign 16
yass_art_begin:
    .incbin "art.bin"
yass_art_end:
    .section .note.GNU-stack,"",@progbits
