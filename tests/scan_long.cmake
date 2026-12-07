# io.Scan이 아주 긴 줄(100000바이트, 줄바꿈 없음)을 읽는다. 입력 파일은 저장소에 두지 않고 여기서 만든다.
#   cmake -DBBNC=... -DSRC=tests/run/scan_long.bbn -DWORK=<빌드 폴더> -P tests/scan_long.cmake
string(REPEAT "x" 100000 line)
file(WRITE "${WORK}/scan_long.in" "${line}")
execute_process(COMMAND ${BBNC} run ${SRC} INPUT_FILE "${WORK}/scan_long.in"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0 OR NOT out MATCHES "^100000\r?\n$")
  message(FATAL_ERROR "scan_long: exit ${rc}, output '${out}', error '${err}'")
endif()
