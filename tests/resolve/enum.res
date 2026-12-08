1:1 decl module io
2:6 decl enum Color
2:14 decl enumvalue Color.Red
2:19 decl enumvalue Color.Green
3:6 decl func Main
4:5 type Color -> enum Color 2:6
4:11 decl local c
4:15 name Color -> enum Color 2:6
4:15 name Green -> enumvalue Color.Green 2:19
5:12 name c -> local c 4:11
6:15 name io -> module io 1:1
6:15 call PrintLn -> builtin
7:16 name io -> module io 1:1
7:16 call PrintLn -> builtin
7:28 name c -> local c 4:11
7:31 call ToType -> builtin
7:38 name c -> local c 4:11
7:41 name int -> builtin
exit: 0
