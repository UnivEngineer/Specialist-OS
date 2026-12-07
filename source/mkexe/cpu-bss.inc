; Временные пути и текст описателя CPU/I80.
CPU_PATH_CAPACITY = 128
    STRUCT CPU_WORK
cpuDescPath      BLOCK CPU_PATH_CAPACITY
cpuBodyPath      BLOCK CPU_PATH_CAPACITY
cpuMonitor       BLOCK IMAGE_MONITOR_MAX+1
cpuText          BLOCK 1025
cpuTextSize      BLOCK 2
cpuCursor        BLOCK 2
cpuValue         BLOCK 2
cpuSeen          BLOCK 16
cpuKeyNames      BLOCK 64
cpuKeyValues     BLOCK 64
cpuKeyCount      BLOCK 1
cpuKeyScan       BLOCK 2
cpuFieldName     BLOCK 2
cpuHasDescriptor BLOCK 1
cpuLineIndex     BLOCK 1
cpuOutputPos     BLOCK 2
cpuOverflow      BLOCK 1
cpuRelocKind     BLOCK 1
cpuRelocAlign    BLOCK 1
cpuRelocBody     BLOCK 2
    ENDS
