! Programa de ejemplo para el simulador SPARC V8.
! Suma 5 + 7, guarda el resultado en %g3 y tambien en memoria[0].

inicio:
    mov 5, %g1
    mov 7, %g2
    addcc %g1, %g2, %g3
    st %g3, [%g0 + 0]
    halt
