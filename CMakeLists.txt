# plugins/BlueChat/CMakeLists.txt
cmake_minimum_required(VERSION 3.18)
project(BlueChatPlugin)

if(NOT DEFINED QT_VERSION_MAJOR)
    find_package(Qt6 QUIET COMPONENTS Core)
    if(Qt6_FOUND)
        set(QT_VERSION_MAJOR 6)
    else()
        find_package(Qt5 COMPONENTS Core REQUIRED)
        set(QT_VERSION_MAJOR 5)
    endif()
endif()
find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Core Widgets Network REQUIRED)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(BLUECHAT_SOURCES
    BlueChatPlugin.cpp
    services/BlueChatProtocol.cc
    services/BlueChatMarkup.cc
    services/BlueChatDiceRoller.cpp
    services/BlueChatMesh.cc
    services/rsBlueChatItems.cc
    services/p3BlueChat.cc
    gui/BlueChatComposer.cpp
    gui/BlueChatMainPage.cpp
    gui/BlueChatCoreText.cpp
    gui/BlueChatSettings.cpp
    gui/BlueChatSettingsDialog.cpp
    gui/BlueChatUserNotify.cpp
    gui/ColorPaletteDialog.cpp
    gui/CreateRoomDialog.cpp
    gui/EmojiStickerPicker.cpp
    gui/AddRoleDialog.cpp
    gui/InviteDialog.cpp
    gui/JoinRoomDialog.cpp
    gui/ModerationDialog.cpp
    gui/PictureViewerDialog.cpp
    gui/RoomSettingsDialog.cpp
)

set(BLUECHAT_HEADERS
    BlueChatPlugin.h
    interface/rsBlueChat.h
    services/BlueChatProtocol.h
    services/BlueChatMarkup.h
    services/BlueChatDiceRoller.h
    services/BlueChatMesh.h
    services/rsBlueChatItems.h
    services/p3BlueChat.h
    gui/BlueChatComposer.h
    gui/BlueChatMainPage.h
    gui/BlueChatNotify.h
    gui/BlueChatSafe.h
    gui/BlueChatCoreText.h
    gui/BlueChatSettings.h
    gui/BlueChatSettingsDialog.h
    gui/BlueChatUserNotify.h
    gui/ColorPaletteDialog.h
    gui/CreateRoomDialog.h
    gui/EmojiStickerPicker.h
    gui/AddRoleDialog.h
    gui/InviteDialog.h
    gui/JoinRoomDialog.h
    gui/ModerationDialog.h
    gui/PictureViewerDialog.h
    gui/RoomSettingsDialog.h
)

set(BLUECHAT_FORMS
    gui/BlueChatMainPage.ui
    gui/BlueChatSettingsDialog.ui
    gui/ColorPaletteDialog.ui
    gui/CreateRoomDialog.ui
    gui/EmojiStickerPicker.ui
    gui/AddRoleDialog.ui
    gui/InviteDialog.ui
    gui/JoinRoomDialog.ui
    gui/ModerationDialog.ui
    gui/PictureViewerDialog.ui
    gui/RoomSettingsDialog.ui
)

set(BLUECHAT_RESOURCES
    gui/BlueChat_images.qrc
)

add_library(BlueChat MODULE
    ${BLUECHAT_SOURCES}
    ${BLUECHAT_HEADERS}
    ${BLUECHAT_FORMS}
    ${BLUECHAT_RESOURCES}
)

