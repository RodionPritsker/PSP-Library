cmake_minimum_required(VERSION 3.11)

project(psplibrary C)

add_executable(${PROJECT_NAME}
    src/psp/main.c
    src/psp/inbox.c
    src/psp/ui.c
    src/psp/gfx.c
    src/psp/text.c
    src/psp/image.c
    src/core/navigation.c
    src/core/core.c
    src/core/statistics.c
    src/core/storage.c
    src/core/demo.c
    src/core/theme.c
    src/core/theme_config.c
    src/core/text_layout.c
    src/tracker/psp_tracker.c
    src/tracker/record.c
    src/tracker/rom.c
    src/tracker/psp_fs.c
)

target_include_directories(${PROJECT_NAME} PRIVATE include)
target_compile_options(${PROJECT_NAME} PRIVATE -O2 -G0 -Wall -Wextra -std=c99)
target_link_libraries(${PROJECT_NAME} PRIVATE
    psputility
    pspdebug
    pspctrl
    pspdisplay
    pspge
    pspgu
    png
    z
)

create_pbp_file(
    TARGET ${PROJECT_NAME}
    ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/plugin/icon.png"
    BACKGROUND_PATH NULL
    PREVIEW_PATH NULL
    TITLE "PSP Library"
    VERSION 01.41
)
