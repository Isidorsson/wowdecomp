file(GLOB_RECURSE PRIVATE_SOURCES CONFIGURE_DEPENDS "*.cpp")

# Not in the original: the saved logins' login-screen script, built into the client (SavedLogins.cpp)
set(SAVED_LOGINS_LUA_DIR ${CMAKE_BINARY_DIR}/generated/glue)
set(SAVED_LOGINS_LUA_HEADER ${SAVED_LOGINS_LUA_DIR}/SavedLoginsLua.h)
add_custom_command(
    OUTPUT ${SAVED_LOGINS_LUA_HEADER}
    COMMAND ${CMAKE_COMMAND} -DINPUT=${CMAKE_CURRENT_SOURCE_DIR}/SavedLogins.lua -DOUTPUT=${SAVED_LOGINS_LUA_HEADER}
            -DNAME=SAVED_LOGINS_LUA -P ${CMAKE_SOURCE_DIR}/cmake/EmbedLua.cmake
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/SavedLogins.lua ${CMAKE_SOURCE_DIR}/cmake/EmbedLua.cmake
    VERBATIM
)

add_library(Glue STATIC
    ${PRIVATE_SOURCES}
    ${SAVED_LOGINS_LUA_HEADER}
)

target_include_directories(Glue
    PUBLIC
        ${CMAKE_SOURCE_DIR}
    PRIVATE
        ${SAVED_LOGINS_LUA_DIR}
)
