cmake_minimum_required(VERSION 3.20)
project(crosstalk2handy VERSION 0.1.0 LANGUAGES C)

list(APPEND CMAKE_MODULE_PATH "$ENV{HOME}/.config/cmake")
include(std)
set(STD_PROJ_PREFIX "crosstalk2handy")

set(CROSSTALK2HANDY_LIBRESTEAM_PREFIX "" CACHE PATH "LibreSteam install prefix holding include/")

set(CROSSTALK2HANDY_SRC
    src/hdy/hdy.c
    src/api/api.c
    src/pad/pad.c
    src/haptic/haptic.c
    src/devreg/devreg.c
)

add_library(crosstalk2handy SHARED ${CROSSTALK2HANDY_SRC})
set_target_properties(crosstalk2handy PROPERTIES
    PREFIX ""
    OUTPUT_NAME "handy"
    SUFFIX ".dangext"
    C_VISIBILITY_PRESET hidden
    STD_YESREALLYDONOTSTRIPTHISWINDOWSBINARY ON
)
target_include_directories(crosstalk2handy PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

set(CROSSTALK2HANDY_LIBRESTEAM_HINT_INC "")
if(CROSSTALK2HANDY_LIBRESTEAM_PREFIX)
    set(CROSSTALK2HANDY_LIBRESTEAM_HINT_INC "${CROSSTALK2HANDY_LIBRESTEAM_PREFIX}/include")
endif()

find_path(CROSSTALK2HANDY_DANGLING_INC dangling/core/err.h REQUIRED)
find_path(CROSSTALK2HANDY_LIBRESTEAM_INC libresteam/mod/mod.h HINTS ${CROSSTALK2HANDY_LIBRESTEAM_HINT_INC} REQUIRED)
find_path(CROSSTALK2HANDY_CJSON_INC cjson/cJSON.h REQUIRED)
target_include_directories(crosstalk2handy SYSTEM PRIVATE
    ${CROSSTALK2HANDY_DANGLING_INC}
    ${CROSSTALK2HANDY_LIBRESTEAM_INC}
    ${CROSSTALK2HANDY_CJSON_INC}
)

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    find_library(CROSSTALK2HANDY_DANGLING_LIB NAMES libdangling.dll.a REQUIRED)
    find_library(CROSSTALK2HANDY_CJSON_LIB NAMES libcjson.a cjson REQUIRED)
    target_sources(crosstalk2handy PRIVATE src/hdy/hdy.def)
    target_link_options(crosstalk2handy PRIVATE -static)
else()
    find_library(CROSSTALK2HANDY_DANGLING_LIB NAMES dangling REQUIRED)
    find_library(CROSSTALK2HANDY_CJSON_LIB NAMES cjson REQUIRED)
    target_link_options(crosstalk2handy PRIVATE "LINKER:--defsym=dangmod_init=crosstalk2handy_hdy_init")
endif()

target_link_libraries(crosstalk2handy PRIVATE ${CROSSTALK2HANDY_DANGLING_LIB} ${CROSSTALK2HANDY_CJSON_LIB})
