add_executable(pargrav-soa)
target_sources(pargrav-soa PRIVATE 
    src/main.cpp
    include/particle_system.hpp
    src/particle_system.cpp
    src/collisions.cpp
    src/integrate.cpp
)

target_include_directories(pargrav-soa PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)

target_link_libraries(pargrav-soa PRIVATE project_warnings GSL common)