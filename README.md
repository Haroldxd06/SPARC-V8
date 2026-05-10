# Simulador de instrucciones SPARC V8 en C++

Este proyecto contiene un simulador educativo de instrucciones SPARC V8. Esta primera version no pretende reemplazar un emulador completo de arquitectura, pero si deja una base clara para probar programas pequenos, ver registros, memoria, `pc/npc` y banderas de condicion.

## Estructura del proyecto

- `include/sparc/Instruction.hpp`: tipos compartidos del simulador, como instrucciones, operandos, registros, direcciones y banderas.
- `include/sparc/Parser.hpp`: interfaz del parser que convierte texto ensamblador en instrucciones internas.
- `include/sparc/Simulator.hpp`: interfaz del motor de simulacion, estado de CPU, memoria y ejecucion paso a paso.
- `src/Parser.cpp`: lectura de etiquetas, registros, inmediatos, direcciones e instrucciones.
- `src/Simulator.cpp`: ejecucion real de cada instruccion, actualizacion de registros, memoria, `pc/npc` y banderas.
- `src/main_cli.cpp`: interfaz de consola para cargar programas, ejecutar, inspeccionar registros y modificar valores.
- `src/main_gui_win32.cpp`: interfaz grafica nativa de Windows para escribir programas, valores iniciales y ejecutar/avanzar.
- `examples/suma.s`: programa de ejemplo.

## Instrucciones soportadas

La base soporta un subconjunto util de SPARC V8:

- Aritmetica/logica: `add`, `addcc`, `sub`, `subcc`, `and`, `andcc`, `or`, `orcc`, `xor`, `xorcc`, `cmp`.
- Desplazamientos: `sll`, `srl`, `sra`.
- Constantes: `sethi`, `mov` como pseudo-instruccion comoda.
- Memoria: `ld`, `st` con direcciones como `[%g1 + 4]`.
- Control: `ba`, `bn`, `be`, `bne`, `bg`, `bge`, `bl`, `ble`, `call`, `jmpl`, `nop`, `halt`.

Los registros se escriben como `%g0` a `%g7`, `%o0` a `%o7`, `%l0` a `%l7`, `%i0` a `%i7` o como `%r0` a `%r31`. El registro `%g0` siempre vale cero, como en SPARC.

## Compilacion

Con CMake:

```powershell
cmake -S . -B build
cmake --build build
```

En Windows se crean dos ejecutables:

- `sparc_cli.exe`: consola.
- `sparc_gui.exe`: interfaz grafica.

## Uso por consola

Ejecutar un archivo completo:

```powershell
.\build\Debug\sparc_cli.exe --run examples\suma.s
```

Modo interactivo:

```powershell
.\build\Debug\sparc_cli.exe
```

Comandos utiles del modo interactivo:

- `program`: permite escribir un programa hasta una linea `.end`.
- `load ruta`: carga un archivo `.s`.
- `run`: ejecuta hasta `halt` o fin de programa.
- `step`: ejecuta una instruccion.
- `regs`: muestra registros y banderas.
- `set %g1 10`: cambia un registro.
- `poke 0 123`: escribe una palabra de 32 bits en memoria.
- `mem 0 8`: muestra 8 palabras desde la direccion 0.
- `reset`: reinicia CPU y memoria.
- `quit`: salir.

## Uso de la GUI

La GUI tiene tres zonas:

- Editor de programa: escribe instrucciones SPARC V8.
- Valores iniciales: asigna registros o memoria antes de ejecutar, por ejemplo:

```text
%g1 = 5
%g2 = 7
mem[0] = 99
```

- Panel de salida/registros: muestra trazas de ejecucion, registros, banderas y memoria.

## Ejemplo de programa

```sparc
! Suma dos valores y guarda el resultado en memoria.
mov 5, %g1
mov 7, %g2
addcc %g1, %g2, %g3
st %g3, [%g0 + 0]
halt
```

## Como ampliar el simulador

1. Agrega el opcode en `Instruction.hpp`.
2. Mapea el texto del mnemonic en `Parser.cpp`.
3. Agrega validacion de operandos si la instruccion lo necesita.
4. Implementa la ejecucion en `Simulator.cpp`.
5. Agrega un ejemplo pequeno en `examples/`.

La organizacion separa parser, estado y ejecucion para que sea sencillo extender el ISA sin tocar la interfaz grafica.
