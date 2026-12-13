# bbnc check --json --stdin: 내용은 표준 입력, 경로와 use 기준 폴더는 인자 (디스크의 파일과 달라도 된다)
set(dir ${CMAKE_CURRENT_LIST_DIR})
file(WRITE ${WORK}/bad.txt "use std::io\n\nvoid Main() {\n    io::PrintLn(zz)\n}\n")
execute_process(COMMAND ${BBNC} check --json --stdin ${dir}/check_json.bbn INPUT_FILE ${WORK}/bad.txt
                RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
string(JSON msg GET "${out}" diagnostics 0 message)
string(JSON file GET "${out}" diagnostics 0 file)
if(NOT rc EQUAL 1 OR NOT msg STREQUAL "unknown name 'zz'" OR NOT file STREQUAL "${dir}/check_json.bbn")
  message(FATAL_ERROR "stdin text not checked: rc=${rc} ${out} ${err}")
endif()
# use "x.bbn"은 인자 파일의 폴더에서 찾는다 (작업 폴더가 달라도). 인자 파일은 디스크에 없어도 된다
file(WRITE ${WORK}/good.txt "use \"stdin_helper.bbn\"\nuse std::io\n\nvoid Main() {\n    io::PrintLn(stdin_helper::Two())\n}\n")
execute_process(COMMAND ${BBNC} check --json --stdin ${dir}/not_on_disk.bbn INPUT_FILE ${WORK}/good.txt
                WORKING_DIRECTORY ${WORK} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
string(JSON n LENGTH "${out}" diagnostics)
if(NOT rc EQUAL 0 OR NOT n EQUAL 0)
  message(FATAL_ERROR "use relative to the file argument failed: rc=${rc} ${out} ${err}")
endif()
