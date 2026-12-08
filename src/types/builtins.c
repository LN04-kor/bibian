/* 내장 메서드 (Spec 6.10): T[]의 Push(T), Len() int, Sort() (mut, 숫자·str 원소), Pop() T (mut, 끝 원소를 꺼냄),
 * RemoveAt(int) (mut, 순서 유지, 빠진 원소는 해제); str의 ByteLen() int, ByteAt(int) u8, Append(str) (mut).
 * 내장 함수(Print, PrintLn, ReadFile)와 변환(int, u8, float)은 check.c의 호출 검사에 있다. */
#include "types/types_internal.h"

#include <string.h>

bool builtin_method(TypeTable *tt, TypeId recv, const char *name, BuiltinMethod *out) {
    const TypeInfo *t = type_info(tt, recv);
    memset(out, 0, sizeof *out);
    if (t->kind == TY_ARRAY) {
        if (strcmp(name, "Push") == 0) {
            *out = (BuiltinMethod){T_VOID, 1, t->elem};
            return true;
        }
        if (strcmp(name, "Sort") == 0) { /* mut: 오름차순. 숫자와 str 배열만 */
            if (!type_is_numeric(t->elem) && t->elem != T_STR) return false;
            *out = (BuiltinMethod){T_VOID, 0, 0};
            return true;
        }
        if (strcmp(name, "Len") == 0) {
            *out = (BuiltinMethod){T_INT, 0, 0};
            return true;
        }
        if (strcmp(name, "Pop") == 0) {
            *out = (BuiltinMethod){t->elem, 0, 0};
            return true;
        }
        if (strcmp(name, "RemoveAt") == 0) {
            *out = (BuiltinMethod){T_VOID, 1, T_INT};
            return true;
        }
    } else if (t->kind == TY_STR) {
        if (strcmp(name, "ByteLen") == 0) {
            *out = (BuiltinMethod){T_INT, 0, 0};
            return true;
        }
        if (strcmp(name, "Append") == 0) { /* mut: 받는 문자열 끝에 붙인다. 인자는 빌린다 */
            *out = (BuiltinMethod){T_VOID, 1, T_STR};
            return true;
        }
        if (strcmp(name, "ByteAt") == 0) {
            *out = (BuiltinMethod){T_U8, 1, T_INT};
            return true;
        }
    }
    return false;
}
