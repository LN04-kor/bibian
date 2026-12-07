1:1 decl module io
2:1 decl module fs
4:13 decl func Main
5:5 type str -> builtin
5:9 decl local text
5:21 name fs -> module fs 2:1
5:21 call ReadFile -> func ReadFile <std::fs>:1:12
6:5 name io -> module io 1:1
6:5 call PrintLn -> builtin
6:17 name text -> local text 5:9
exit: 0
