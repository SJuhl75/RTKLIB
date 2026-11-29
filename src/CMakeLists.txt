include_directories(. ${CMAKE_SOURCE_DIR}/submodules/NeQuickJRC/lib/include)
set(LIBRARY_OUTPUT_PATH ${PROJECT_SOURCE_DIR}/lib)

if(WIN32)
  add_definitions(-DWIN_DLL)
else()
  add_definitions(-DDLL)
endif()

if (GCC)
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -std=c99 -Wall -O3 -ansi -pedantic -Wno-unused-but-set-variable -Wno-format-overflow -Wno-unused-result -Wpointer-to-int-cast -Wno-format")
endif()

if ("${CMAKE_BUILD_TYPE}" STREQUAL "Release")
    if (GCC)
        set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS} -O3 -fsee -fomit-frame-pointer -fno-signed-zeros -fno-math-errno -funroll-loops")
    endif()
endif()

if(MSVC)
    add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

aux_source_directory(. DIR_SRCS_RTKLIB)
set(DIR_SRCS_RTKLIB_RCV
  ${DIR_SRCS_RTKLIB_RCV}
  rcv/binex.c
  rcv/crescent.c
  rcv/javad.c
  rcv/novatel.c
  rcv/nvs.c
  rcv/rt17.c
  rcv/septentrio.c
  rcv/sirf.c
  rcv/skytraq.c
  rcv/swiftnav.c
  rcv/ublox.c
  rcv/unicore.c
)
list(APPEND DIR_SRCS ${DIR_SRCS_RTKLIB} ${DIR_SRCS_RTKLIB_RCV})

add_library(rtklib_obj OBJECT ${DIR_SRCS} rtklib.h)
set_property(TARGET rtklib_obj PROPERTY C_STANDARD 99)
set_property(TARGET rtklib_obj PROPERTY POSITION_INDEPENDENT_CODE ON)
target_include_directories(rtklib_obj
    PUBLIC ${PROJECT_SOURCE_DIR}/include
)

add_library(rtklib SHARED $<TARGET_OBJECTS:rtklib_obj>)
set_property(TARGET rtklib PROPERTY C_STANDARD 99)

target_include_directories(rtklib
    PUBLIC ${PROJECT_SOURCE_DIR}/include
)

if(WIN32)
  target_link_libraries(rtklib wsock32 ws2_32 winmm json-c nequick)
  add_definitions(-DWIN_DLL)
else()
  target_link_libraries(rtklib m pthread json-c nequick)
  add_definitions(-DDLL)
endif()

# Selbstenthaltene str2str-Variante: statische librtklib, keine .so zur Laufzeit.
# Opt-in ueber -DBUILD_STATIC_STR2STR=ON bzw. -DBUILD_STATIC_RTKRCV=ON
# (siehe scripts/build-str2str.sh --static / --rtkrcv).
if(BUILD_STATIC_STR2STR OR BUILD_STATIC_RTKRCV)
  add_library(rtklib_static STATIC $<TARGET_OBJECTS:rtklib_obj>)
  set_property(TARGET rtklib_static PROPERTY C_STANDARD 99)
  set_target_properties(rtklib_static PROPERTIES OUTPUT_NAME rtklib)
  target_include_directories(rtklib_static
      PUBLIC ${PROJECT_SOURCE_DIR}/include
  )
  if(WIN32)
    target_link_libraries(rtklib_static wsock32 ws2_32 winmm json-c nequick)
  else()
    target_link_libraries(rtklib_static m pthread json-c nequick)
  endif()
endif()

install(TARGETS rtklib RUNTIME DESTINATION lib)
