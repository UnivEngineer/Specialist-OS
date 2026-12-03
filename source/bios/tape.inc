; Входы Монитора-2 сохранены для старых программ. Носитель недоступен.
t_tapeRead:
t_tapeLoad:
t_tapeSave:
ramfosTapeReadUnavailable:
    ld a,3Fh
    scf
    ret

t_tapeWrite:
printer:
    ret
