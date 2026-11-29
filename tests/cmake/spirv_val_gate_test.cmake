# spirv_val_gate (#136): the cook-time SPIR-V gate (ENGINE_VALIDATE_SHADERS)
# rejects a module the validation layer rejects, and accepts its fixed twin.
# Runs the real quat_spirv_validate_command from cmake/CompileShaders.cmake,
# so a refactor that leaves the gate step empty, or drops the Vulkan target
# environment, fails here instead of silently passing every cook.
#   cmake -DROOT=<repo> -DWORK=<scratch dir> -DSLANGC_EXECUTABLE=<slangc>
#         -DSPIRV_VAL_EXECUTABLE=<spirv-val> -DSPIRV_AS_EXECUTABLE=<spirv-as>
#         -P spirv_val_gate_test.cmake
cmake_policy(VERSION 3.22)
set(ENGINE_VALIDATE_SHADERS ON)
include("${ROOT}/cmake/CompileShaders.cmake")
file(REMOVE_RECURSE "${WORK}")
file(MAKE_DIRECTORY "${WORK}")

# Assembles tests/data/spirv/<name>.spvasm and runs the gate step on it;
# sets <rc_var> / <out_var> to its exit code and output.
function(run_gate name rc_var out_var)
    set(spv "${WORK}/${name}.spv")
    execute_process(
        COMMAND "${SPIRV_AS_EXECUTABLE}" --target-env vulkan1.3
                "${ROOT}/tests/data/spirv/${name}.spvasm" -o "${spv}"
        RESULT_VARIABLE as_rc ERROR_VARIABLE as_err)
    if(NOT as_rc EQUAL 0)
        message(FATAL_ERROR "spirv_val_gate: spirv-as ${name}.spvasm failed (${as_rc}): ${as_err}")
    endif()
    quat_spirv_validate_command(step "${spv}")
    list(POP_FRONT step keyword)
    if(NOT keyword STREQUAL "COMMAND" OR NOT step)
        message(FATAL_ERROR "spirv_val_gate: quat_spirv_validate_command yields no step "
            "with ENGINE_VALIDATE_SHADERS=ON (got '${keyword};${step}')")
    endif()
    execute_process(COMMAND ${step} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE out)
    set(${rc_var} "${rc}" PARENT_SCOPE)
    set(${out_var} "${out}" PARENT_SCOPE)
endfunction()

run_gate(plain_function_array rc out)
if(NOT rc EQUAL 0)
    message(FATAL_ERROR "spirv_val_gate: the gate rejects a valid module (${rc}):\n${out}")
endif()

run_gate(strided_function_array rc out)
if(rc EQUAL 0)
    message(FATAL_ERROR "spirv_val_gate: the gate accepts an ArrayStride on a Function "
        "variable's type (VUID-StandaloneSpirv-None-10684)")
endif()
string(FIND "${out}" "VUID-StandaloneSpirv-None-10684" at)
if(at EQUAL -1)
    message(FATAL_ERROR "spirv_val_gate: rejected, but not for VUID-StandaloneSpirv-None-10684:\n${out}")
endif()
