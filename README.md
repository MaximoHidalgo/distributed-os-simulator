# tp-scaffold

Esta es una plantilla de proyecto diseñada para generar un TP de Sistemas
Operativos de la UTN FRBA.

## Dependencias

Para poder compilar y ejecutar el proyecto, es necesario tener instalada la
biblioteca [so-commons-library] de la cátedra:

```bash
git clone https://github.com/sisoputnfrba/so-commons-library
cd so-commons-library
make debug
make install
```

## Compilación y ejecución

Cada módulo del proyecto se compila de forma independiente a través de un
archivo `makefile`. Para compilar un módulo, es necesario ejecutar el comando
`make` desde la carpeta correspondiente.

El ejecutable resultante de la compilación se guardará en la carpeta `bin` del
módulo. Ejemplo:

```sh
cd core
make
./bin/core
```

## Tests Unitarios (CSpec)

El proyecto cuenta con una suite completa de **88 tests unitarios** construida con la librería [CSpec](https://docs.utnso.com.ar/guias/herramientas/cspec).

Para compilar y correr toda la suite de tests en todos los módulos:
```bash
make test-unitarios
```

Para correr los tests de un módulo específico:
```bash
make -C <modulo> test   # Ejemplo: make -C core test
```

Para más detalles sobre la arquitectura de tests, reglas de generación y patrones de mocking, consultar:
- [Documentación de la Suite de Tests (CSpec)](./_documentacion/DOCUMENTACION_TESTS.md)
- [Documentación Técnica y Conceptual](./_documentacion/DOCUMENTACION_TECNICA.md)
- **Documentación Detallada por Módulo**:
  - [Módulo Utils](./_documentacion/modulos/UTILS.md)
  - [Módulo Core (CPU)](./_documentacion/modulos/CORE.md)
  - [Módulo Placa (Memoria)](./_documentacion/modulos/PLACA.md)
  - [Módulo Planificador (Kernel)](./_documentacion/modulos/PLANIFICADOR.md)
  - [Módulo Storage (Filesystem & Journal)](./_documentacion/modulos/STORAGE.md)

## Importar desde Visual Studio Code

Para importar el workspace, debemos abrir el archivo `tp.code-workspace` desde
la interfaz o ejecutando el siguiente comando desde la carpeta raíz del
repositorio:

```bash
code tp.code-workspace
```

## Checkpoint

Para cada checkpoint de control obligatorio, se debe crear un tag en el
repositorio con el siguiente formato:

```
checkpoint-{número}
```

Donde `{número}` es el número del checkpoint, ejemplo: `checkpoint-1`.

Para crear un tag y subirlo al repositorio, podemos utilizar los siguientes
comandos:

```bash
git tag -a checkpoint-{número} -m "Checkpoint {número}"
git push origin checkpoint-{número}
```

> [!WARNING]
> Asegúrense de que el código compila y cumple con los requisitos del checkpoint
> antes de subir el tag.

## Entrega

Para desplegar el proyecto en una máquina Ubuntu Server, podemos utilizar el
script [so-deploy] de la cátedra:

```bash
git clone https://github.com/sisoputnfrba/so-deploy.git
cd so-deploy
./deploy.sh -r=release -p=utils -p=planificador -p=core -p=placa -p=storage "tp-{año}-{cuatri}-{grupo}"
```

El mismo se encargará de instalar las Commons, clonar el repositorio del grupo
y compilar el proyecto en la máquina remota.

> [!NOTE]
> Ante cualquier duda, pueden consultar la documentación en el repositorio de
> [so-deploy], o utilizar el comando `./deploy.sh --help`.

## Guías útiles

- [Configuración de Entornos (Local vs VM)](./_documentacion/CONFIGURACIONES.md)
- [Cómo interpretar errores de compilación](https://docs.utnso.com.ar/primeros-pasos/primer-proyecto-c#errores-de-compilacion)
- [Cómo utilizar el debugger](https://docs.utnso.com.ar/guias/herramientas/debugger)
- [Cómo configuramos Visual Studio Code](https://docs.utnso.com.ar/guias/herramientas/code)
- **[Guía de despliegue de TP](https://docs.utnso.com.ar/guías/herramientas/deploy)**

[so-commons-library]: https://github.com/sisoputnfrba/so-commons-library
[so-deploy]: https://github.com/sisoputnfrba/so-deploy
