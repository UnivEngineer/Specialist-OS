; Совместимая таблица MAIN. При старте загружается профиль RAMFOS.
biosCompatVectors:
    INCLUDE "ramfos-vectors.inc"
    ASSERT $ == profile_cursorWord
    INCLUDE "profile-operands.inc"
biosCompatVectorsEnd:
    ASSERT $ == profile_storeOldSP+4
