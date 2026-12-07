; RAMFOS и движок используют одно слово позиции по C63Eh.
ramfosPrintA:
    push bc
    ld c,a
    call printChar
    pop bc
    ret
