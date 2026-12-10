# 파일을 바이트 배열 헤더로 만든다. 기본 배열 이름은 BBN_RT.
#   cmake -DIN=runtime/bbn_rt.c -DOUT=build/generated/bbn_rt_embed.h -P cmake/embed.cmake
if(NOT DEFINED SYMBOL)
  set(SYMBOL BBN_RT)
endif()
file(READ "${IN}" hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${hex}")
string(REGEX REPLACE "((0x..,){24})" "\\1\n" bytes "${bytes}")
file(WRITE "${OUT}.tmp" "/* 자동 생성: cmake/embed.cmake. 고치지 말 것 */\nstatic const unsigned char ${SYMBOL}[] = {\n${bytes}0x00};\n")
file(COPY_FILE "${OUT}.tmp" "${OUT}" ONLY_IF_DIFFERENT)
file(REMOVE "${OUT}.tmp")
