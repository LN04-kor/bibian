file(REMOVE_RECURSE "${WORK}")
set(prefix "${WORK}/install prefix")
set(cmd "${CMAKE_COMMAND}" -E env "BIBIAN_PREFIX=${prefix}" "${BBNC}" toolchain)

function(check expected_rc expected_out)
  execute_process(COMMAND ${cmd} ${ARGN} RESULT_VARIABLE rc
    OUTPUT_VARIABLE out ERROR_VARIABLE err)
  string(STRIP "${out}" out)
  string(REPLACE "\r\n" "\n" out "${out}")
  if(NOT rc STREQUAL "${expected_rc}" OR NOT out STREQUAL "${expected_out}")
    message(FATAL_ERROR "toolchain ${ARGN}: exit=${rc}; stdout='${out}'; stderr='${err}'")
  endif()
endfunction()

check(0 "" list)
foreach(v 0.0.8-alpha.2 0.0.9)
  set(bin "${prefix}/versions/${v}/bin")
  file(MAKE_DIRECTORY "${bin}")
  file(COPY "${BBNC}" DESTINATION "${bin}")
endforeach()
file(MAKE_DIRECTORY "${prefix}/versions/0.0.10/bin/bbnc${EXE_SUFFIX}")
check(0 "0.0.8-alpha.2\n0.0.9" list)
execute_process(COMMAND "${BBNC}" version OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE)
check(0 "${version}" run 0.0.8-alpha.2 version)
check(1 "" run 0.0.10 version)
check(2 "" run ../0.0.9 version)
check(2 "" run 0.0.9. version)
check(2 "" run 0.0.9)
file(WRITE "${WORK}/args.bbn" [=[
use std::io
use std::os
int Main() {
    str[] args <- os::Args()
    io::PrintLn(args[0], ":", args[1])
    return 42
}
]=])
check(42 "one:two words" run 0.0.9 run "${WORK}/args.bbn" one "two words")
