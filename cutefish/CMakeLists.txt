# AQTRunCat as a native item of Cutefish's menu bar. Part of the main build
# where cutefish-toolkit is installed (AQTRUNCAT_BUILD_CUTEFISH); also builds
# on its own:
#   cmake -S cutefish -B build && cmake --build build
cmake_minimum_required(VERSION 3.21)
project(aqtruncat-cutefish LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
include(GNUInstallDirs)

# Not Qt: windows, D-Bus and JSON all come from the toolkit.
find_package(CutefishToolkit REQUIRED)

add_executable(aqtruncat-cutefish
    src/main.cpp
    src/backend.cpp
    src/backend.h
    src/content.cpp
    src/content.h
    src/panel.cpp
    src/panel.h
    src/runnerview.cpp
    src/runnerview.h)
set_target_properties(aqtruncat-cutefish PROPERTIES AUTOMOC OFF) # no Qt here
target_compile_options(aqtruncat-cutefish PRIVATE -Wall -Wextra)
target_link_libraries(aqtruncat-cutefish PRIVATE Cutefish::Toolkit)
if(NOT PROJECT_IS_TOP_LEVEL)
    # Next to aqtruncat, which looks for it there.
    set_target_properties(aqtruncat-cutefish PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/src")
endif()
install(TARGETS aqtruncat-cutefish RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
