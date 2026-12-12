/* 내장 메서드 (Spec 6.10): T[]의 Push(T), Len() int, Sort() (mut, 숫자·str 원소), Pop() T (mut, 끝 원소를 꺼냄),
 * RemoveAt(int) (mut, 순서 유지, 빠진 원소는 해제), Insert(int, T) (mut, 순서 유지), Clear() (mut, 모두 해제),
 * Resize(int, T) (mut, 늘리면 T의 복사로 채움), Reverse() (mut), Contains(T) bool, IndexOf(T) int (==가 되는 원소);
 * str의 ByteLen() int, ByteAt(int) u8, Append(str) (mut), AppendByte(u8) (mut).
 * 내장 함수(Print, PrintLn, ReadFile)와 변환(int, u8, float)은 check.c의 호출 검사에 있다. */
#include "types/types_internal.h"

#include <string.h>

bool builtin_method_mutates(const char *name) {
    static const char *const names[] = {"Push",  "Sort",    "Pop",     "RemoveAt", "Insert",
                                        "Clear", "Resize", "Reverse", "Append",   "AppendByte"};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (strcmp(name, names[i]) == 0) return true;
    return false;
}

bool type_has_eq(TypeTable *tt, TypeId t) {
    return type_is_numeric(t) || t == T_BOOL || t == T_STR || type_info(tt, t)->kind == TY_ENUM;
}

bool builtin_method(TypeTable *tt, TypeId recv, const char *name, BuiltinMethod *out) {
    const TypeInfo *t = type_info(tt, recv);
    memset(out, 0, sizeof *out);
    if (t->kind == TY_ARRAY) {
        if (strcmp(name, "Push") == 0) {
            *out = (BuiltinMethod){T_VOID, 1, t->elem, 0};
            return true;
        }
        if (strcmp(name, "Sort") == 0) { /* mut: 오름차순. 숫자와 str 배열만 */
            if (!type_is_numeric(t->elem) && t->elem != T_STR) return false;
            *out = (BuiltinMethod){T_VOID, 0, 0, 0};
            return true;
        }
        if (strcmp(name, "Len") == 0) {
            *out = (BuiltinMethod){T_INT, 0, 0, 0};
            return true;
        }
        if (strcmp(name, "Pop") == 0) {
            *out = (BuiltinMethod){t->elem, 0, 0, 0};
            return true;
        }
        if (strcmp(name, "RemoveAt") == 0) {
            *out = (BuiltinMethod){T_VOID, 1, T_INT, 0};
            return true;
        }
        if (strcmp(name, "Insert") == 0) { /* mut: i 자리에 넣고 뒤를 민다. 소유 값은 Push처럼 옮긴다 */
            *out = (BuiltinMethod){T_VOID, 2, T_INT, t->elem};
            return true;
        }
        if (strcmp(name, "Resize") == 0) { /* mut: 길이를 n으로. 늘어난 칸은 v의 복사 (v는 빌린다) */
            *out = (BuiltinMethod){T_VOID, 2, T_INT, t->elem};
            return true;
        }
        if (strcmp(name, "Clear") == 0 || strcmp(name, "Reverse") == 0) {
            *out = (BuiltinMethod){T_VOID, 0, 0, 0};
            return true;
        }
        if (strcmp(name, "Contains") == 0 || strcmp(name, "IndexOf") == 0) { /* ==가 되는 원소만 */
            if (!type_has_eq(tt, t->elem)) return false;
            *out = (BuiltinMethod){strcmp(name, "Contains") == 0 ? T_BOOL : T_INT, 1, t->elem, 0};
            return true;
        }
    } else if (t->kind == TY_STR) {
        if (strcmp(name, "ByteLen") == 0) {
            *out = (BuiltinMethod){T_INT, 0, 0, 0};
            return true;
        }
        if (strcmp(name, "Append") == 0) { /* mut: 받는 문자열 끝에 붙인다. 인자는 빌린다. 정수도 받는다 (check.c method_call) */
            *out = (BuiltinMethod){T_VOID, 1, T_STR, 0};
            return true;
        }
        if (strcmp(name, "AppendByte") == 0) { /* mut: 바이트 하나를 붙인다 */
            *out = (BuiltinMethod){T_VOID, 1, T_U8, 0};
            return true;
        }
        if (strcmp(name, "ByteAt") == 0) {
            *out = (BuiltinMethod){T_U8, 1, T_INT, 0};
            return true;
        }
    }
    return false;
}
