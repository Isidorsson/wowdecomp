# Compiles Engine/Source/Model2/Programs/*.hlsl with fxc into headers (one byte array a variant) for Model2.
set(M2_PROGRAMS_DIR ${CMAKE_SOURCE_DIR}/Engine/Source/Model2/Programs)
set(M2_PROGRAMS_OUT ${CMAKE_BINARY_DIR}/generated/M2Programs)

file(GLOB M2_FXC_CANDIDATES "C:/Program Files (x86)/Windows Kits/10/bin/*/x64/fxc.exe")
list(SORT M2_FXC_CANDIDATES ORDER DESCENDING)
find_program(M2_FXC fxc HINTS "$ENV{WindowsSdkVerBinPath}/x64" ${M2_FXC_CANDIDATES})

if (NOT M2_FXC)
    message(STATUS "fxc not found: particles of several textures draw their first texture")
    return()
endif ()

# name, profile, source, defines...
function(m2_program name profile source)
    set(out ${M2_PROGRAMS_OUT}/${name}.h)
    set(defines)
    foreach (define ${ARGN})
        list(APPEND defines /D ${define})
    endforeach ()
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${M2_PROGRAMS_OUT}
        COMMAND ${M2_FXC} /nologo /O3 /T ${profile} /E main ${defines} /Vn ${name} /Fh ${out} ${M2_PROGRAMS_DIR}/${source}
        DEPENDS ${M2_PROGRAMS_DIR}/${source}
        COMMENT "fxc ${name}"
        VERBATIM)
    set_property(GLOBAL APPEND PROPERTY M2_PROGRAM_HEADERS ${out})
endfunction()

m2_program(kParticleLayersUnlit vs_3_0 ParticleLayersVertex.hlsl LIT=0 LIGHTS=0)
foreach (lights 0 1 2 3 4)
    m2_program(kParticleLayersLit${lights} vs_3_0 ParticleLayersVertex.hlsl LIT=1 LIGHTS=${lights})
endforeach ()
m2_program(kRibbonLayers vs_3_0 ParticleLayersVertex.hlsl LIT=0 LIGHTS=0 RIBBON=1)
m2_program(kParticleLayersPixel ps_3_0 ParticleLayersPixel.hlsl ALPHATEST=0)
m2_program(kParticleLayersPixelAlphaTest ps_3_0 ParticleLayersPixel.hlsl ALPHATEST=1)
m2_program(kDepthDebugPixel ps_3_0 DepthDebugPixel.hlsl)
m2_program(kGroundConformVertex vs_3_0 GroundConformVertex.hlsl)
m2_program(kGroundConformPixel ps_3_0 GroundConformPixel.hlsl)

get_property(M2_PROGRAM_HEADERS GLOBAL PROPERTY M2_PROGRAM_HEADERS)
target_sources(Model2 PRIVATE ${M2_PROGRAM_HEADERS})
target_include_directories(Model2 PRIVATE ${M2_PROGRAMS_OUT})
target_compile_definitions(Model2 PRIVATE M2_PARTICLE_LAYER_PROGRAMS=1)
