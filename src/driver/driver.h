/* driver: 명령줄 해석과 단계 연결. 언어 서버도 이 모듈을 재사용한다. */
#ifndef BBN_DRIVER_H
#define BBN_DRIVER_H

/* 종료 코드: 0 성공, 1 컴파일 오류, 2 명령줄 오류, 3 메모리 부족.
 * run은 실행한 프로그램의 종료 코드를 돌려준다. */
int driver_run(int argc, char **argv);

#endif
