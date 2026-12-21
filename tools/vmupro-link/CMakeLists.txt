cmake_minimum_required(VERSION 3.16)

# 8BitMods' VMU Pro SDK (github.com/AppCakeLtd/vmupro-sdk), where build.sh says
set(EXTRA_COMPONENT_DIRS $ENV{VMUPRO_SDK}/sdk/c)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(retrods_link)

include(elf_loader)
project_elf(retrods_link)

target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE -Wl,--unresolved-symbols=ignore-all)
