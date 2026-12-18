.PHONY: all run stop clean fueraLogs limpiar-prueba reset debug release test test-unitarios \
        test-noop test-aritmetica test-jnz-cero test-jnz-salto test-loop \
        test-contexto-a test-contexto-b test-corto test-registros-cero \
        test-fifo test-rr test-rr2 test-multi1 test-multi2 test-cp2

# Geometría XTerm en columnas x filas; se puede ajustar al ejecutar make.
XTERM_GEOMETRY ?= 80x13
TERMINAL ?= xterm -hold -bg black -fg white -geometry $(XTERM_GEOMETRY) -fa "Noto Sans Mono" -fs 9 -e bash -c
FINAL_TEST_ROOT := $(CURDIR)/pruebasARealizar/entrenados-pruebas-main/entregas_finales

define PREPARE_FINAL_RUNTIME
	@echo "Preparando runtime y logs limpios para $(1)..."
	rm -rf "$(FINAL_TEST_ROOT)/runtime/$(1)"
	mkdir -p "$(FINAL_TEST_ROOT)/runtime/$(1)/storage"
	rm -f "$(FINAL_TEST_ROOT)"/*.log
endef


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
	sleep 1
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
	-rm -f *.log */*.log "$(FINAL_TEST_ROOT)"/*.log
	@echo "¡Logs eliminados!"

# Regla para limpiar logs y datos temporales entre pruebas (sin borrar binarios ni configs)
limpiar-prueba:
	@echo "Limpiando logs y datos temporales de pruebas (sin tocar binarios ni configs)..."
	-rm -f *.log */*.log "$(FINAL_TEST_ROOT)"/*.log
	-rm -rf storage/data/* placa/data/* planificador/data/* "$(FINAL_TEST_ROOT)/runtime"/*
	@echo "¡Entorno limpio para la próxima prueba!"

# Regla para reiniciar el entorno: limpia compilados, elimina logs y recompila todo en orden
reset:
	$(MAKE) clean
	$(MAKE) fueraLogs
	$(MAKE) all
	@clear
# Regla para ejecutar todo de una
full: 
	$(MAKE) stop
	$(MAKE) clean
	$(MAKE) fueraLogs
	$(MAKE) all
	$(MAKE) run
# Regla para levantar las pruebas finales:
#===========================================================================
#	PRUEBA 01_PLANIFICACION

.PHONY: check_final_ports check_01_planificacion_ports prepare_01_planificacion_fifo \
        run_01_plani_fifo run_01_plani_hrrn run_01_plani_rr \
        run_02_memoria_lru run_02_memoria_clockm run_03_servicios \
        run_04_storage_checkpoints run_04_storage_fs_lleno \
        run_05_journal_a run_05_journal_b \
        run_05_journal_verificar_a run_05_journal_verificar_b \
        run_06_estabilidad run_06_estabilidad_core3 run_06_estabilidad_core4

check_final_ports check_01_planificacion_ports:
	@for port in 8080 8081 8082; do \
		if ss -H -ltn "sport = :$$port" 2>/dev/null | grep -q LISTEN; then \
			echo "Error: el puerto $$port sigue ocupado."; \
			exit 1; \
		fi; \
	done
	@echo "Puertos 8080, 8081 y 8082 libres."

prepare_01_planificacion_fifo:
	$(call PREPARE_FINAL_RUNTIME,01_planificacion_fifo)

run_01_plani_fifo: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,01_planificacion_fifo)
	@echo "1. Levantando Storage..."
	sleep 2
#															STORAGE
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/FIFO/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
#															PLACA
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/FIFO/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
#															PLANIFICADOR
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/FIFO/planificador.config PLANIFICACION.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
#															CORE
# Esta prueba no incluye una configuración de Core propia; usa la predeterminada.
# Ver escenarios/01_planificacion/README.md: se ejecuta con un solo Core.
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_01_plani_hrrn: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,01_planificacion_hrrn)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/HRRN/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/HRRN/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/HRRN/planificador.config PLANIFICACION.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_01_plani_rr: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,01_planificacion_rr)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/RR/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/RR/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/RR/planificador.config PLANIFICACION.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/01_planificacion/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

#	PRUEBA 02_MEMORIA
run_02_memoria_lru: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,02_memoria_lru)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/LRU/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/LRU/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/LRU/planificador.config MEMORIA.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core 1..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/core-1.config 1" & sleep 2
	@echo "5. Levantando Core 2..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/core-2.config 2" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_02_memoria_clockm: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,02_memoria_clockm)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/CLOCK-M/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/CLOCK-M/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/CLOCK-M/planificador.config MEMORIA.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core 1..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/core-1.config 1" & sleep 2
	@echo "5. Levantando Core 2..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/02_memoria/configs/core-2.config 2" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

#	PRUEBA 03_SERVICIOS
run_03_servicios: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,03_servicios)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/03_servicios/configs/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/03_servicios/configs/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/03_servicios/configs/planificador.config SERVICIOS.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core 1..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/03_servicios/configs/core-1.config 1" & sleep 2
	@echo "5. Levantando Core 2..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/03_servicios/configs/core-2.config 2" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

#	PRUEBA 04_STORAGE
run_04_storage_checkpoints: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,04_storage_checkpoints)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/checkpoints/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/checkpoints/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/checkpoints/planificador.config ST_ENTRENAR.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_04_storage_fs_lleno: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,04_storage_fs_lleno)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/fs_lleno/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/fs_lleno/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/fs_lleno/planificador.config FS_A.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/04_storage/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

#	PRUEBA 05_JOURNAL
run_05_journal_a: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,05_journal_a)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/A/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/A/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/A/planificador.config JOURNAL.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_05_journal_b: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,05_journal_b)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/B/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/B/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/B/planificador.config JOURNAL.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/core-1.config 1" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

run_05_journal_verificar_a:
	@echo "El Storage debe estar recuperado y listo para la verificación A."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/A/placa.config" & sleep 2
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/A/planificador.config JOURNAL_VERIFICAR_A.asm" & sleep 2
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/core-1.config 1" &

run_05_journal_verificar_b:
	@echo "El Storage debe estar recuperado y listo para la verificación B."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/B/placa.config" & sleep 2
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/B/planificador.config JOURNAL_VERIFICAR_B.asm" & sleep 2
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/05_journal/configs/core-1.config 1" &

#	PRUEBA 06_ESTABILIDAD GENERAL
run_06_estabilidad: all stop check_final_ports
	$(call PREPARE_FINAL_RUNTIME,06_estabilidad)
	@echo "1. Levantando Storage..."
	sleep 2
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/storage/bin/storage $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/storage.config" & sleep 2
	@echo "Esperando a que Storage esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8082" | grep -q LISTEN; do sleep 0.5; done'
	@echo "2. Levantando Placa..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/placa/bin/placa $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/placa.config" & sleep 2
	@echo "Esperando a que Placa esté lista..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8081" | grep -q LISTEN; do sleep 0.5; done'
	@echo "3. Levantando Planificador..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/planificador/bin/planificador $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/planificador.config ESTABILIDAD.asm" & sleep 2
	@echo "Esperando a que el Planificador esté listo..."
	@timeout 60s sh -c 'until ss -H -ltn "sport = :8080" | grep -q LISTEN; do sleep 0.5; done'
	@echo "4. Levantando Core 1..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/core-1.config 1" & sleep 2
	@echo "5. Levantando Core 2..."
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/core-2.config 2" & sleep 2
	@echo "¡Se abrieron las terminales independientes!"

# Correr durante la prueba cuando corresponda conectar los cores 3 y 4.
run_06_estabilidad_core3:
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/core-3.config 3" &

run_06_estabilidad_core4:
	$(TERMINAL) "cd $(FINAL_TEST_ROOT) && $(CURDIR)/core/bin/core $(FINAL_TEST_ROOT)/escenarios/06_estabilidad/configs/core-4.config 4" &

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
