cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/../../components"
)

set(COMPONENTS
    main
    airgradient-common
    airgradient-gpio
    airgradient-sensors
    airgradient-serial
    airgradient-watchdog
    sensirion-gas-index-algorithm
    u8g2
)

set(PROJECT_VER "one-gen10-ui-0.1")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(airgradient-one-gen10)
