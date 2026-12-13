cmake_minimum_required(VERSION 3.21)
project(bibian VERSION 0.1.0 LANGUAGES C)
# 사전 출시 표기 (SemVer). 비우면 정식 출시: "" → 0.0.1, "alpha.1" → 0.0.1-alpha.1
# CMake의 project(VERSION)은 숫자만 받으므로 따로 둔다. 출시 워크플로도 이 줄을 읽는다.
set(BIBIAN_PRERELEASE "beta.1")
if(BIBIAN_PRERELEASE)
  set(BIBIAN_VERSION "${PROJECT_VERSION}-${BIBIAN_PRERELEASE}")
else()
  set(BIBIAN_VERSION "${PROJECT_VERSION}")
endif()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BBN_SANITIZE "AddressSanitizer + UBSan (clang/gcc, Linux/macOS)" OFF)
option(BBN_BCE_VERIFY "생략한 범위 검사를 남겨 BCE 판단을 확인한다 (asan 프리셋)" OFF)
option(BBN_FAULT_INJECTION "메모리 할당 실패 주입 (BBN_FAIL_ALLOC_AT)" OFF)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Werror -Wno-unused-parameter)
  if(BBN_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
  endif()
endif()

# libbbn: src/<모듈>/*.c 전부 (src/main.c 제외). bbnc와 나중의 언어 서버가 함께 쓴다.
file(GLOB BBN_LIB_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*/*.c)
# 런타임(runtime/bbn_rt.c)을 bbnc 안에 바이트 배열로 넣는다
set(BBN_RT_EMBED ${CMAKE_BINARY_DIR}/generated/bbn_rt_embed.h)
add_custom_command(
  OUTPUT ${BBN_RT_EMBED}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_SOURCE_DIR}/runtime/bbn_rt.c -DOUT=${BBN_RT_EMBED}
          -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${CMAKE_SOURCE_DIR}/runtime/bbn_rt.c ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  VERBATIM)
# 표준 라이브러리 모듈(runtime/std/*.c)도 넣는다. 파일을 더하면 다음 구성 때 자동으로 들어간다.
file(GLOB BBN_STD_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/runtime/std/*.c)
set(BBN_STD_EMBED ${CMAKE_BINARY_DIR}/generated/bbn_std_embed.h)
add_custom_command(
  OUTPUT ${BBN_STD_EMBED}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND ${CMAKE_COMMAND} "-DFILES=${BBN_STD_FILES}" -DOUT=${BBN_STD_EMBED}
          -P ${CMAKE_SOURCE_DIR}/cmake/embed_std.cmake
  DEPENDS ${BBN_STD_FILES} ${CMAKE_SOURCE_DIR}/cmake/embed_std.cmake
  VERBATIM)
# Reuse the platform release installer for 'bbnc toolchain install'.
if(WIN32)
  set(BBN_INSTALLER ${CMAKE_SOURCE_DIR}/packaging/install.ps1)
else()
  set(BBN_INSTALLER ${CMAKE_SOURCE_DIR}/packaging/install.sh)
endif()
set(BBN_INSTALLER_EMBED ${CMAKE_BINARY_DIR}/generated/bbn_installer_embed.h)
add_custom_command(
  OUTPUT ${BBN_INSTALLER_EMBED}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND ${CMAKE_COMMAND} -DIN=${BBN_INSTALLER} -DOUT=${BBN_INSTALLER_EMBED} -DSYMBOL=BBN_INSTALLER
          -P ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  DEPENDS ${BBN_INSTALLER} ${CMAKE_SOURCE_DIR}/cmake/embed.cmake
  VERBATIM)
add_library(bbn STATIC ${BBN_LIB_SOURCES} ${BBN_RT_EMBED} ${BBN_STD_EMBED} ${BBN_INSTALLER_EMBED})
target_include_directories(bbn PUBLIC ${CMAKE_SOURCE_DIR}/src PRIVATE ${CMAKE_BINARY_DIR}/generated)
target_compile_definitions(bbn PUBLIC BBN_VERSION="${BIBIAN_VERSION}")
if(BBN_FAULT_INJECTION)
  target_compile_definitions(bbn PUBLIC BBN_FAULT_INJECTION=1)
endif()
if(BBN_BCE_VERIFY)
  target_compile_definitions(bbn PUBLIC BBN_BCE_VERIFY=1)
endif()

if(WIN32)
  # bbnc.manifest: activeCodePage=UTF-8 (한글·공백 경로), asInvoker
  enable_language(RC)
  add_executable(bbnc ${CMAKE_SOURCE_DIR}/src/main.c ${CMAKE_SOURCE_DIR}/src/bbnc.rc)
else()
  add_executable(bbnc ${CMAKE_SOURCE_DIR}/src/main.c)
endif()
target_link_libraries(bbnc PRIVATE bbn)
# 뒤 단계가 AST를 재귀로 걷는다. 중첩 한계(P0023, 1000단계)를 Windows에서도 넉넉히 버티게 스택을 8MB로
# (Linux/macOS 기본과 같다).
if(MINGW)
  target_link_options(bbnc PRIVATE -Wl,--stack,8388608)
endif()

enable_testing()
include(${CMAKE_SOURCE_DIR}/tests/tests.cmake)
