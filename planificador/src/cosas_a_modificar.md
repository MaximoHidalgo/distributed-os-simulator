# Cambios realizados

## `planificador_init.h`

| Nombre de función | Cambio |
|---|---|
| `inicializarEstructurasDeControl` | Se agregó el prototipo definido en `planificador_init.c`. |
| `crearConfig` | Se agregó el prototipo definido en `planificador_init.c`. |
| `validarConfig` | Se agregó el prototipo definido en `planificador_init.c`. |
| `crearLogger` | Se agregó el prototipo definido en `planificador_init.c`. |
| `cargarConfiguracion` | Se agregó el prototipo definido en `planificador_init.c`. |
| `cargarLogger` | Se agregó el prototipo definido en `planificador_init.c`. |
| `iniciarlizarSemaforos` | Se agregó el prototipo definido en `planificador_init.c`; se conservó el nombre tal como está escrito en el código. |
| `inicializarListas` | Se agregó el prototipo definido en `planificador_init.c`. |
| `inicializar_entorno_planificador`, `planificador_cargar_configuracion`, `validar_y_cargar_configuracion` | Se quitaron porque no tienen definiciones en `planificador_init.c`. |

## `planificador_server.h`

| Nombre de función | Cambio |
|---|---|
| `conectarAPlaca` | Se agregó el prototipo definido en `planificador_server.c`. |
| `conectarStorage` | Se agregó el prototipo definido en `planificador_server.c`. |
| `moduloSegunCodigo` | Se agregó el prototipo definido en `planificador_server.c`. |
| `operacionHandShakeComoCliente` | Se agregó el prototipo definido en `planificador_server.c`. |
| `conectarseAServidores` | Se agregó el prototipo definido en `planificador_server.c`. |
| `atender_core` | Se agregó como worker de conexiones CORE en `planificador_core.c` y se declaró en `planificador_core.h`. |
| `conectar_con_servidores` | Se quitó porque no tiene definición en `planificador_server.c`. |

## ¿Falta agregar algo?

No faltan prototipos en estos encabezados para las funciones definidas actualmente en sus respectivos `.c`.

Sí falta resolver la conexión entre inicialización y servidores: `planificador_init.c` invoca `conectarseAServidores()` sin argumentos ni punto y coma, y también invoca `conectar_con_servidores(ctx)`, que no está definida en `planificador_server.c`. Además, `crearLogger` está declarada para devolver `t_log*`, pero su definición actual no devuelve `logger`.

## ¿Está completo?

La actualización de los encabezados está completa respecto de las definiciones actuales de los `.c`. La integración del código no está completa hasta resolver los problemas indicados arriba. Los `.c` no se modificaron como parte de estos cambios de encabezados.
