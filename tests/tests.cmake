# 테스트 등록. 파일만 추가하면 다음 구성 때 테스트가 생긴다.
set(BBN_GOLDEN_SCRIPT ${CMAKE_SOURCE_DIR}/tests/golden.cmake)
set(BBN_UPDATE_CMDS "")

# 단위 테스트
add_executable(base_test ${CMAKE_SOURCE_DIR}/tests/unit/base_test.c)
target_link_libraries(base_test PRIVATE bbn)
add_test(NAME unit/base COMMAND base_test)
set_tests_properties(unit/base PROPERTIES LABELS unit)
add_executable(install_test ${CMAKE_SOURCE_DIR}/tests/unit/install_test.c)
target_link_libraries(install_test PRIVATE bbn)
add_test(NAME unit/install COMMAND install_test)
set_tests_properties(unit/install PROPERTIES LABELS unit)
add_executable(cc_test ${CMAKE_SOURCE_DIR}/tests/unit/cc_test.c)
target_link_libraries(cc_test PRIVATE bbn)
add_test(NAME unit/cc COMMAND cc_test)
set_tests_properties(unit/cc PROPERTIES LABELS unit)
add_executable(std_test ${CMAKE_SOURCE_DIR}/tests/unit/std_test.c)
target_link_libraries(std_test PRIVATE bbn)
add_test(NAME unit/std COMMAND std_test)
set_tests_properties(unit/std PROPERTIES LABELS unit)

