1:1 decl module io
3:8 decl struct Student
4:5 type str -> builtin
4:9 decl field Student.name
5:5 type int -> builtin
5:11 decl field Student.scores
7:14 decl method Student.AddScore
7:23 type int -> builtin
7:27 decl param v
8:9 name scores -> field Student.scores 5:11
8:21 name v -> param v 7:27
11:5 type int -> builtin
11:9 decl method Student.Total
12:9 type int -> builtin
12:13 decl local sum
13:20 type int -> builtin
13:24 decl loopvar i
13:36 name scores -> field Student.scores 5:11
14:13 name sum -> local sum 12:13
14:19 name sum -> local sum 12:13
14:25 name scores -> field Student.scores 5:11
14:32 name i -> loopvar i 13:24
16:16 name sum -> local sum 12:13
19:5 type int -> builtin
19:9 decl method Student.Doubled
20:16 call Total -> method Student.Total 11:9
24:1 type Student -> struct Student 3:8
24:16 decl func Rename
24:23 type Student -> struct Student 3:8
24:31 decl param s
24:37 type str -> builtin
24:41 decl param next
25:9 name next -> param next 24:41
28:5 name s -> param s 24:31
28:14 name next -> param next 24:41
29:12 name s -> param s 24:31
32:6 decl func Main
33:5 type Student -> struct Student 3:8
33:13 decl local kim
33:19 lit Student -> struct Student 3:8
34:5 name kim -> local kim 33:13
35:5 name kim -> local kim 33:13
35:16 call Rename -> func Rename 24:16
35:25 name kim -> local kim 33:13
36:9 name io -> module io 1:1
36:9 call PrintLn -> builtin
38:5 type int -> builtin
38:9 decl local n
38:13 call ToType -> builtin
38:25 name int -> builtin
39:5 name io -> module io 1:1
39:5 call PrintLn -> builtin
39:17 name kim -> local kim 33:13
39:27 name n -> local n 38:9
exit: 0
