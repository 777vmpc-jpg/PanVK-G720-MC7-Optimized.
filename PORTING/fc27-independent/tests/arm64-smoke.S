.text
.global _start
_start:
    movz x0, #0
    svc #0x0b
    movz x1, #35
    add x1, x1, #7
    svc #0x07
