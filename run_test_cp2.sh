#!/usr/bin/env bash
# ==============================================================================
# Script de Automatización de Pruebas - Checkpoint 2 (EntrenadOS)
# ==============================================================================

set -e

DIR_TP="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DIR_PRUEBAS="$(cd "${DIR_TP}/../entrenados-pruebas/checkpoints/checkpoint_2" 2>/dev/null && pwd || true)"

TERMINAL="xterm -hold"

# Colores para la salida
GREEN='\033[0;32m'
BLUE='\033[0;34m'
YELLOW='\033[1;33m'
RED='\033[0;31m'
NC='\033[0m' # No Color

mostrar_ayuda() {
    echo -e "${BLUE}====================================================================${NC}"
    echo -e "${GREEN}  Runner de Pruebas Checkpoint 2 - EntrenadOS${NC}"
    echo -e "${BLUE}====================================================================${NC}"
    echo -e "Uso: $0 <escenario> [archivo_asm]"
    echo ""
    echo -e "${YELLOW}Escenarios disponibles:${NC}"
    echo -e "  ${GREEN}01 [archivo.asm]${NC}   : Instrucciones aisladas (default: 01_noop.asm)"
    echo -e "                       Ejemplos: 01_noop.asm, 02_aritmetica.asm, 03_jnz_cero.asm,"
    echo -e "                                04_jnz_salto.asm, 05_loop.asm, 06_contexto_a.asm,"
    echo -e "                                07_contexto_b.asm, 08_corto.asm, 09_registros_cero.asm"
    echo -e "  ${GREEN}02 | fifo${NC}          : Escenario 02 - FIFO con 1 Core (lanzador fifo.asm)"
    echo -e "  ${GREEN}03 | rr${NC}            : Escenario 03 - Round Robin con 1 Core (lanzador rr.asm)"
    echo -e "  ${GREEN}04 | rr2${NC}           : Escenario 04 - Round Robin con 2 Cores (lanzador rr.asm)"
    echo -e "  ${GREEN}05_1 | multi1${NC}      : Escenario 05 - Multiprogramación Grado 1 (rr.asm)"
    echo -e "  ${GREEN}05_2 | multi2${NC}      : Escenario 05 - Multiprogramación Grado 2 (rr.asm)"
    echo -e "  ${RED}stop${NC}               : Detiene todos los procesos y ventanas de xterm"
    echo ""
    echo -e "Ejemplo rápido:"
    echo -e "  $0 01 01_noop.asm"
    echo -e "  $0 02"
    echo -e "  $0 stop"
    echo -e "${BLUE}====================================================================${NC}"
}

detener_procesos() {
    echo -e "${YELLOW}Deteniendo todos los módulos y ventanas de pruebas...${NC}"
    killall -q planificador core placa storage xterm || true
    echo -e "${GREEN}Procesos detenidos.${NC}"
}

if [ "$1" == "stop" ]; then
    detener_procesos
    exit 0
fi

if [ -z "$1" ] || [ "$1" == "-h" ] || [ "$1" == "--help" ]; then
    mostrar_ayuda
    exit 0
fi

if [ ! -d "$DIR_PRUEBAS" ]; then
    echo -e "${RED}Error: No se encontró el repositorio de pruebas en:${NC}"
    echo -e "  ${DIR_TP}/../entrenados-pruebas/checkpoints/checkpoint_2"
    echo -e "Asegurate de haber clonado 'entrenados-pruebas' al lado de este proyecto."
    exit 1
fi

# Compilar proyecto si faltan binarios
if [ ! -f "${DIR_TP}/storage/bin/storage" ] || [ ! -f "${DIR_TP}/placa/bin/placa" ] || \
   [ ! -f "${DIR_TP}/planificador/bin/planificador" ] || [ ! -f "${DIR_TP}/core/bin/core" ]; then
    echo -e "${YELLOW}Compilando módulos del TP...${NC}"
    make -C "${DIR_TP}" all
fi

# Limpiar procesos viejos antes de arrancar
detener_procesos
sleep 1

ESCENARIO=""
JOB_INICIAL=""
DOS_CORES=0

