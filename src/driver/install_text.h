/* install_text: 설치에 쓰는 순수 문자열 변환 (플랫폼 호출 없음, 단위 테스트 대상).
 * 돌려주는 문자열은 모두 bbn_malloc으로 할당하며 호출자가 free한다. */
#ifndef BBN_INSTALL_TEXT_H
#define BBN_INSTALL_TEXT_H

#include <stdbool.h>
#include <stddef.h>

#define RC_BLOCK_BEGIN "# >>> bibian >>>"
#define RC_BLOCK_END "# <<< bibian <<<"

/* 셸 설정 파일 내용 text에서 기존 bibian 블록을 지우고, 맨 끝에 body(줄 단위, \n)를 블록으로 붙인다.
 * text가 CRLF를 쓰면 블록도 CRLF. 비어 있지 않은 text와 블록 사이에는 줄바꿈 하나를 넣는다
 * (text가 줄바꿈으로 끝나면 결과적으로 빈 줄 하나). rc_block_remove가 정확히 되돌린다. */
char *rc_block_add(const char *text, const char *body);

/* bibian 블록과 rc_block_add가 넣은 앞쪽 줄바꿈 하나를 지운다. 블록이 없으면 text 그대로(*found=false). */
char *rc_block_remove(const char *text, bool *found);

/* 0.0.1-alpha.2의 install.sh가 남긴 줄("# bibian: bbnc PATH", "# bibian: bbnc C compiler"로 끝나는 줄)과
 * 그 바로 앞의 빈 줄을 지운다. 없으면 text 그대로(*found=false). */
char *rc_legacy_remove(const char *text, bool *found);

/* Windows PATH 목록(';' 구분). 비교는 ASCII 대소문자와 끝의 '\' '/'를 무시한다.
 * 바뀌지 않으면 원문 그대로 돌려준다 (%VAR%도 펼치지 않는다). */
char *path_list_add(const char *list, const char *dir, bool *changed);
char *path_list_remove(const char *list, const char *dir, bool *changed);

/* 설치 기록 (<prefix>/bin/.bibian-install): uninstall은 여기 적힌 것만 되돌린다. */
typedef struct {
    bool path_added;  /* Windows: 사용자 PATH에 bin 폴더를 넣었다 */
    char *bbn_cc;     /* Windows: 사용자 BBN_CC를 이 값으로 넣었다 (NULL이면 안 넣음) */
    char **rc_files;  /* POSIX: bibian 블록을 넣은 셸 설정 파일 */
    size_t n_rc;
    char *fish_file;  /* POSIX: 만든 fish 설정 파일 (NULL이면 없음) */
} InstallRecord;

char *record_write(const InstallRecord *r);
/* 형식이 틀리면 false (*r은 비워 둔다). 성공하면 record_free로 해제한다. */
bool record_read(const char *text, InstallRecord *r);
void record_free(InstallRecord *r);

/* Windows 더블클릭: 인자 없이 탐색기에서 실행됐으면 설치를 제안한다 */
bool should_offer_install(int argc, bool from_explorer);

#endif
