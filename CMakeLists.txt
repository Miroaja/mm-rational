cmake_minimum_required(VERSION 3.19)
project(mm_rational LANGUAGES CXX)

# mm::rational: one header, <mm/rational.hpp>. The header is staged under mm/ in the build
# directory, so the include path is the same as after `make install`.
#
#   FetchContent_Declare(mm_rational GIT_REPOSITORY https://github.com/Miroaja/mm-rational.git GIT_TAG main)
#   FetchContent_MakeAvailable(mm_rational)
#   target_link_libraries(app PRIVATE mm::rational)

set(mm_rational_inc "${CMAKE_CURRENT_BINARY_DIR}/inc")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/rational.hpp" "${mm_rational_inc}/mm/rational.hpp" COPYONLY)

add_library(mm_rational INTERFACE)
add_library(mm::rational ALIAS mm_rational)
target_include_directories(mm_rational INTERFACE "$<BUILD_INTERFACE:${mm_rational_inc}>" "$<INSTALL_INTERFACE:include>")
target_compile_features(mm_rational INTERFACE cxx_std_23)

include(GNUInstallDirs)
install(FILES rational.hpp DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/mm")
