# Main component: the firmware itself.
#
# Sources are organised to mirror rp2040_usb/src (http/ + fs/) so the ported
# files stay recognisable. Web assets in ../web are bundled into web_assets.h at
# build time by tools/embed_web.py (identical mechanism to the RP2040 build).

idf_component_register(
  SRCS
    "main.c"
    "wifi_ap.c"
    "dns_server.c"
    "http/http_server.c"
    "fs/docstore.c"
  INCLUDE_DIRS
    "."
    "http"
    "fs"
    "${CMAKE_CURRENT_BINARY_DIR}"   # generated web_assets.h lands here
  REQUIRES
    esp_wifi
    esp_netif
    esp_event
    nvs_flash
    lwip
    vfs
    esp_driver_gpio   # gpio for the status LED (IDF 6.x split gpio out of the
                      # old umbrella "driver" component; v5.x used "driver")
    joltwallet__littlefs
)

# ---- Generate the embedded web assets header (web_assets.h) ------------------
set(WEB_DIR       ${CMAKE_CURRENT_LIST_DIR}/../web)
set(EMBED_SCRIPT  ${CMAKE_CURRENT_LIST_DIR}/../tools/embed_web.py)
set(WEB_ASSETS_H  ${CMAKE_CURRENT_BINARY_DIR}/web_assets.h)
file(GLOB WEB_SOURCES ${WEB_DIR}/*)

find_package(Python3 REQUIRED COMPONENTS Interpreter)

add_custom_command(
  OUTPUT  ${WEB_ASSETS_H}
  COMMAND ${Python3_EXECUTABLE} ${EMBED_SCRIPT} ${WEB_DIR} ${WEB_ASSETS_H}
  DEPENDS ${WEB_SOURCES} ${EMBED_SCRIPT}
  COMMENT "Embedding web/ assets into web_assets.h"
  VERBATIM)
add_custom_target(web_assets DEPENDS ${WEB_ASSETS_H})
add_dependencies(${COMPONENT_LIB} web_assets)
