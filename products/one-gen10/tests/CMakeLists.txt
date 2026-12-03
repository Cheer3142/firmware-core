if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    cmake_minimum_required(VERSION 3.16)
    project(one_gen10_tests CXX)

    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)

    include(FetchContent)
    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG        v3.5.0
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(Catch2)

    list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
    include(CTest)
    include(Catch)
endif()

set(ONE_GEN10_MAIN "${CMAKE_CURRENT_SOURCE_DIR}/../main")
set(ONE_GEN10_COMMON "${CMAKE_CURRENT_SOURCE_DIR}/../../../components/airgradient-common/include")

add_executable(one_gen10_ui_model_tests
    one_gen10_ui_model.tests.cpp
    one_gen10_trend.tests.cpp
    ${ONE_GEN10_MAIN}/trend.cpp
    ${ONE_GEN10_MAIN}/ui_model.cpp
)
target_include_directories(one_gen10_ui_model_tests PRIVATE ${ONE_GEN10_MAIN} ${ONE_GEN10_COMMON})
target_compile_definitions(one_gen10_ui_model_tests PRIVATE TEST_HOST)
target_link_libraries(one_gen10_ui_model_tests PRIVATE Catch2::Catch2WithMain)
catch_discover_tests(one_gen10_ui_model_tests)
