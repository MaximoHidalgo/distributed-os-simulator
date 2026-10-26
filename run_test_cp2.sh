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
    echo -e "Uso: $0 <test_o_escenario>"
    echo ""
    echo -e "${YELLOW}Pruebas individuales (Escenario 01):${NC}"
    echo -e "  ${GREEN}noop${NC}           : 01_noop.asm (~1s, 3 instrucciones)"
    echo -e "  ${GREEN}aritmetica${NC}     : 02_aritmetica.asm (~1s, 8 instrucciones)"
    echo -e "  ${GREEN}jnz-cero${NC}       : 03_jnz_cero.asm (~1s, 5 instrucciones)"
    echo -e "  ${GREEN}jnz-salto${NC}      : 04_jnz_salto.asm (~1s, 4 instrucciones)"
    echo -e "  ${GREEN}loop${NC}           : 05_loop.asm (~1s, 19 instrucciones)"
    echo -e "  ${GREEN}contexto-a${NC}     : 06_contexto_a.asm (~35-40s, 814 instrucciones)"
    echo -e "  ${GREEN}contexto-b${NC}     : 07_contexto_b.asm (~25-30s, 614 instrucciones)"
    echo -e "  ${GREEN}corto${NC}          : 08_corto.asm (~1s, 3 instrucciones)"
    echo -e "  ${GREEN}registros-cero${NC} : 09_registros_cero.asm (~1s, 14 instrucciones)"
    echo ""
    echo -e "${YELLOW}Escenarios integrales (02 a 05):${NC}"
    echo -e "  ${GREEN}fifo${NC}           : Escenario 02 - FIFO 1 Core (lanzador fifo.asm -> A, B, corto)"
    echo -e "  ${GREEN}rr${NC}             : Escenario 03 - Round Robin 1 Core (lanzador rr.asm -> A, B, corto, reg_cero)"
    echo -e "  ${GREEN}rr2${NC}            : Escenario 04 - Round Robin 2 Cores concurrentes (rr.asm)"
    echo -e "  ${GREEN}multi1${NC}         : Escenario 05 - Multiprogramación Grado 1 (rr.asm)"
    echo -e "  ${GREEN}multi2${NC}         : Escenario 05 - Multiprogramación Grado 2 (rr.asm)"
    echo -e "  ${RED}stop${NC}           : Detiene todos los procesos y ventanas de xterm"
    echo ""
    echo -e "${YELLOW}Targets de Makefile disponibles:${NC}"
    echo -e "  make test-noop, make test-aritmetica, make test-jnz-cero, make test-jnz-salto,"
    echo -e "  make test-loop, make test-contexto-a, make test-contexto-b, make test-corto,"
    echo -e "  make test-registros-cero, make test-fifo, make test-rr, make test-rr2,"
    echo -e "  make test-multi1, make test-multi2, make stop"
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
    noop|01_noop|01_noop.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/01_noop.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    aritmetica|02_aritmetica|02_aritmetica.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/02_aritmetica.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    jnz-cero|03_jnz_cero|03_jnz_cero.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/03_jnz_cero.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    jnz-salto|04_jnz_salto|04_jnz_salto.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/04_jnz_salto.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    loop|05_loop|05_loop.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/05_loop.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    contexto-a|06_contexto_a|06_contexto_a.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/06_contexto_a.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    contexto-b|07_contexto_b|07_contexto_b.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/07_contexto_b.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    corto|08_corto|08_corto.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/08_corto.asm"
        mkdir -p "${DIR_PRUEBAS}/runtime/01_instrucciones/datos" "${DIR_PRUEBAS}/runtime/01_instrucciones/storage"
        ;;
    registros-cero|09_registros_cero|09_registros_cero.asm)
        ESCENARIO="escenarios/01_instrucciones"
        JOB_INICIAL="scripts/individuales/09_registros_cero.asm"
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
        echo -e "${RED}Escenario o test desconocido: $1${NC}"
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
