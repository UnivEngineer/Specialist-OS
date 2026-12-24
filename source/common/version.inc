    ; Старший байт счётчика компонента — REV, младший — BUILD.
    LUA ALLPASS
    local n = tonumber(os.getenv("SPECIALIST_VERSION_COUNTER") or sj.get_define("COMPONENT_COUNTER"))
    assert(n and n >= 0 and n <= 65535 and n == math.floor(n), "Invalid component version counter")
    sj.insert_define("VERSION_REVISION", string.format('"%d"', math.floor(n / 256)))
    sj.insert_define("VERSION_BUILD", string.format('"%d"', n % 256))
    ENDLUA
