cmake_minimum_required(VERSION 3.21)

project(MusicaPluginPublisher VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Quick Svg Widgets Network)
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

# Musica's sources: the look, Paths, Lua and miniz are built from them, never
# copied. The submodule by default; point this at another checkout to try
# changes to Musica before they're pushed.
set(MUSICA_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/musica"
    CACHE PATH "Musica's source tree")
if(NOT EXISTS "${MUSICA_SOURCE_DIR}/app/Themes.cpp")
    message(FATAL_ERROR "Musica's sources are missing: run `git submodule update --init`")
endif()
set(M "${MUSICA_SOURCE_DIR}")

# Musica's version: the oldest Musica a plugin works with, by default.
file(STRINGS "${M}/CMakeLists.txt" musica_project REGEX "^project\\(Musica VERSION ")
string(REGEX MATCH "[0-9]+\\.[0-9]+\\.[0-9]+" MUSICA_VERSION "${musica_project}")

# Lua, to check that a plugin's code compiles (as Musica builds it).
add_subdirectory("${M}/third_party/lua" musica_lua)

# miniz, to write the zip. Musica builds it for reading only; the publisher
# needs writing too, so it builds the same files itself.
add_library(publisher_miniz STATIC "${M}/third_party/miniz/miniz.c")
target_include_directories(publisher_miniz PUBLIC "${M}/third_party/miniz")
target_compile_definitions(publisher_miniz PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES MINIZ_NO_STDIO MINIZ_NO_TIME)
set_target_properties(publisher_miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)

qt_add_executable(musica-plugin-publisher
    src/main.cpp
    src/PluginPackage.h    src/PluginPackage.cpp
    src/GitHub.h           src/GitHub.cpp
    src/Publish.cpp
    # From Musica
    ${M}/app/Themes.h      ${M}/app/Themes.cpp
    ${M}/app/Paths.h       ${M}/app/Paths.cpp
    ${M}/platform/LegacySettings.h ${M}/platform/LegacySettings.cpp
)
target_include_directories(musica-plugin-publisher PRIVATE "${M}" "${CMAKE_CURRENT_SOURCE_DIR}")

# The QML module is "Musica", like Musica's own, so Musica's QML files and
# Themes find their files at the same paths (":/qt/qml/Musica/ui/...").
# Musica's files keep their paths under ui/; the publisher's are under publisher/.
set(musica_qml
    ui/Theme.qml
    ui/IconButton.qml
    ui/Dropdown.qml
    ui/ConfirmPopup.qml
    ui/OptionCheckBox.qml
)
set(qml_files)
foreach(file IN LISTS musica_qml)
    set_source_files_properties("${M}/${file}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
    list(APPEND qml_files "${M}/${file}")
endforeach()
set_source_files_properties("${M}/ui/Theme.qml" PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

list(APPEND qml_files
    publisher/Main.qml
    publisher/PillButton.qml
    publisher/Field.qml
)

# Musica's built-in themes, icons, fonts and app icon, at their Musica paths.
file(GLOB musica_resources RELATIVE "${M}"
    "${M}/ui/themes/*.json"
    "${M}/ui/assets/icons/*.svg"
    "${M}/ui/assets/fonts/*.ttf"
    "${M}/ui/assets/images/musica.svg")
set(resources)
foreach(file IN LISTS musica_resources)
    set_source_files_properties("${M}/${file}" PROPERTIES QT_RESOURCE_ALIAS "${file}")
    list(APPEND resources "${M}/${file}")
endforeach()

qt_add_qml_module(musica-plugin-publisher
    URI Musica
    VERSION 1.0
    QML_FILES ${qml_files}
    RESOURCES ${resources}
)

target_link_libraries(musica-plugin-publisher PRIVATE
    Qt6::Quick Qt6::Svg Qt6::Widgets Qt6::Network musica_lua publisher_miniz)
target_compile_definitions(musica-plugin-publisher PRIVATE
    PROJECT_VERSION="${PROJECT_VERSION}" MUSICA_VERSION="${MUSICA_VERSION}")

set_target_properties(musica-plugin-publisher PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)

# Install: on Windows and macOS a folder (or .app) that runs on its own, as
# Musica's: windeployqt / macdeployqt add Qt's libraries, plugins (the TLS
# backend for GitHub among them) and the QML modules the UI imports.
include(GNUInstallDirs)
install(TARGETS musica-plugin-publisher
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE DESTINATION .)
if(WIN32 OR APPLE)
    set(PUBLISHER_DEPLOY_OPTIONS)
    if(WIN32)
        # The Visual C++ runtime goes in as DLLs, instead of the installer that
        # windeployqt would add for the user to run (as an administrator).
        set(PUBLISHER_DEPLOY_OPTIONS DEPLOY_TOOL_OPTIONS --no-compiler-runtime)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
        include(InstallRequiredSystemLibraries)
    endif()
    qt_generate_deploy_qml_app_script(
        TARGET musica-plugin-publisher
        OUTPUT_SCRIPT PUBLISHER_DEPLOY_SCRIPT
        NO_TRANSLATIONS
        ${PUBLISHER_DEPLOY_OPTIONS})
    install(SCRIPT ${PUBLISHER_DEPLOY_SCRIPT})
endif()
# The license (MIT wants it in every copy) and the third-party credits, next
# to bin/ in the Windows folder.
if(WIN32)
    install(FILES LICENSE CREDITS.md DESTINATION .)
endif()
