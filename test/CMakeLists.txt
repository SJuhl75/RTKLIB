add_subdirectory(utest)
# u-blox firmware query utility
add_executable(ubx_fwquery ubx_fwquery.c)
target_link_libraries(ubx_fwquery)