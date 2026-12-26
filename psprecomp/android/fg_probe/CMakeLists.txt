# The frame generation test app's libmain.so (probe.cpp) and the two helper programs it starts. build.py drives it.
cmake_minimum_required(VERSION 3.20)
project(fg_probe C CXX)
set(CMAKE_CXX_STANDARD 17)
include(${PSPRECOMP_DEPS_CMAKE})
set(rt ${CMAKE_CURRENT_SOURCE_DIR}/../../runtime)
add_subdirectory(${rt}/fg_helper fg_helper)
set(cacert ${CMAKE_CURRENT_BINARY_DIR}/psp_cacert.cpp)
execute_process(COMMAND ${CMAKE_COMMAND} -DPEM=${rt}/assets/ca/cacert.pem -DOUT=${cacert} -P ${rt}/assets/embed_cacert.cmake)
add_library(main SHARED probe.cpp ${cacert} ${rt}/src/psp_fg_host.cpp ${rt}/src/psp_fg_install.cpp ${rt}/src/psp_download.cpp
    ${rt}/src/psp_gpu_driver.cpp ${rt}/src/hle/psp_http.cpp ${rt}/src/hle/psp_cloudsync.cpp ${rt}/src/hle/psp_savemgr.cpp
    ${rt}/src/hle/psp_savebackup.cpp ${rt}/src/hle/psp_savedata_crypto.cpp)
target_include_directories(main PRIVATE ${rt}/include ${rt}/src ${rt}/src/hle)
target_compile_definitions(main PRIVATE PSPRECOMP_HAVE_FG PSPRECOMP_HAVE_VKGL PSPRECOMP_HAVE_MBEDTLS PSPRECOMP_HAVE_ADRENOTOOLS VK_NO_PROTOTYPES)
target_link_libraries(main PRIVATE PkgConfig::SDL2 PkgConfig::MBEDTLS PkgConfig::ADRENOTOOLS z log android)
target_link_options(main PRIVATE -Wl,--no-undefined)
