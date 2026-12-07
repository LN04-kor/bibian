2:1 decl module io
3:1 decl module fs
5:1 type bool -> builtin
5:6 decl func IsSpace
5:14 type u8 -> builtin
5:17 decl param c
6:12 name c -> param c 5:17
6:24 name c -> param c 5:17
6:37 name c -> param c 5:17
6:50 name c -> param c 5:17
9:1 type int -> builtin
9:5 decl func CountWords
9:16 type str -> builtin
9:20 decl param text
10:5 type int -> builtin
10:9 decl local count
11:5 type bool -> builtin
11:10 decl local inWord
12:16 type int -> builtin
12:20 decl loopvar i
12:32 name text -> param text 9:20
13:13 call IsSpace -> func IsSpace 5:6
13:21 name text -> param text 9:20
13:33 name i -> loopvar i 12:20
14:13 name inWord -> local inWord 11:10
15:21 name inWord -> local inWord 11:10
16:13 name inWord -> local inWord 11:10
17:13 name count -> local count 10:9
17:21 name count -> local count 10:9
20:12 name count -> local count 10:9
23:13 decl func Main
24:5 type str -> builtin
24:9 decl local text
24:21 name fs -> module fs 3:1
24:21 call ReadFile -> func ReadFile <std::fs>:1:12
25:5 name io -> module io 2:1
25:5 call PrintLn -> builtin
25:28 call CountWords -> func CountWords 9:5
25:39 name text -> local text 24:9
exit: 0