# --- Translations (lang/BlueChat_<language>.ts) -------------------------------
# lrelease makes the .qm files, they are built into the plugin under :/i18n.
set(BLUECHAT_TS_FILES
    lang/BlueChat_ca_ES.ts
    lang/BlueChat_cs.ts
    lang/BlueChat_da.ts
    lang/BlueChat_de.ts
    lang/BlueChat_el.ts
    lang/BlueChat_en.ts
    lang/BlueChat_es.ts
    lang/BlueChat_fi.ts
    lang/BlueChat_fr.ts
    lang/BlueChat_hu.ts
    lang/BlueChat_it.ts
    lang/BlueChat_ja_JP.ts
    lang/BlueChat_ko.ts
    lang/BlueChat_nl.ts
    lang/BlueChat_pl.ts
    lang/BlueChat_pt_BR.ts
    lang/BlueChat_ru.ts
    lang/BlueChat_sv.ts
    lang/BlueChat_tr.ts
    lang/BlueChat_zh_CN.ts
)
find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS LinguistTools)
if(Qt${QT_VERSION_MAJOR}LinguistTools_FOUND)
    if(QT_VERSION_MAJOR EQUAL 6)
        qt6_add_translation(BLUECHAT_QM_FILES ${BLUECHAT_TS_FILES})
    else()
        qt5_add_translation(BLUECHAT_QM_FILES ${BLUECHAT_TS_FILES})
    endif()
    set(BLUECHAT_LANG_QRC "${CMAKE_CURRENT_BINARY_DIR}/BlueChat_lang.qrc")
    set(_qrc "<RCC>\n  <qresource prefix=\"/i18n\">\n")
    foreach(_qm ${BLUECHAT_QM_FILES})
        get_filename_component(_name "${_qm}" NAME)
        string(APPEND _qrc "    <file>${_name}</file>\n")
    endforeach()
    string(APPEND _qrc "  </qresource>\n</RCC>\n")
    file(WRITE "${BLUECHAT_LANG_QRC}.tmp" "${_qrc}")
    configure_file("${BLUECHAT_LANG_QRC}.tmp" "${BLUECHAT_LANG_QRC}" COPYONLY)
    set_source_files_properties("${BLUECHAT_LANG_QRC}" PROPERTIES SKIP_AUTORCC ON)
    if(QT_VERSION_MAJOR EQUAL 6)
        qt6_add_resources(BLUECHAT_LANG_RCC "${BLUECHAT_LANG_QRC}")
    else()
        qt5_add_resources(BLUECHAT_LANG_RCC "${BLUECHAT_LANG_QRC}")
    endif()
    target_sources(BlueChat PRIVATE ${BLUECHAT_QM_FILES} ${BLUECHAT_LANG_RCC})
else()
    message(STATUS "BlueChat: Qt LinguistTools not found, building without translations")
endif()

# --- BlueChat own version (numbers in bluechat_version.h.in) -----------------
set(BLUECHAT_GIT_REV 0000000)
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD")
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD
                    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
                    OUTPUT_VARIABLE BLUECHAT_GIT_REV OUTPUT_STRIP_TRAILING_WHITESPACE)
    # re-run CMake after a commit, pull or checkout
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${CMAKE_CURRENT_SOURCE_DIR}/.git/HEAD" "${CMAKE_CURRENT_SOURCE_DIR}/.git/logs/HEAD")
endif()
# The template uses qmake's $$BLUECHAT_GIT_REV syntax
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/bluechat_version.h.in" BLUECHAT_VERSION_H)
string(REPLACE "$$BLUECHAT_GIT_REV" "${BLUECHAT_GIT_REV}" BLUECHAT_VERSION_H "${BLUECHAT_VERSION_H}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/bluechat_version.h.tmp" "${BLUECHAT_VERSION_H}")
configure_file("${CMAKE_CURRENT_BINARY_DIR}/bluechat_version.h.tmp"
               "${CMAKE_CURRENT_BINARY_DIR}/bluechat_version.h" COPYONLY)

