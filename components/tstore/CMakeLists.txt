idf_component_register(
    SRCS "tstore.c" "tstore_ui.c" "tstore_github.c"
    INCLUDE_DIRS "."
    REQUIRES furi gui storage wifi esp_http_client mbedtls json loader
)
