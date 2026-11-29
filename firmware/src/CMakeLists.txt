FILE(GLOB_RECURSE app_sources ${CMAKE_SOURCE_DIR}/src/*.c)
# Headers are included with their folder, from src/: "net/tcp_server.h".
idf_component_register(SRCS ${app_sources} INCLUDE_DIRS ".")
