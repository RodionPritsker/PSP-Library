cmake_minimum_required(VERSION 3.11)
project(capture_test C)
add_executable(capture_test main.c ../../plugin/capture.c ../../src/tracker/record.c
               ../../src/tracker/rom.c ../../src/tracker/metadata.c)
target_include_directories(capture_test PRIVATE ../../plugin ../../include ../../src/tracker)
target_compile_options(capture_test PRIVATE -Os -G0 -Wall -Wextra -Werror)
target_link_libraries(capture_test PRIVATE psprtc)
create_pbp_file(TARGET capture_test ICON_PATH NULL BACKGROUND_PATH NULL PREVIEW_PATH NULL
                TITLE "Tracker Test" VERSION 01.00)
