add_executable(pargrav-aos)
target_sources(pargrav-aos PRIVATE 
    src/main.cpp
    src/particle_system.cpp
    src/integrate.cpp
    src/collisions.cpp
    include/particle.hpp
    include/particle_system.hpp




#    include/file1.hpp
#    src/file1.cpp
#    include/file2.hpp
#    src/file2.cpp
)

target_include_directories(pargrav-aos PRIVATE 
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

target_link_libraries(pargrav-aos PRIVATE project_warnings GSL common)
