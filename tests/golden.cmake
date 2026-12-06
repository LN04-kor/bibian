# 골든 테스트 한 건. ctest와 update-golden이 부른다.
#   -DBBNC=<bbnc 경로> -DMODE=<tokens|ast|resolve|types|ir|errors|run> -DDIR=<입력 폴더>
#   -DNAME=<이름> -DEXT=<기대 출력 확장자> -DACTUAL_DIR=<실제 출력 저장 폴더> [-DUPDATE=1]
#
# 입력: DIR/NAME.bbn. DIR/NAME.cmdline이 있으면 그 줄들을 bbnc 인자로 그대로 쓴다(.bbn 없이도 됨).
#       DIR/NAME.env는 환경 변수(KEY=VALUE 줄), DIR/NAME.filter는 출력 가리기("정규식=>대체" 줄).
#       run 모드에서 DIR/NAME.in은 표준 입력, DIR/NAME.args는 프로그램 인자(한 줄에 하나).
# 실행: DIR에서 파일 이름만으로 실행해 진단의 경로가 환경마다 같게 한다.
# 출력: 표준 출력, 이어서 표준 오류, 마지막 줄 "exit: <종료 코드>". 줄바꿈은 \n으로 맞춘다.
cmake_minimum_required(VERSION 3.21)

if(MODE STREQUAL "errors")
  set(flag check)
elseif(MODE STREQUAL "run")
  set(flag run)
else()
  set(flag dump ${MODE})
endif()

if(EXISTS "${DIR}/${NAME}.cmdline")
  file(STRINGS "${DIR}/${NAME}.cmdline" cmd_args ENCODING UTF-8)
else()
  set(cmd_args ${flag} ${NAME}.bbn)
  if(MODE STREQUAL "run" AND EXISTS "${DIR}/${NAME}.args")
    file(STRINGS "${DIR}/${NAME}.args" prog_args ENCODING UTF-8)
    list(APPEND cmd_args ${prog_args})
  endif()
endif()

set(input_opt "")
if(MODE STREQUAL "run" AND EXISTS "${DIR}/${NAME}.in")
  set(input_opt INPUT_FILE "${DIR}/${NAME}.in")
endif()

# ENCODING UTF8: Windows에서 CMake가 출력을 콘솔 코드 페이지(CP949 등)로 해석하지 않게 한다.
# DIR/NAME.env: 한 줄에 하나씩 KEY=VALUE. 그 환경 변수를 넣고 실행한다.
set(env_prefix "")
if(EXISTS "${DIR}/${NAME}.env")
  file(STRINGS "${DIR}/${NAME}.env" env_vars ENCODING UTF-8)
  set(env_prefix ${CMAKE_COMMAND} -E env ${env_vars})
endif()

execute_process(COMMAND ${env_prefix} ${BBNC} ${cmd_args}
  WORKING_DIRECTORY ${DIR} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err
  ${input_opt} ENCODING UTF8)

set(actual "${out}${err}exit: ${rc}\n")
string(REPLACE "\r\n" "\n" actual "${actual}")

# DIR/NAME.filter: 한 줄에 하나씩 "정규식=>대체". 환경마다 다른 줄(경로, 버전)을 줄 단위로 가린다.
if(EXISTS "${DIR}/${NAME}.filter")
  file(STRINGS "${DIR}/${NAME}.filter" filters ENCODING UTF-8)
  string(REPLACE ";" "\;" f_text "${actual}")
  string(REPLACE "\n" ";" f_lines "${f_text}")
  set(filtered "")
  set(first TRUE)
  foreach(fl IN LISTS f_lines)
    foreach(rule IN LISTS filters)
      string(FIND "${rule}" "=>" at)
      string(SUBSTRING "${rule}" 0 ${at} rx)
      math(EXPR rs "${at} + 2")
      string(SUBSTRING "${rule}" ${rs} -1 rp)
      string(REGEX REPLACE "${rx}" "${rp}" fl "${fl}")
    endforeach()
    if(first)
      set(filtered "${fl}")
      set(first FALSE)
    else()
      string(APPEND filtered "\n${fl}")
    endif()
  endforeach()
  set(actual "${filtered}")
endif()

set(expected_file "${DIR}/${NAME}.${EXT}")

if(UPDATE)
  file(WRITE "${expected_file}" "${actual}")
  message(STATUS "갱신: ${expected_file}")
  return()
endif()

file(MAKE_DIRECTORY "${ACTUAL_DIR}")
if(NOT EXISTS "${expected_file}")
  file(WRITE "${ACTUAL_DIR}/${NAME}.actual" "${actual}")
  message(FATAL_ERROR "기대 출력 파일이 없음: ${expected_file}\n"
    "  만들려면: tools/dev.sh golden (Windows: tools\\dev.ps1 golden)\n"
    "  실제 출력: ${ACTUAL_DIR}/${NAME}.actual")
endif()

file(READ "${expected_file}" expected)
string(REPLACE "\r\n" "\n" expected "${expected}")
if(expected STREQUAL actual)
  return()
endif()

# 처음 다른 줄 찾기
string(REPLACE ";" "\;" e_text "${expected}")
string(REPLACE ";" "\;" a_text "${actual}")
string(REPLACE "\n" ";" e_lines "${e_text}")
string(REPLACE "\n" ";" a_lines "${a_text}")
list(LENGTH e_lines e_n)
list(LENGTH a_lines a_n)
set(i 0)
set(el "<끝>")
set(al "<끝>")
while(TRUE)
  set(el "<끝>")
  set(al "<끝>")
  if(i LESS e_n)
    list(GET e_lines ${i} el)
  endif()
  if(i LESS a_n)
    list(GET a_lines ${i} al)
  endif()
  if(NOT el STREQUAL al OR (i GREATER_EQUAL e_n AND i GREATER_EQUAL a_n))
    break()
  endif()
  math(EXPR i "${i} + 1")
endwhile()
math(EXPR line "${i} + 1")

file(WRITE "${ACTUAL_DIR}/${NAME}.actual" "${actual}")
message(FATAL_ERROR
  "${NAME}.${EXT}: ${line}번째 줄부터 다름\n"
  "  기대: ${el}\n"
  "  실제: ${al}\n"
  "  실제 출력 전체: ${ACTUAL_DIR}/${NAME}.actual")
