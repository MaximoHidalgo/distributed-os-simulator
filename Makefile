.PHONY: all run stop clean fueraLogs debug release test

# Variable con el comando para abrir una nueva terminal.
# Usamos xterm con -hold para que la ventana NO se cierre si el módulo crashea.
TERMINAL = xterm -hold -e bash -c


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
	$(TERMINAL) "cd storage && ./bin/storage ./configs/storage.config" &
	sleep 2
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd placa && ./bin/placa ./configs/placa.config" &
	sleep 2
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd planificador && ./bin/planificador ./configs/planificador.config" &
	sleep 10
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 1" &
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 2" &
	$(TERMINAL) "cd core && ./bin/core ./configs/core.config 3" &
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

# Regla para probar todos los modulos
test:
	@echo "Corriendo tests de todos los modulos..."
	$(MAKE) -C utils test
	$(MAKE) -C planificador test
	$(MAKE) -C core test
	$(MAKE) -C placa test
	$(MAKE) -C storage test

# Reglas para ejecutar la suite oficial de pruebas del Checkpoint 2
test-cp2:
	./run_test_cp2.sh 01 $(if $(SCRIPT),$(SCRIPT),01_noop.asm)

test-fifo:
	./run_test_cp2.sh 02

test-rr:
	./run_test_cp2.sh 03

test-rr2:
	./run_test_cp2.sh 04
