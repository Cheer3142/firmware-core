cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/../../components"
)

# airgradient-ota requires airgradient-ble, which needs NimBLE enabled in
# sdkconfig.defaults.
set(COMPONENTS
    main
    airgradient-ble
    airgradient-client
    airgradient-common
    airgradient-config
    airgradient-gpio
    airgradient-http-server
    airgradient-ota
    airgradient-provisioning
    airgradient-sensors
    airgradient-serial
    airgradient-watchdog
    airgradient-wifi
    esp-nimble-cpp
    sensirion-gas-index-algorithm
    u8g2
)

set(PROJECT_VER "one-gen10-ui-0.1")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(airgradient-one-gen10)
