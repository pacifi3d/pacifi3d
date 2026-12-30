# Turns a file into a C header, for the icon. It is done by CMake so that nothing
# has to be built and run first, which cross-compiling would make harder.
#
# Usage:
#   cmake -DINPUT=<file> -DOUTPUT=<header> -DSYMBOL=<c_identifier> -P bin2h.cmake

if(NOT DEFINED INPUT OR NOT DEFINED OUTPUT OR NOT DEFINED SYMBOL)
    message(FATAL_ERROR "bin2h.cmake requires -DINPUT, -DOUTPUT, and -DSYMBOL")
endif()

file(READ "${INPUT}" hex_data HEX)
string(LENGTH "${hex_data}" hex_len)
math(EXPR byte_count "${hex_len} / 2")

set(out "/* ${INPUT} */\n#ifndef _${SYMBOL}_H_\n#define _${SYMBOL}_H_\n\n")
string(APPEND out "static char ${SYMBOL}[${byte_count}] = {\n    ")

set(per_line 15)
set(idx 0)
while(idx LESS byte_count)
    math(EXPR hex_pos "${idx} * 2")
    string(SUBSTRING "${hex_data}" "${hex_pos}" 2 byte_hex)
    string(APPEND out "0x${byte_hex},")
    math(EXPR idx "${idx} + 1")
    math(EXPR rem "${idx} % ${per_line}")
    if(rem EQUAL 0)
        string(APPEND out "\n    ")
    endif()
endwhile()

string(APPEND out "\n};\n#endif /* _${SYMBOL}_H_ */\n")
file(WRITE "${OUTPUT}" "${out}")
