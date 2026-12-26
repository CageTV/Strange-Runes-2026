cmake_minimum_required(VERSION 3.21)
project(StrangeRunesNG VERSION 1.0.0 LANGUAGES CXX)

# alandtse's CommonLibSSE-NG (branch ng): knows Skyrim 1.5.97 to 1.7.x
set(COMMONLIB_DIR "F:/WorkSpace/CommonLibSSE-NG-alandtse" CACHE PATH "CommonLibSSE-NG checkout")
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory("${COMMONLIB_DIR}" CommonLibSSE EXCLUDE_FROM_ALL)
include("${COMMONLIB_DIR}/cmake/CommonLibSSE.cmake")

add_commonlibsse_plugin(StrangeRunesNG NAME StrangeRunesNG AUTHOR "CageTV" VERSION ${PROJECT_VERSION}
    SOURCES src/main.cpp src/Runes.cpp src/PlayerRunes.cpp)
target_compile_features(StrangeRunesNG PRIVATE cxx_std_23)
target_precompile_headers(StrangeRunesNG PRIVATE src/PCH.h)
target_link_options(StrangeRunesNG PRIVATE $<$<CONFIG:Release>:/OPT:REF /OPT:ICF>)