set_target_properties(BlueChat PROPERTIES
    PREFIX "lib"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins"
    AUTOUIC_SEARCH_PATHS "${CMAKE_CURRENT_SOURCE_DIR}/gui"
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

# Works from the super-project (add_subdirectory) and standalone, as long as
# the plugin lives in <root>/plugins/BlueChat.
get_filename_component(RS_SUPERPROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

if(WIN32)
    target_compile_definitions(BlueChat PRIVATE WINDOWS_SYS)

    # A Windows DLL must resolve every symbol at link time: link against
    # RetroShare itself (targets in the super-project, import libraries
    # of a RetroShare build tree when standalone).
    if(TARGET retroshare AND TARGET retroshare-gui)
        target_link_libraries(BlueChat PRIVATE retroshare retroshare-gui)
    else()
        set(RS_BUILD_DIR "${RS_SUPERPROJECT_ROOT}/Build-cmake" CACHE PATH
            "RetroShare build directory to link against when building standalone")
        find_library(RS_LIBRETROSHARE_IMPLIB NAMES retroshare
                     HINTS "${RS_BUILD_DIR}/libretroshare" NO_DEFAULT_PATH)
        find_library(RS_GUI_IMPLIB NAMES retroshare-gui
                     HINTS "${RS_BUILD_DIR}/retroshare-gui" NO_DEFAULT_PATH)
        if(NOT RS_LIBRETROSHARE_IMPLIB OR NOT RS_GUI_IMPLIB)
            message(FATAL_ERROR
                "Standalone Windows build needs the import libraries of a built "
                "RetroShare. Looked in ${RS_BUILD_DIR} for libretroshare.dll.a and "
                "libretroshare-gui.dll.a. Build RetroShare first, or point "
                "-DRS_BUILD_DIR=<its build directory> at it.")
        endif()
        message(STATUS "BlueChat: standalone Windows link against ${RS_BUILD_DIR}")
        target_link_libraries(BlueChat PRIVATE "${RS_LIBRETROSHARE_IMPLIB}" "${RS_GUI_IMPLIB}")
    endif()
endif()

target_link_libraries(BlueChat PRIVATE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
)

target_compile_definitions(BlueChat PRIVATE RS_NO_WARN_DEPRECATED)

# Must match the host build: RS_USE_CALENDAR adds a member to RsPlugInInterfaces
# (retroshare/rsplugin.h) before mGxsTunnels. A mismatch makes the plugin read
# the wrong pointer and crash at startup. ON by default, like libretroshare.
option(RS_USE_CALENDAR "Build against a RetroShare with the GXS Calendar service (default in CMake builds)" ON)
if(RS_USE_CALENDAR)
    target_compile_definitions(BlueChat PRIVATE RS_USE_CALENDAR)
endif()

target_compile_options(BlueChat PRIVATE
    $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wno-deprecated-declarations>
    $<$<AND:$<CXX_COMPILER_ID:GNU>,$<VERSION_GREATER_EQUAL:$<CXX_COMPILER_VERSION>,15>>:-Wno-template-body>
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
)

target_include_directories(BlueChat PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}   # generated bluechat_version.h
    ${CMAKE_CURRENT_SOURCE_DIR}/services
    ${RS_SUPERPROJECT_ROOT}/libretroshare/src
    ${RS_SUPERPROJECT_ROOT}/retroshare-gui/src
    ${RS_SUPERPROJECT_ROOT}/retroshare-gui/src/gui
    ${RS_SUPERPROJECT_ROOT}/supportlibs/rapidjson/include
)

install(TARGETS BlueChat DESTINATION lib/retroshare/plugins)

# Unit tests of the Qt free core (protocol, permissions, markup).
option(BLUECHAT_TESTS "Build the BlueChat core unit tests" OFF)
if(BLUECHAT_TESTS)
    add_executable(bluechat_core_tests
        tests/core_tests.cpp
        services/BlueChatProtocol.cc
        services/BlueChatMarkup.cc
        services/BlueChatMesh.cc)
    target_include_directories(bluechat_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/services)
    set_target_properties(bluechat_core_tests PROPERTIES CXX_STANDARD 17)
    enable_testing()
    add_test(NAME bluechat_core_tests COMMAND bluechat_core_tests)
endif()
