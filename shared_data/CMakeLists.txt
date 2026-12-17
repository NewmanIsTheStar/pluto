# INTERFACE library
add_library(shared_data INTERFACE)
add_library(project::shared_data ALIAS shared_data)

# source files
target_sources(shared_data INTERFACE
    ${CMAKE_CURRENT_LIST_DIR}/shared_data.c                        
)

# headers
target_include_directories(shared_data INTERFACE 
    ${CMAKE_CURRENT_LIST_DIR}
)

# link dependencies
target_link_libraries(shared_data INTERFACE
    pluto_core 
    utility
    application
    config
    pico_stdlib 
    hardware_pio
    hardware_flash
    hardware_dma
    pico_cyw43_arch_lwip_sys_freertos
)

