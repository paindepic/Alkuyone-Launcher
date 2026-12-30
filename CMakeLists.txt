# Alkuone - Nintendo Switch homebrew (Aurore / Cadran UI).
#
#   cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DAURORE_PLATFORM=SWITCH -DAURORE_GRAPHICS=DEKO3D
#   cmake --build build --target Alkuone.nro
#
# build.sh does this from a temporary folder without spaces (devkitPro make/CMake quirks).
cmake_minimum_required(VERSION 3.20...3.31)

set(AURORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/aurore" CACHE PATH "Aurore's checkout")
if (NOT EXISTS "${AURORE_DIR}/library/CMakeLists.txt")
    message(FATAL_ERROR "Aurore not found in ${AURORE_DIR}")
endif ()
get_filename_component(AURORE_DIR "${AURORE_DIR}" ABSOLUTE)
set(AURORE_LIBRARY ${AURORE_DIR}/library)

# Aurore's options (AURORE_PLATFORM, AURORE_WINDOW, AURORE_GRAPHICS...) and toolchain
include(${AURORE_LIBRARY}/cmake/commonOption.cmake)
include(${AURORE_LIBRARY}/cmake/toolchain.cmake)

project(Alkuone)
set(VERSION_MAJOR "1")
set(VERSION_MINOR "3")
set(VERSION_ALTER "5")
set(PROJECT_AUTHOR "Alkuone")
set(PROJECT_TITLEID "")
set(PROJECT_ICON ${CMAKE_CURRENT_SOURCE_DIR}/icon.jpg)
set(PROJECT_RESOURCES ${CMAKE_CURRENT_SOURCE_DIR}/resources)

# The app's resources go on top of Aurore's (fonts, icons, its strings and
# Cadran's) in one folder: next to the binary on desktop, in the .nro's romfs
# on the Switch.
set(MERGED_RESOURCES ${CMAKE_BINARY_DIR}/resources)
if (PLATFORM_DESKTOP)
    set(AURORE_RESOURCES_ROOT ${CMAKE_BINARY_DIR})
endif ()

add_subdirectory(${AURORE_LIBRARY} ${CMAKE_BINARY_DIR}/aurore)

find_package(Threads REQUIRED)

file(GLOB_RECURSE APP_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/source/*.cpp)
if (PLATFORM_SWITCH)
    list(APPEND APP_SRC ${AURORE_LIBRARY}/../platforms/switch/src/switch_wrapper.c)
endif ()

program_target(${PROJECT_NAME} "${APP_SRC}")
set_target_properties(${PROJECT_NAME} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/source)
target_link_libraries(${PROJECT_NAME} PRIVATE Aurore::aurore curl z ${CMAKE_THREAD_LIBS_INIT})
target_compile_definitions(${PROJECT_NAME} PRIVATE
    ALKUONE_VERSION="${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_ALTER}")
if (PLATFORM_DESKTOP)
    aurore_app_link_options(${PROJECT_NAME})
endif ()

# Aurore's demo assets stay out (its screens, pictures, strings and example
# themes: the built-in presets are in the library); on the Switch, so do the
# fonts the system already has (Cadran's own, Sora, stays).
set(ASSEMBLE_RESOURCES
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${MERGED_RESOURCES}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${AURORE_DIR}/resources ${MERGED_RESOURCES}
    COMMAND ${CMAKE_COMMAND} -E remove_directory ${MERGED_RESOURCES}/xml ${MERGED_RESOURCES}/img/gallery ${MERGED_RESOURCES}/themes
    COMMAND ${CMAKE_COMMAND} -E remove -f ${MERGED_RESOURCES}/img/tiles.png ${MERGED_RESOURCES}/img/demo_icon.jpg
            ${MERGED_RESOURCES}/i18n/en-US/demo.json ${MERGED_RESOURCES}/i18n/en-US/scroll.json
            ${MERGED_RESOURCES}/i18n/fr/demo.json ${MERGED_RESOURCES}/i18n/zh-Hans/demo.json
            ${MERGED_RESOURCES}/i18n/zh-Hans/scroll.json
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${PROJECT_RESOURCES} ${MERGED_RESOURCES}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/romfs ${MERGED_RESOURCES})

if (PLATFORM_SWITCH)
    list(APPEND ASSEMBLE_RESOURCES
        COMMAND ${CMAKE_COMMAND} -E remove -f ${MERGED_RESOURCES}/font/aurore_text.ttf ${MERGED_RESOURCES}/font/aurore_buttons.ttf)
endif ()

add_custom_target(${PROJECT_NAME}_resources ${ASSEMBLE_RESOURCES} COMMENT "Assembling the resources")
add_dependencies(${PROJECT_NAME} ${PROJECT_NAME}_resources)

if (PLATFORM_SWITCH)
    add_custom_target(${PROJECT_NAME}.nro ALL DEPENDS ${PROJECT_NAME}
        COMMAND ${NX_NACPTOOL_EXE} --create "${PROJECT_NAME}" "${PROJECT_AUTHOR}"
                "${VERSION_MAJOR}.${VERSION_MINOR}.${VERSION_ALTER}" ${PROJECT_NAME}.nacp
        COMMAND ${NX_ELF2NRO_EXE} ${PROJECT_NAME}.elf ${PROJECT_NAME}.nro --icon=${PROJECT_ICON}
                --nacp=${PROJECT_NAME}.nacp --romfsdir=${MERGED_RESOURCES})
endif ()
