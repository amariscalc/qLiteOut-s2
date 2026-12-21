# Generated web content (web_content.c/.h) is produced by
# tools/make_web_content.py before the build; fail loudly with a pointer
# instead of a cryptic "no sources" error.
# NOTE: IDF includes this file via include() inside a function, so
# CMAKE_CURRENT_SOURCE_DIR is the *project* dir here; COMPONENT_DIR is the
# component's own directory (set by component_get_requirements.cmake).
if(NOT EXISTS "${COMPONENT_DIR}/generated/web_content.c")
    message(FATAL_ERROR
        "main/generated/web_content.c is missing.\n"
        "Run the generators first:\n"
        "  python3 tools/make_certs.py\n"
        "  python3 tools/make_web_content.py\n"
        "(or just use tools/build_and_flash.py, which does both)")
endif()

idf_component_register(
    SRCS
        "app_main.c"
        "wifi_ap.c"
        "dns_server.c"
        "ntp_server.c"
        "http_server.c"
        "apk_store.c"
        "generated/web_content.c"
    INCLUDE_DIRS
        "."
        "generated"
    REQUIRES
        esp_wifi
        nvs_flash
        esp_netif
        esp_event
        esp_timer
        esp_http_server
        esp_https_server
        lwip
        esp_partition
)