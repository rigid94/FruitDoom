// Freedoom: Phase 1, packed by tools/pack_wad.py (app.c unpacks it to wads/ on the first start).
    .section .rodata
    .globl fd_wad_packed
    .globl fd_wad_packed_end
    .balign 16
fd_wad_packed:
    .incbin "build/freedoom1.wad.z"
fd_wad_packed_end:
    .byte 0
