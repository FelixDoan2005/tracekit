# Writes an llvm-mca report for each wrapper in kernels.cpp.
# Run from the project root with: make mca

find_program(CLANG_CL clang-cl)
find_program(LLVM_MCA llvm-mca)
if(NOT CLANG_CL OR NOT LLVM_MCA)
    message(FATAL_ERROR "make mca needs clang-cl and llvm-mca on PATH.")
endif()

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(out "${root}/build/mca")
file(MAKE_DIRECTORY "${out}")

# STEP 1: TURN KERNELS.CPP INTO ASSEMBLY

# These flags are the ones CMake gives the clang-cl Release benchmark.
execute_process(
    COMMAND "${CLANG_CL}" /nologo /DWIN32 /D_WINDOWS /EHsc /O2 /Ob2 /DNDEBUG -std:c++20 -MD
            "-I${root}/include" /c /FA "/Fa${out}/kernels.s" "/Fo${out}/kernels.obj"
            "${root}/tools/mca/kernels.cpp"
    COMMAND_ERROR_IS_FATAL ANY
)

# STEP 2: CUT OUT ONE FUNCTION BY NAME

# Keeps the instructions from the function's label to its first return or tail call.
# That is the path the compiler laid out first.
function(extract_function name)
    file(READ "${out}/kernels.s" assembly)

    # CMake treats these characters specially in lists, so hide them while splitting.
    string(REPLACE ";" "<semi>" assembly "${assembly}")
    string(REPLACE "[" "<open>" assembly "${assembly}")
    string(REPLACE "]" "<close>" assembly "${assembly}")
    string(REGEX REPLACE "\r?\n" ";" lines "${assembly}")

    set(inside FALSE)
    set(body ".intel_syntax noprefix\n")
    foreach(line IN LISTS lines)
        if(line MATCHES "^${name}:")
            set(inside TRUE)
        elseif(inside)
            # Lines starting with a dot or a hash are notes for tools, not instructions.
            if(NOT line MATCHES "^[ \t]*[.#]" OR line MATCHES "^\\.LBB")
                string(APPEND body "${line}\n")
            endif()
            if(line MATCHES "^\tret" OR line MATCHES "TAILCALL")
                break()
            endif()
        endif()
    endforeach()

    if(NOT inside)
        message(FATAL_ERROR "${name} was not found in kernels.s")
    endif()

    string(REPLACE "<semi>" ";" body "${body}")
    string(REPLACE "<open>" "[" body "${body}")
    string(REPLACE "<close>" "]" body "${body}")
    file(WRITE "${out}/${name}.s" "${body}")
endfunction()

# STEP 3: RUN LLVM-MCA ON EACH ONE

foreach(name mca_record mca_now_ns mca_scope)
    extract_function(${name})

    # raptorlake models the performance core of the i5-1335U.
    execute_process(
        COMMAND "${LLVM_MCA}" -mcpu=raptorlake "${out}/${name}.s"
        OUTPUT_FILE "${out}/${name}.txt"
        ERROR_FILE "${out}/${name}.warnings.txt"
        COMMAND_ERROR_IS_FATAL ANY
    )
    message(STATUS "Wrote build/mca/${name}.txt")
endforeach()
