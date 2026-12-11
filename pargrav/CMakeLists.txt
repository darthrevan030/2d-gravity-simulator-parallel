add_executable(pargrav)
# The delivered program: the SOA layout (it won the full sweep, perf/results/project-2/), built from
# soa/'s sources under its own name and error prefix. Only main.cpp is its own.
target_sources(pargrav PRIVATE
    src/main.cpp
    ${CMAKE_SOURCE_DIR}/soa/include/particle_system.hpp
    ${CMAKE_SOURCE_DIR}/soa/src/particle_system.cpp
    ${CMAKE_SOURCE_DIR}/soa/src/collisions.cpp
    ${CMAKE_SOURCE_DIR}/soa/src/integrate.cpp
)

target_include_directories(pargrav PRIVATE ${CMAKE_SOURCE_DIR}/soa/include)

target_link_libraries(pargrav PRIVATE project_warnings GSL common)
