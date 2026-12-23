Import("env")
if env.subst("$PIOENV") == "lilygo-t-embed-cc1101":
    env.Append(LINKFLAGS=["-Wl,--wrap=esp_mbedtls_mem_calloc"])
