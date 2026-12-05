file(GLOB_RECURSE PRIVATE_SOURCES CONFIGURE_DEPENDS "*.cpp")

add_library(Model2 STATIC
    ${PRIVATE_SOURCES}
)

target_include_directories(Model2
    PUBLIC
        ${CMAKE_SOURCE_DIR}
)

# ModernM2 (wxl-modern-m2's physics and wind) is C++20; the model sources build as C++20 with it.
target_compile_features(Model2 PRIVATE cxx_std_20)