case "$1" in
    01)
        SCRIPT_ASM="${2:-01_noop.asm}"
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/${SCRIPT_ASM}"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    02|fifo)
        ESCENARIO="escenarios/02_fifo_un_core"
        JOB_INICIAL="scripts/launchers/fifo.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/02_fifo_un_core/datos" "${DIR_PRUEBAS}/runtime/02_fifo_un_core/storage"
        ;;
    03|rr)
        ESCENARIO="escenarios/03_rr_un_core"
        JOB_INICIAL="scripts/launchers/rr.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/03_rr_un_core/datos" "${DIR_PRUEBAS}/runtime/03_rr_un_core/storage"
        ;;
    04|rr2)
        ESCENARIO="escenarios/04_rr_dos_cores"
        JOB_INICIAL="scripts/launchers/rr.asm"
        DOS_CORES=1
        mkdir -p "${DIR_PRUEBAS}/runtime/04_rr_dos_cores/datos" "${DIR_PRUEBAS}/runtime/04_rr_dos_cores/storage"
        ;;
    05_1|multi1)
        ESCENARIO="escenarios/05_multiprogramacion/grado_1"
        JOB_INICIAL="scripts/launchers/rr.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/05_multiprogramacion/grado_1/datos" "${DIR_PRUEBAS}/runtime/05_multiprogramacion/grado_1/storage"
        ;;
    05_2|multi2)
        ESCENARIO="escenarios/05_multiprogramacion/grado_2"
        JOB_INICIAL="scripts/launchers/rr.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/05_multiprogramacion/grado_2/datos" "${DIR_PRUEBAS}/runtime/05_multiprogramacion/grado_2/storage"
        ;;
    *)
        echo -e "${RED}Escenario desconocido: $1${NC}"
        mostrar_ayuda
        exit 1
        ;;
esac

CONFIG_DIR="${DIR_PRUEBAS}/${ESCENARIO}/configs"
JOB_PATH="${DIR_PRUEBAS}/${JOB_INICIAL}"

if [ ! -f "$JOB_PATH" ]; then
    echo -e "${RED}Error: No se encontró el archivo de script:${NC} $JOB_PATH"
    exit 1
fi

echo -e "${BLUE}====================================================================${NC}"
echo -e "${GREEN}Iniciando prueba:${NC} $ESCENARIO"
echo -e "${GREEN}Job inicial:${NC} $JOB_INICIAL"
echo -e "${BLUE}====================================================================${NC}"

# Ejecutar siempre parados en la carpeta del Checkpoint 2 (requisito oficial)
cd "${DIR_PRUEBAS}"

echo -e "${YELLOW}1. Levantando Storage...${NC}"
$TERMINAL -T "STORAGE" -e bash -c "echo '=== STORAGE ==='; '${DIR_TP}/storage/bin/storage' '${CONFIG_DIR}/storage.config'" &
sleep 1.5

echo -e "${YELLOW}2. Levantando Placa (Memoria)...${NC}"
$TERMINAL -T "PLACA" -e bash -c "echo '=== PLACA ==='; '${DIR_TP}/placa/bin/placa' '${CONFIG_DIR}/placa.config'" &
sleep 1.5

echo -e "${YELLOW}3. Levantando Planificador...${NC}"
$TERMINAL -T "PLANIFICADOR" -e bash -c "echo '=== PLANIFICADOR ==='; '${DIR_TP}/planificador/bin/planificador' '${CONFIG_DIR}/planificador.config' '${JOB_PATH}'" &

# Esperar a que el Planificador abra su puerto antes de levantar el/los Cores
echo -e "${YELLOW}Esperando a que el Planificador esté listo...${NC}"
while ! (echo > /dev/tcp/127.0.0.1/8080) 2>/dev/null; do
    sleep 0.5
done
sleep 1

echo -e "${YELLOW}4. Levantando Core 1...${NC}"
$TERMINAL -T "CORE 1" -e bash -c "echo '=== CORE 1 ==='; '${DIR_TP}/core/bin/core' '${CONFIG_DIR}/core-1.config' 1" &

if [ "$DOS_CORES" -eq 1 ]; then
    sleep 1
    echo -e "${YELLOW}5. Levantando Core 2...${NC}"
    $TERMINAL -T "CORE 2" -e bash -c "echo '=== CORE 2 ==='; '${DIR_TP}/core/bin/core' '${CONFIG_DIR}/core-2.config' 2" &
fi

echo ""
echo -e "${GREEN}¡Módulos iniciados en terminales independientes!${NC}"
echo -e "Para detener la prueba ejecutá: ${YELLOW}$0 stop${NC} o ${YELLOW}make stop${NC}"
