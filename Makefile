.PHONY: all run stop clean fueraLogs reset debug release test test-unitarios \
        test-noop test-aritmetica test-jnz-cero test-jnz-salto test-loop \
        test-contexto-a test-contexto-b test-corto test-registros-cero \
        test-fifo test-rr test-rr2 test-multi1 test-multi2 test-cp2

# Geometría XTerm en columnas x filas; se puede ajustar al ejecutar make.
XTERM_GEOMETRY ?= 80x24
TERMINAL = xterm -hold -bg black -fg white -geometry $(XTERM_GEOMETRY) -e bash -c


# Regla para compilar todos los módulos a la vez
all:
	@echo "Compilando todos los módulos..."
	$(MAKE) -C utils
	$(MAKE) -C planificador
	$(MAKE) -C core
	$(MAKE) -C placa
	$(MAKE) -C storage
# Regla para levantar todo en terminales separadas
run:
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd storage && ./bin/storage ./configs/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd placa && ./bin/placa ./configs/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd planificador && ./bin/planificador ./configs/planificador.config ../utils/pathCodigo/probar.prc" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 1" & sleep 2
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 2" & sleep 2
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 3" & sleep 2
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 4" &
	@echo "¡Se abrieron las terminales independientes!"

# Regla para detener todos los procesos fácilmente
stop:
	@echo "Deteniendo todos los módulos del TP..."
	-killall planificador core placa storage
	-killall xterm

# Regla para limpiar binarios y objetos
clean:
	@echo "Limpiando archivos compilados de todos los módulos..."
	$(MAKE) -C utils clean
	$(MAKE) -C planificador clean
	$(MAKE) -C core clean
	$(MAKE) -C placa clean
	$(MAKE) -C storage clean
	@echo "¡Limpieza completa!"

# Regla explícita para compilar en modo DEBUG (para probar con Valgrind)
debug:
	@echo "Compilando todos los módulos en modo DEBUG..."
	$(MAKE) -C utils debug
	$(MAKE) -C planificador debug
	$(MAKE) -C core debug
	$(MAKE) -C placa debug
	$(MAKE) -C storage debug
# Regla explícita para compilar en modo RELEASE (para la entrega final)
release:
	@echo "Compilando todos los módulos en modo RELEASE..."
	$(MAKE) -C utils release
	$(MAKE) -C planificador release
	$(MAKE) -C core release
	$(MAKE) -C placa release
	$(MAKE) -C storage release
# Regla para limpiar SOLO los archivos de log de todo el proyecto
fueraLogs:
	@echo "Limpiando solo los archivos de log..."
	-rm -f *.log */*.log
	@echo "¡Logs eliminados!"

# Regla para reiniciar el entorno: limpia compilados, elimina logs y recompila todo en orden
reset:
	$(MAKE) clean
	$(MAKE) fueraLogs
	$(MAKE) all
# Regla para ejecutar todo de una
full: 
	$(MAKE) stop
	$(MAKE) clean
	$(MAKE) fueraLogs
	$(MAKE) all
	$(MAKE) run
# Regla para probar todos los modulos con CSpec
test: test-unitarios

test-unitarios:
	@echo "=================================================="
	@echo "🧪 Ejecutando Suite de Tests Unitarios (CSpec)   "
	@echo "=================================================="
	$(MAKE) -C utils test
	$(MAKE) -C core test
	$(MAKE) -C placa test
	$(MAKE) -C planificador test
	$(MAKE) -C storage test
	@echo "=================================================="
	@echo "🎉 ¡Todos los tests unitarios pasaron con éxito! "
	@echo "=================================================="

# Reglas para ejecutar la suite oficial de pruebas del Checkpoint 2
# Pruebas individuales (Escenario 01)
test-noop:
	./run_test_cp2.sh noop

test-aritmetica:
	./run_test_cp2.sh aritmetica

test-jnz-cero:
	./run_test_cp2.sh jnz-cero

test-jnz-salto:
	./run_test_cp2.sh jnz-salto

test-loop:
	./run_test_cp2.sh loop

test-contexto-a:
	./run_test_cp2.sh contexto-a

test-contexto-b:
	./run_test_cp2.sh contexto-b

test-corto:
	./run_test_cp2.sh corto

test-registros-cero:
	./run_test_cp2.sh registros-cero

# Escenarios integrales (02 a 05)
test-fifo:
	./run_test_cp2.sh fifo

test-rr:
	./run_test_cp2.sh rr

test-rr2:
	./run_test_cp2.sh rr2

test-multi1:
	./run_test_cp2.sh multi1

test-multi2:
	./run_test_cp2.sh multi2

test-cp2:
	./run_test_cp2.sh 01 $(if $(SCRIPT),$(SCRIPT),01_noop.asm)