# tests/<dir>/*.bbn 과 *.cmdline 마다 골든 테스트 하나
function(bbn_golden dir mode ext)
  file(GLOB inputs CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/tests/${dir}/*.bbn ${CMAKE_SOURCE_DIR}/tests/${dir}/*.cmdline)
  set(names "")
  foreach(in IN LISTS inputs)
    get_filename_component(name ${in} NAME_WE)
    list(APPEND names ${name})
  endforeach()
  list(REMOVE_DUPLICATES names)
  set(cmds "${BBN_UPDATE_CMDS}")
  foreach(name IN LISTS names)
    set(args
      -DBBNC=$<TARGET_FILE:bbnc> -DMODE=${mode}
      -DDIR=${CMAKE_SOURCE_DIR}/tests/${dir} -DNAME=${name} -DEXT=${ext}
      -DACTUAL_DIR=${CMAKE_BINARY_DIR}/golden/${dir})
    add_test(NAME ${dir}/${name} COMMAND ${CMAKE_COMMAND} ${args} -P ${BBN_GOLDEN_SCRIPT})
    set_tests_properties(${dir}/${name} PROPERTIES LABELS ${dir})
    list(APPEND cmds COMMAND ${CMAKE_COMMAND} ${args} -DUPDATE=1 -P ${BBN_GOLDEN_SCRIPT})
  endforeach()
  set(BBN_UPDATE_CMDS "${cmds}" PARENT_SCOPE)
endfunction()

bbn_golden(lex tokens tokens)
bbn_golden(parse ast ast)
bbn_golden(resolve resolve res)
bbn_golden(types types types)
bbn_golden(lower ir ir)
bbn_golden(errors errors err)
bbn_golden(run run out)

# run 테스트: 생성 C를 bbnc를 만든 컴파일러로, 경고를 오류로 컴파일한다 (생성 C는 경고 없이 컴파일되어야 한다).
# asan 프리셋은 생성된 프로그램도 sanitizer로 돌려 누수·이중 해제를 잡는다.
set(BBN_RUN_CFLAGS "-Wall -Wextra -Werror")
if(BBN_SANITIZE)
  string(APPEND BBN_RUN_CFLAGS " -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer")
endif()
get_property(run_tests DIRECTORY PROPERTY TESTS)
foreach(t IN LISTS run_tests)
  if(t MATCHES "^run/")
    set_tests_properties(${t} PROPERTIES ENVIRONMENT "BBN_CC=${CMAKE_C_COMPILER};BBN_CFLAGS=${BBN_RUN_CFLAGS}")
  endif()
endforeach()

# C 컴파일러 실패 분류: 사용자 환경 탓인 실패를 "bbnc bug"라고 하지 않는다.
# 컴파일러마다 자기 메시지가 달라 골든 대신 정규식으로 본다 (종료 코드는 1).
set(run_dir "${CMAKE_CURRENT_LIST_DIR}/run")
add_test(NAME run/cc_no_out_dir COMMAND bbnc build hello.bbn -o bbn-no-such-dir/x WORKING_DIRECTORY ${run_dir})
set_tests_properties(run/cc_no_out_dir PROPERTIES
  ENVIRONMENT "BBN_CC=${CMAKE_C_COMPILER}"
  PASS_REGULAR_EXPRESSION "error: cannot write the compiled program"
  FAIL_REGULAR_EXPRESSION "bbnc bug")
add_test(NAME run/cc_bad_option COMMAND bbnc run hello.bbn WORKING_DIRECTORY ${run_dir})
set_tests_properties(run/cc_bad_option PROPERTIES
  ENVIRONMENT "BBN_CC=${CMAKE_C_COMPILER};BBN_CFLAGS=--bbn-no-such-option"
  PASS_REGULAR_EXPRESSION "does not accept an option.*note: BBN_CFLAGS is set"
  FAIL_REGULAR_EXPRESSION "bbnc bug")
add_test(NAME run/cc_not_a_compiler COMMAND bbnc run hello.bbn WORKING_DIRECTORY ${run_dir})
set_tests_properties(run/cc_not_a_compiler PROPERTIES
  ENVIRONMENT "BBN_CC=${CMAKE_COMMAND}"
  PASS_REGULAR_EXPRESSION "error: the C compiler .*(cannot tell why|does not accept an option)"
  FAIL_REGULAR_EXPRESSION "bbnc bug")

# io.Scan: 아주 긴 한 줄 (입력 파일은 테스트가 만든다)
add_test(NAME io/scan_long COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DSRC=${CMAKE_SOURCE_DIR}/tests/scan_long.bbn
  -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/scan_long.cmake)
set_tests_properties(io/scan_long PROPERTIES ENVIRONMENT "BBN_CC=${CMAKE_C_COMPILER};BBN_CFLAGS=${BBN_RUN_CFLAGS}")

# check --json: 편집기용 진단 (VS Code 확장이 읽는다). 오류가 있으면 종료 코드 1, 출력은 표준 출력
add_test(NAME cli/check_json COMMAND bbnc check --json check_json.bbn WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/tests/cli)
set_tests_properties(cli/check_json PROPERTIES WILL_FAIL TRUE)
add_test(NAME cli/check_json_shape COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DSRC=${CMAKE_SOURCE_DIR}/tests/cli/check_json.bbn -P ${CMAKE_SOURCE_DIR}/tests/cli/check_json.cmake)
add_test(NAME cli/check_json_stdin COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DWORK=${CMAKE_CURRENT_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/tests/cli/check_json_stdin.cmake)
add_test(NAME cli/check_json_clean COMMAND bbnc check --json hello.bbn WORKING_DIRECTORY ${run_dir})
set_tests_properties(cli/check_json_clean PROPERTIES PASS_REGULAR_EXPRESSION "^\\{\"diagnostics\": \\[\\], \"hidden\": 0\\}")

# 생성 C에는 use한 std 모듈만 들어간다
add_test(NAME emit/no_unused_modules COMMAND bbnc emit-c hello.bbn WORKING_DIRECTORY ${run_dir})
set_tests_properties(emit/no_unused_modules PROPERTIES
  PASS_REGULAR_EXPRESSION "int main" FAIL_REGULAR_EXPRESSION "bbn_std_fs_")
add_test(NAME emit/used_module COMMAND bbnc emit-c wordcount.bbn WORKING_DIRECTORY ${run_dir})
set_tests_properties(emit/used_module PROPERTIES PASS_REGULAR_EXPRESSION "bbn_std_fs_ReadFile\\(\"wordcount.bbn:")

# 기대 출력 갱신: tools/dev.sh golden
if(BBN_UPDATE_CMDS)
  add_custom_target(update-golden ${BBN_UPDATE_CMDS} DEPENDS bbnc VERBATIM)
else()
  add_custom_target(update-golden COMMAND ${CMAKE_COMMAND} -E echo "골든 테스트 없음")
endif()

# CRLF 파일은 LF 파일과 같은 토큰을 내야 한다 (Review Focus 1)
add_test(NAME lex/crlf_same_as_lf
  COMMAND ${CMAKE_COMMAND} -E compare_files
    ${CMAKE_SOURCE_DIR}/tests/lex/newline.tokens ${CMAKE_SOURCE_DIR}/tests/lex/crlf.tokens)
set_tests_properties(lex/crlf_same_as_lf PROPERTIES LABELS lex)

# setup / uninstall (임시 HOME에서)
add_test(NAME install/setup
  COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DWORK=${CMAKE_BINARY_DIR}/install-test
          -P ${CMAKE_SOURCE_DIR}/tests/install.cmake)
set_tests_properties(install/setup PROPERTIES LABELS install)
add_executable(toolchain_fixture ${CMAKE_SOURCE_DIR}/tests/toolchain_fixture.c)
add_test(NAME install/toolchain
  COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DEXE_SUFFIX=${CMAKE_EXECUTABLE_SUFFIX} -DARCH=${CMAKE_SYSTEM_PROCESSOR}
          -DFIXTURE=$<TARGET_FILE:toolchain_fixture> -DWORK=${CMAKE_BINARY_DIR}/toolchain-test -P ${CMAKE_SOURCE_DIR}/tests/toolchain.cmake)
set_tests_properties(install/toolchain PROPERTIES LABELS install)

if(WIN32)
  add_test(NAME packaging/install_ps1_managed
    COMMAND powershell -NoProfile -ExecutionPolicy Bypass -File
            ${CMAKE_SOURCE_DIR}/tests/packaging/install_ps1_managed_test.ps1
            ${CMAKE_SOURCE_DIR}/packaging/install.ps1 $<TARGET_FILE:bbnc>
            ${CMAKE_BINARY_DIR}/install-ps1-managed-test)
  set_tests_properties(packaging/install_ps1_managed PROPERTIES LABELS install)
endif()


# doctor --fix: 컴파일러 없음 + 터미널 없음 (POSIX)
if(NOT WIN32)
  add_test(NAME doctor/fix_no_tty
    COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DWORK=${CMAKE_BINARY_DIR}/doctor-test
            -P ${CMAKE_SOURCE_DIR}/tests/doctor.cmake)
  set_tests_properties(doctor/fix_no_tty PROPERTIES LABELS doctor)
  add_test(NAME packaging/install_sh
    COMMAND sh ${CMAKE_SOURCE_DIR}/tests/packaging/install_sh_test.sh
            ${CMAKE_SOURCE_DIR}/packaging/install.sh $<TARGET_FILE:bbnc> ${CMAKE_BINARY_DIR}/install-sh-test)
  set_tests_properties(packaging/install_sh PROPERTIES LABELS install)
endif()

# 생성된 main이 콘솔 준비로 시작하는지
add_test(NAME emit/main_console
  COMMAND ${CMAKE_COMMAND} -DBBNC=$<TARGET_FILE:bbnc> -DSRC=${CMAKE_SOURCE_DIR}/tests/run/hello.bbn
          -P ${CMAKE_SOURCE_DIR}/tests/emit_main.cmake)
set_tests_properties(emit/main_console PROPERTIES LABELS emit)

# 사용자 문서의 예제가 실제 컴파일러와 맞는지 (tests/doc_test.c)
add_executable(doc_test ${CMAKE_SOURCE_DIR}/tests/doc_test.c)
foreach(doc INSTALL GRAMMAR ERRORS VSCODE)
  set(doc_work ${CMAKE_BINARY_DIR}/doc-test/${doc})
  file(MAKE_DIRECTORY ${doc_work})
  add_test(NAME docs/${doc} COMMAND doc_test $<TARGET_FILE:bbnc> ${CMAKE_SOURCE_DIR}/packaging/docs/${doc}.md ${doc_work})
  set_tests_properties(docs/${doc} PROPERTIES LABELS docs
    ENVIRONMENT "BBN_CC=${CMAKE_C_COMPILER};BBN_CFLAGS=${BBN_RUN_CFLAGS}")
endforeach()
