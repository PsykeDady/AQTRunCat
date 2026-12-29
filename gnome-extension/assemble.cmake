# Assembles the installable GNOME extension: cmake -DSOURCE=<this directory>
# -DLOGIC=<the Plasma widget's logic.js> -DOUTPUT=<directory>
# -DCOMPILE_SCHEMAS=<glib-compile-schemas> -P assemble.cmake
#
# lib/logic.js is the Plasma widget's file, so that both frontends show
# exactly the same: QML's ".pragma library" goes, top-level functions and
# variables are exported.
cmake_minimum_required(VERSION 3.21)
file(REMOVE_RECURSE "${OUTPUT}")
file(COPY "${SOURCE}/metadata.json" "${SOURCE}/extension.js" "${SOURCE}/prefs.js" "${SOURCE}/stylesheet.css"
          "${SOURCE}/lib" "${SOURCE}/schemas" DESTINATION "${OUTPUT}")
file(READ "${LOGIC}" logic)
string(REPLACE "\n.pragma library\n" "\n" module "${logic}")
if(module STREQUAL logic)
    message(FATAL_ERROR "${LOGIC}: .pragma library not found")
endif()
string(REPLACE "\nfunction " "\nexport function " module "${module}")
string(REPLACE "\nvar " "\nexport var " module "${module}")
file(WRITE "${OUTPUT}/lib/logic.js" "// Generated from plasmoid/package/contents/code/logic.js: edit that file.\n${module}")
execute_process(COMMAND "${COMPILE_SCHEMAS}" --strict "${OUTPUT}/schemas" COMMAND_ERROR_IS_FATAL ANY)
