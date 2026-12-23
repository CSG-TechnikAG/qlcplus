if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT OR NOT DEFINED NAME)
    message(FATAL_ERROR "spirv_header.cmake requires INPUT, OUTPUT and NAME")
endif()
file(READ "${INPUT}" _data)
file(WRITE "${OUTPUT}"
"// Generated from GLSL at build time. Do not edit.\n#pragma once\n#include <cstdint>\n\nstatic const uint32_t ${NAME}[] = ${_data};\n")
