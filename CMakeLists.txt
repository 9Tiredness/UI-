cmake_minimum_required(VERSION 3.21)

project(lvgl_demo VERSION 1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(LV_BUILD_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE PATH "" FORCE)
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CONFIG_LV_USE_THORVG OFF CACHE BOOL "" FORCE)
set(LV_BUILD_INSTALL OFF CACHE BOOL "" FORCE)

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/lvgl ${CMAKE_BINARY_DIR}/lvgl)

# FreeRTOS 内核（Windows 模拟器移植 MSVC-MingW）
set(FREERTOS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/FreeRTOS-Kernel)
add_library(freertos STATIC
    ${FREERTOS_DIR}/tasks.c
    ${FREERTOS_DIR}/queue.c
    ${FREERTOS_DIR}/list.c
    ${FREERTOS_DIR}/timers.c
    ${FREERTOS_DIR}/event_groups.c
    ${FREERTOS_DIR}/stream_buffer.c
    ${FREERTOS_DIR}/portable/MemMang/heap_4.c
    ${FREERTOS_DIR}/portable/MSVC-MingW/port.c
)
target_include_directories(freertos PUBLIC
    ${FREERTOS_DIR}/include
    ${FREERTOS_DIR}/portable/MSVC-MingW
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_definitions(freertos PUBLIC _WIN32_WINNT=0x0601)

add_executable(lvgl_server main.c socket.c socket.h)
target_compile_definitions(lvgl_server PRIVATE _WIN32_WINNT=0x0601)
target_link_libraries(lvgl_server PRIVATE lvgl::lvgl freertos ws2_32 gdi32 user32 imm32 winmm)
set_target_properties(lvgl_server PROPERTIES WIN32_EXECUTABLE TRUE)
