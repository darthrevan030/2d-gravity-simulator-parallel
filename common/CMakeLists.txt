add_library(common STATIC)
target_sources(common PRIVATE
    src/progargs.cpp
    src/input_parser.cpp
    src/config_writer.cpp
    src/collision_grid.cpp
    src/par_config.cpp
    src/profile.cpp
    src/simulation.cpp
    include/point.hpp
    include/par_config.hpp
    include/profile.hpp
    include/simulation.hpp
)

target_include_directories(common PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(common PUBLIC TBB::tbb)

if(PARGRAV_PROFILE)
  target_compile_definitions(common PUBLIC PARGRAV_PROFILE)
endif()
