cmake_minimum_required(VERSION 3.21)

project(AQTRunCat
    VERSION 3.1.1
    DESCRIPTION "A Cute Run Cat for Linux"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Install layout: standard GNU directories under CMAKE_INSTALL_PREFIX. The
# documentation directory follows the executable/package name.
if(NOT DEFINED CMAKE_INSTALL_DOCDIR)
    set(CMAKE_INSTALL_DOCDIR "share/doc/aqtruncat" CACHE PATH "Documentation root (DOCDIR)")
endif()
include(GNUInstallDirs)

option(BUILD_TESTING "Build the automated test suite" ON)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets DBus Test)
else()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets DBus)
endif()

# Runner ZIP import (aqtruncat runner import).
find_package(LibArchive 3.0)
if(NOT LibArchive_FOUND)
    message(FATAL_ERROR
        "libarchive (>= 3.0) development files not found; they are needed to import runner ZIP archives.\n"
        "Install them, e.g. Arch: libarchive, Debian/Ubuntu: libarchive-dev, Fedora: libarchive-devel,\n"
        "or point CMake at them with -DLibArchive_INCLUDE_DIR=... -DLibArchive_LIBRARY=...")
endif()
qt_standard_project_setup()
# qt_standard_project_setup() gives installed binaries a relocatable
# $ORIGIN RUNPATH. AQTRunCat installs no libraries of its own, so keep a
# RUNPATH only for link directories outside the system ones (a Qt installed
# by hand); distribution builds against system Qt get none.
set(CMAKE_INSTALL_RPATH "")
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH ON)

# 3.0.0: the GNOME Shell extension, JavaScript only. It is assembled in the
# build tree (its logic.js comes from the Plasma widget, its settings schema
# is compiled with GLib's tool: the only requirement, present wherever GNOME
# is). GNOME Shell finds it through XDG_DATA_DIRS; install.sh leaves it out
# without GNOME or with --no-gnome-extension.
option(AQTRUNCAT_INSTALL_GNOME_EXTENSION "Build and install the GNOME Shell extension (JavaScript only)" ON)
set(AQTRUNCAT_GNOME_UUID aqtruncat@psykedady.github.io)
if(AQTRUNCAT_INSTALL_GNOME_EXTENSION)
    find_program(AQTRUNCAT_GLIB_COMPILE_SCHEMAS glib-compile-schemas)
    if(AQTRUNCAT_GLIB_COMPILE_SCHEMAS)
        set(gnome_extension_dir "${CMAKE_CURRENT_BINARY_DIR}/gnome-extension/${AQTRUNCAT_GNOME_UUID}")
        set(gnome_logic "${CMAKE_CURRENT_SOURCE_DIR}/plasmoid/package/contents/code/logic.js")
        # Listed, not globbed: a glob check would make every build "not up to
        # date" for install.sh --no-build.
        set(gnome_extension_sources assemble.cmake metadata.json extension.js prefs.js stylesheet.css
            lib/backend.js lib/popup.js lib/runner.js lib/tooltip.js
            schemas/org.gnome.shell.extensions.aqtruncat.gschema.xml)
        list(TRANSFORM gnome_extension_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/gnome-extension/")
        add_custom_command(OUTPUT "${gnome_extension_dir}/metadata.json"
            COMMAND ${CMAKE_COMMAND} "-DSOURCE=${CMAKE_CURRENT_SOURCE_DIR}/gnome-extension" "-DLOGIC=${gnome_logic}"
                    "-DOUTPUT=${gnome_extension_dir}" "-DCOMPILE_SCHEMAS=${AQTRUNCAT_GLIB_COMPILE_SCHEMAS}"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/gnome-extension/assemble.cmake"
            COMMAND ${CMAKE_COMMAND} -E touch "${gnome_extension_dir}/metadata.json"
            DEPENDS ${gnome_extension_sources} "${gnome_logic}"
            COMMENT "Assembling the GNOME Shell extension" VERBATIM)
        add_custom_target(gnome_extension ALL DEPENDS "${gnome_extension_dir}/metadata.json")
        install(DIRECTORY "${gnome_extension_dir}"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/gnome-shell/extensions)
    else()
        message(STATUS "glib-compile-schemas not found: the GNOME Shell extension is not built")
    endif()
endif()

# 3.0.1: the native item in Cutefish's menu bar, only where Cutefish's toolkit
# is installed (package cutefish-toolkit); nothing else needs it.
option(AQTRUNCAT_BUILD_CUTEFISH "Build the Cutefish menu bar item where cutefish-toolkit is found" ON)
if(AQTRUNCAT_BUILD_CUTEFISH)
    find_package(CutefishToolkit QUIET CONFIG)
    if(CutefishToolkit_FOUND)
        add_subdirectory(cutefish)
    else()
        message(STATUS "cutefish-toolkit not found: the Cutefish menu bar item is not built")
    endif()
endif()

add_subdirectory(src)
if(BUILD_TESTING)
    enable_testing()
    add_subdirectory(tests)
endif()

# Desktop integration and documentation. Bundled runners are compiled into the
# executable; since F4.2 they are also installed as files (src/CMakeLists.txt)
# for frontends outside it.
install(FILES data/aqtruncat.desktop data/aqtruncat-settings.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/aqtruncat.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
# F4.1: D-Bus activation of the backend on the session bus (found through
# $XDG_DATA_DIRS / $XDG_DATA_HOME by dbus-daemon and dbus-broker).
set(AQTRUNCAT_DBUS_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/aqtruncatd")
configure_file(data/io.github.psykedady.AQTRunCat.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/io.github.psykedady.AQTRunCat.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.psykedady.AQTRunCat.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
set(AQTRUNCAT_SETTINGS_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/aqtruncat settings")
configure_file(data/io.github.psykedady.AQTRunCat.Settings.service.in
               ${CMAKE_CURRENT_BINARY_DIR}/io.github.psykedady.AQTRunCat.Settings.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.psykedady.AQTRunCat.Settings.service
        DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
install(DIRECTORY data/icons/hicolor DESTINATION ${CMAKE_INSTALL_DATADIR}/icons)
# F4.2: the KDE Plasma 6 widget, a QML-only Plasma package (nothing to
# build, no KDE build dependency). Plasma finds it through XDG_DATA_DIRS;
# install.sh leaves it out without Plasma 6 or with --no-plasmoid.
option(AQTRUNCAT_INSTALL_PLASMOID "Install the KDE Plasma 6 widget (QML files only)" ON)
if(AQTRUNCAT_INSTALL_PLASMOID)
    install(DIRECTORY plasmoid/package/
            DESTINATION ${CMAKE_INSTALL_DATADIR}/plasma/plasmoids/io.github.psykedady.aqtruncat)
endif()
install(FILES README.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(FILES third_party/runcatneo/LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME LICENSE.RunCatNeo)

# M1.0 tray spike: throwaway prototype kept for reference (docs/tray-spike.md).
option(AQTRUNCAT_BUILD_SPIKES "Build the M1.0 tray spike" OFF)
if(AQTRUNCAT_BUILD_SPIKES)
    add_subdirectory(spike/m1-tray)
endif()
