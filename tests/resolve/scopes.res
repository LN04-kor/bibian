1:1 decl module io
3:1 type int -> builtin
3:5 decl func Twice
3:11 type int -> builtin
3:15 decl param n
4:5 type int -> builtin
4:9 decl local r
4:13 name n -> param n 3:15
4:17 name n -> param n 3:15
5:12 name r -> local r 4:9
8:6 decl func Main
9:5 type int -> builtin
9:9 decl local total
10:16 type int -> builtin
10:20 decl loopvar i
11:9 type int -> builtin
11:13 decl local step
11:20 call Twice -> func Twice 3:5
11:26 name i -> loopvar i 10:20
12:9 name total -> local total 9:9
12:17 name total -> local total 9:9
12:25 name step -> local step 11:13
13:20 type int -> builtin
13:24 decl loopvar j
13:28 name i -> loopvar i 10:20
14:13 name total -> local total 9:9
14:21 name total -> local total 9:9
14:29 name j -> loopvar j 13:24
16:15 name total -> local total 9:9
17:13 break -> loop 16:9
20:9 name total -> local total 9:9
21:9 type int -> builtin
21:13 decl local step
22:9 name io -> module io 1:1
22:9 call PrintLn -> builtin
22:20 name step -> local step 21:13
24:9 type int -> builtin
24:13 decl local step
25:9 name io -> module io 1:1
25:9 call PrintLn -> builtin
25:20 name step -> local step 24:13
27:5 name io -> module io 1:1
27:5 call PrintLn -> builtin
27:16 name total -> local total 9:9
exit: 0
