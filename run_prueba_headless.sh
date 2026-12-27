#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="/tp"
FINAL_TEST_ROOT="$ROOT_DIR/pruebasARealizar/entrenados-pruebas-main/entregas_finales"
MODULE_START_DELAY="${MODULE_START_DELAY:-2}"

human_pause() {
    local msg="$1"
    if [ "$MODULE_START_DELAY" != "0" ]; then
        echo "[Pausa humana ${MODULE_START_DELAY}s] $msg"
        sleep "$MODULE_START_DELAY"
    fi
}

wait_port() {
    local port="$1"
    local name="$2"
    for _ in $(seq 1 180); do
        if ss -H -ltn "sport = :$port" 2>/dev/null | grep -q LISTEN; then
            echo "[$name] escuchando en puerto $port"
            return 0
        fi
        sleep 0.25
    done
    echo "ERROR: $name no levantó en el puerto $port"
    return 1
}

cleanup() {
    killall -q core planificador placa storage 2>/dev/null || true
}
trap cleanup EXIT

run_scenario() {
    local name="$1"
    local runtime_sub="$2"
    local cfg_dir="$3"
    local script_asm="$4"
    local num_cores="$5"
    local timeout_sec="${6:-45}"
    local expected_exits="${7:-4}"
    local stdin_data="${8:-}"

    local runtime_dir="$FINAL_TEST_ROOT/runtime/$runtime_sub"
    local log_dir="$runtime_dir/logs_headless"
    rm -rf "$runtime_dir"
    mkdir -p "$runtime_dir/storage" "$log_dir"

    echo "============================================================"
    echo " Escenario: $name | Script: $script_asm | Cores: $num_cores"
    echo "============================================================"

    cd "$FINAL_TEST_ROOT"

    "$ROOT_DIR/storage/bin/storage" "$cfg_dir/storage.config" >"$log_dir/storage.out" 2>&1 &
    local pid_storage=$!
    wait_port 8082 "STORAGE"
    human_pause "Iniciando PLACA..."

    "$ROOT_DIR/placa/bin/placa" "$cfg_dir/placa.config" >"$log_dir/placa.out" 2>&1 &
    local pid_placa=$!
    wait_port 8081 "PLACA"
    human_pause "Iniciando PLANIFICADOR..."

    if [ -n "$stdin_data" ]; then
        (printf "%b" "$stdin_data"; sleep "$timeout_sec") | "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "$script_asm" >"$log_dir/planificador.out" 2>&1 &
    else
        "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "$script_asm" >"$log_dir/planificador.out" 2>&1 &
    fi
    local pid_plani=$!
    wait_port 8080 "PLANIFICADOR"
    human_pause "Iniciando CORES..."

    local core_cfg_base
    core_cfg_base="$(dirname "$cfg_dir")"
    if [ ! -f "$core_cfg_base/core-1.config" ]; then
        core_cfg_base="$cfg_dir"
    fi

    for i in $(seq 1 "$num_cores"); do
        local ccfg="$core_cfg_base/core-$i.config"
        if [ ! -f "$ccfg" ]; then
            ccfg="$ROOT_DIR/core/configs/core.config"
        fi
        "$ROOT_DIR/core/bin/core" "$ccfg" "$i" >"$log_dir/core_$i.out" 2>&1 &
        if [ "$i" -lt "$num_cores" ]; then
            human_pause "Iniciando CORE $((i + 1))..."
        fi
    done

    echo "Ejecutando (esperando $expected_exits Jobs finalizados o timeout ${timeout_sec}s)..."
    local elapsed=0
    while [ "$elapsed" -lt "$timeout_sec" ]; do
        if ! kill -0 "$pid_placa" 2>/dev/null; then
            echo "ERROR: PLACA murió inesperadamente!"
            break
        fi
        if ! kill -0 "$pid_plani" 2>/dev/null; then
            echo "ERROR: PLANIFICADOR murió inesperadamente!"
            break
        fi
        local finished
        finished=$(grep -c "finalizó su ejecución" "$log_dir/planificador.out" 2>/dev/null || true)
        if [ "$finished" -ge "$expected_exits" ]; then
            echo "Completado: $finished/$expected_exits Jobs finalizados en ${elapsed}s."
            sleep 1
            break
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done

    cleanup

    echo ""
    echo "================ LOG PLANIFICADOR ================"
    cat "$log_dir/planificador.out"
    echo ""
    echo "================ LOG PLACA (resumen/errores) ================"
    grep -E "ERROR|WARNING|Job Creado|Asignación|Liberación|Reemplazo|Subida a Memoria|Bajada al Offload|desconectado|Instrucciones cargadas" "$log_dir/placa.out" | head -n 45 || tail -n 30 "$log_dir/placa.out"
    echo ""
    echo "================ LOG STORAGE ================"
    cat "$log_dir/storage.out"
    echo ""
    echo "================ LOG CORE 1 (últimas 25 líneas) ================"
    tail -n 25 "$log_dir/core_1.out"
    if [ -f "$runtime_dir/reportes.log" ]; then
        echo ""
        echo "================ REPORTES.LOG ================"
        cat "$runtime_dir/reportes.log"
    fi
    echo ""
    echo "Logs completos guardados en: $log_dir"
}

run_journal_test() {
    local mode="$1"
    local sub="$2"
    local trigger="$3"
    local verif_asm="$4"

    local runtime_dir="$FINAL_TEST_ROOT/runtime/$sub"
    local log_dir="$runtime_dir/logs_headless"
    local cfg="$FINAL_TEST_ROOT/escenarios/05_journal/configs/$mode"

    rm -rf "$runtime_dir"
    mkdir -p "$runtime_dir/storage" "$log_dir"

    echo "============================================================"
    echo " Escenario: 05_journal Corte $mode | Trigger: $trigger"
    echo "============================================================"

    cd "$FINAL_TEST_ROOT"

    "$ROOT_DIR/storage/bin/storage" "$cfg/storage.config" >"$log_dir/st1.out" 2>&1 &
    local pid_st=$!
    wait_port 8082 "STORAGE-1"
    "$ROOT_DIR/placa/bin/placa" "$cfg/placa.config" >"$log_dir/pl1.out" 2>&1 &
    wait_port 8081 "PLACA-1"
    "$ROOT_DIR/planificador/bin/planificador" "$cfg/planificador.config" JOURNAL.asm >"$log_dir/pn1.out" 2>&1 &
    wait_port 8080 "PLANIFICADOR-1"
    "$ROOT_DIR/core/bin/core" "$FINAL_TEST_ROOT/escenarios/05_journal/configs/core-1.config" 1 >"$log_dir/co1.out" 2>&1 &

    local triggered=0
    for _ in $(seq 1 200); do
        if grep -q "$trigger" "$log_dir/st1.out" 2>/dev/null; then
            echo "[Corte $mode] Trigger detectado -> kill -9 Storage ($pid_st)"
            kill -9 "$pid_st" 2>/dev/null || true
            triggered=1
            break
        fi
        sleep 0.25
    done
    if [ "$triggered" -eq 0 ]; then
        echo "ERROR: No se detectó el trigger '$trigger' en Storage!"
        cat "$log_dir/st1.out"
        return 1
    fi
    sleep 1
    cleanup
    sleep 1

    echo "[Corte $mode] Reiniciando Storage (Crash Recovery) y verificando con $verif_asm..."
    "$ROOT_DIR/storage/bin/storage" "$cfg/storage.config" >"$log_dir/st2.out" 2>&1 &
    wait_port 8082 "STORAGE-2"
    "$ROOT_DIR/placa/bin/placa" "$cfg/placa.config" >"$log_dir/pl2.out" 2>&1 &
    wait_port 8081 "PLACA-2"
    "$ROOT_DIR/planificador/bin/planificador" "$cfg/planificador.config" "$verif_asm" >"$log_dir/pn2.out" 2>&1 &
    wait_port 8080 "PLANIFICADOR-2"
    "$ROOT_DIR/core/bin/core" "$FINAL_TEST_ROOT/escenarios/05_journal/configs/core-1.config" 1 >"$log_dir/co2.out" 2>&1 &

    for _ in $(seq 1 120); do
        if grep -q "finalizó su ejecución" "$log_dir/pn2.out" 2>/dev/null; then
            sleep 0.5
            break
        fi
        sleep 0.5
    done
    cleanup

    echo "================ [Corte $mode] STORAGE RECOVERY ================"
    cat "$log_dir/st2.out"
    echo "================ [Corte $mode] DOUBLE RESTART + LS/CAT ================"
    (sleep 2; printf "LS\nCAT modelo 16\n"; sleep 1) | "$ROOT_DIR/storage/bin/storage" "$cfg/storage.config" >"$log_dir/st3.out" 2>&1 &
    local pid_st3=$!
    sleep 4
    kill "$pid_st3" 2>/dev/null || true
    wait "$pid_st3" 2>/dev/null || true
    cat "$log_dir/st3.out"
    echo "================ [Corte $mode] REPORTES.LOG ================"
    if [ -f "$runtime_dir/reportes.log" ]; then
        cat "$runtime_dir/reportes.log"
    else
        echo "(sin reportes.log)"
    fi
}

run_valgrind_scenario() {
    local name="$1"
    local runtime_sub="$2"
    local cfg_dir="$3"
    local script_asm="$4"
    local num_cores="$5"
    local timeout_sec="$6"
    local expected_exits="$7"
    local stdin_data="${8:-}"

    local runtime_dir="$FINAL_TEST_ROOT/runtime/vg_$runtime_sub"
    local log_dir="$runtime_dir/logs_vg"
    rm -rf "$runtime_dir"
    mkdir -p "$runtime_dir/storage" "$log_dir"

    local cfg_rt="$FINAL_TEST_ROOT/runtime/$runtime_sub"
    rm -rf "$cfg_rt"
    mkdir -p "$cfg_rt/storage"

    echo "============================================================"
    echo " VALGRIND 4-MODULOS: $name"
    echo "============================================================"

    cd "$FINAL_TEST_ROOT"

    local vg_opts="--leak-check=full --show-leak-kinds=definite,indirect"

    valgrind $vg_opts --log-file="$log_dir/vg_storage.log" "$ROOT_DIR/storage/bin/storage" "$cfg_dir/storage.config" < /dev/null >"$log_dir/storage.out" 2>&1 &
    local pid_st=$!
    wait_port 8082 "STORAGE(VG)"

    valgrind $vg_opts --log-file="$log_dir/vg_placa.log" "$ROOT_DIR/placa/bin/placa" "$cfg_dir/placa.config" < /dev/null >"$log_dir/placa.out" 2>&1 &
    local pid_pl=$!
    wait_port 8081 "PLACA(VG)"

    if [ -n "$stdin_data" ]; then
        printf "%b" "$stdin_data" > "$log_dir/plani_stdin.txt"
        valgrind $vg_opts --log-file="$log_dir/vg_plani.log" "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "$script_asm" < "$log_dir/plani_stdin.txt" >"$log_dir/plani.out" 2>&1 &
    else
        valgrind $vg_opts --log-file="$log_dir/vg_plani.log" "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "$script_asm" < /dev/null >"$log_dir/plani.out" 2>&1 &
    fi
    local pid_pn=$!
    wait_port 8080 "PLANIFICADOR(VG)"

    local core_cfg_base
    core_cfg_base="$(dirname "$cfg_dir")"
    if [ ! -f "$core_cfg_base/core-1.config" ]; then
        core_cfg_base="$cfg_dir"
    fi

    local pids_core=()
    for i in $(seq 1 "$num_cores"); do
        local ccfg="$core_cfg_base/core-$i.config"
        if [ ! -f "$ccfg" ]; then
            ccfg="$ROOT_DIR/core/configs/core.config"
        fi
        valgrind $vg_opts --log-file="$log_dir/vg_core_$i.log" "$ROOT_DIR/core/bin/core" "$ccfg" "$i" < /dev/null >"$log_dir/core_$i.out" 2>&1 &
        pids_core+=($!)
        sleep 0.4
    done

    local elapsed=0
    while [ "$elapsed" -lt "$timeout_sec" ]; do
        local finished
        finished=$(grep -c "finalizó su ejecución" "$log_dir/plani.out" 2>/dev/null || true)
        if [ "$finished" -ge "$expected_exits" ]; then
            echo "Completado: $finished/$expected_exits Jobs en ${elapsed}s."
            sleep 1
            break
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done

    kill -TERM "$pid_pn" 2>/dev/null || true
    for cp in "${pids_core[@]}"; do
        wait "$cp" 2>/dev/null || true
    done
    wait "$pid_pn" 2>/dev/null || true
    kill -TERM "$pid_pl" 2>/dev/null || true
    wait "$pid_pl" 2>/dev/null || true
    kill -TERM "$pid_st" 2>/dev/null || true
    wait "$pid_st" 2>/dev/null || true

    for f in "$log_dir"/vg_*.log; do
        echo "--- $(basename "$f") ---"
        grep -E "(definitely lost|indirectly lost|possibly lost|still reachable|Invalid |Conditional jump|Syscall param|ERROR SUMMARY)" "$f" || true
    done
}

CMD="${1:-help}"
case "$CMD" in
    build)
        cd "$ROOT_DIR"
        make clean && make all
        ;;
    test)
        cd "$ROOT_DIR"
        make test-unitarios
        ;;
    plani_fifo)
        run_scenario "01_planificacion (FIFO)" "01_planificacion_fifo" "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/FIFO" "PLANIFICACION.asm" 1 180 4
        ;;
    plani_rr)
        run_scenario "01_planificacion (RR)" "01_planificacion_rr" "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/RR" "PLANIFICACION.asm" 1 180 4
        ;;
    plani_hrrn)
        run_scenario "01_planificacion (HRRN)" "01_planificacion_hrrn" "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/HRRN" "PLANIFICACION.asm" 1 180 4
        ;;
    memoria_lru)
        run_scenario "02_memoria (LRU)" "02_memoria_lru" "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU" "MEMORIA.asm" 2 300 3
        ;;
    memoria_clockm)
        run_scenario "02_memoria (CLOCK-M)" "02_memoria_clockm" "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/CLOCK-M" "MEMORIA.asm" 2 300 3
        ;;
    servicios)
        run_scenario "03_servicios" "03_servicios" "$FINAL_TEST_ROOT/escenarios/03_servicios/configs" "SERVICIOS.asm" 2 150 4 "PERRO001\nGATO0002\nLORO0003\n"
        ;;
    storage_checkpoints)
        run_scenario "04_storage (Checkpoints)" "04_storage_checkpoints" "$FINAL_TEST_ROOT/escenarios/04_storage/configs/checkpoints" "ST_ENTRENAR.asm" 1 260 3
        echo "================ 04_storage (Checkpoints) REINICIO STORAGE + LS ================"
        cd "$FINAL_TEST_ROOT"
        (sleep 1; printf "LS\n"; sleep 1) | "$ROOT_DIR/storage/bin/storage" "$FINAL_TEST_ROOT/escenarios/04_storage/configs/checkpoints/storage.config" > /tmp/st_chk_ls.out 2>&1 &
        pid_chk=$!
        sleep 3
        kill "$pid_chk" 2>/dev/null || true
        wait "$pid_chk" 2>/dev/null || true
        cat /tmp/st_chk_ls.out
        ;;
    storage_fs_lleno)
        run_scenario "04_storage (FS Lleno)" "04_storage_fs_lleno" "$FINAL_TEST_ROOT/escenarios/04_storage/configs/fs_lleno" "FS_A.asm" 1 120 3
        ;;
    journal_a)
        run_journal_test "A" "05_journal_a" "Asiento: 2 - Modificacion" "JOURNAL_VERIFICAR_A.asm"
        ;;
    journal_b)
        run_journal_test "B" "05_journal_b" "asiento: 2: - COMMIT" "JOURNAL_VERIFICAR_B.asm"
        ;;
    estabilidad)
        runtime_dir="$FINAL_TEST_ROOT/runtime/06_estabilidad"
        log_dir="$runtime_dir/logs_headless"
        cfg_dir="$FINAL_TEST_ROOT/escenarios/06_estabilidad/configs"
        rm -rf "$runtime_dir"
        mkdir -p "$runtime_dir/storage" "$log_dir"
        cd "$FINAL_TEST_ROOT"

        echo "============================================================"
        echo " Escenario: 06_estabilidad (Dinámica de Cores + INFO + LS)"
        echo "============================================================"
        fifo_pl="$log_dir/placa.in"
        fifo_st="$log_dir/storage.in"
        mkfifo "$fifo_pl" "$fifo_st"
        (sleep 600) > "$fifo_st" &
        pid_keep_st=$!
        (sleep 600) > "$fifo_pl" &
        pid_keep_pl=$!

        "$ROOT_DIR/storage/bin/storage" "$cfg_dir/storage.config" < "$fifo_st" >"$log_dir/storage.out" 2>&1 &
        pid_storage=$!
        wait_port 8082 "STORAGE"

        "$ROOT_DIR/placa/bin/placa" "$cfg_dir/placa.config" < "$fifo_pl" >"$log_dir/placa.out" 2>&1 &
        pid_placa=$!
        wait_port 8081 "PLACA"

        "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "ESTABILIDAD.asm" >"$log_dir/planificador.out" 2>&1 &
        pid_plani=$!
        wait_port 8080 "PLANIFICADOR"

        # 1. Arrancar Cores 1 y 2
        "$ROOT_DIR/core/bin/core" "$cfg_dir/core-1.config" 1 >"$log_dir/core_1.out" 2>&1 &
        sleep 0.3
        "$ROOT_DIR/core/bin/core" "$cfg_dir/core-2.config" 2 >"$log_dir/core_2.out" 2>&1 &
        pid_core2=$!

        # 2. Agregar Core 3 en caliente
        sleep 3
        echo "[Dinámica] Conectando CORE 3 en caliente..."
        "$ROOT_DIR/core/bin/core" "$cfg_dir/core-3.config" 3 >"$log_dir/core_3.out" 2>&1 &

        # 3. Matar Core 2 abruptamente mientras procesa
        sleep 3
        echo "[Dinámica] Matando CORE 2 con kill -9 ($pid_core2)..."
        kill -9 "$pid_core2" 2>/dev/null || true

        # 4. Reconectar Core 2 y levantar Core 4
        sleep 3
        echo "[Dinámica] Reconectando CORE 2 y levantando CORE 4..."
        "$ROOT_DIR/core/bin/core" "$cfg_dir/core-2.config" 2 >"$log_dir/core_2_reconnect.out" 2>&1 &
        sleep 0.3
        "$ROOT_DIR/core/bin/core" "$cfg_dir/core-4.config" 4 >"$log_dir/core_4.out" 2>&1 &

        elapsed=0
        while [ "$elapsed" -lt 660 ]; do
            finished=$(grep -c "finalizó su ejecución" "$log_dir/planificador.out" 2>/dev/null || true)
            if [ "$finished" -ge 13 ]; then
                echo "Completado: $finished/13 Jobs finalizados en ${elapsed}s."
                sleep 1
                break
            fi
            sleep 1
            elapsed=$((elapsed + 1))
        done

        echo "INFO" > "$fifo_pl"
        echo "TLS" > "$fifo_pl"
        echo "LS" > "$fifo_st"
        sleep 1

        kill "$pid_keep_st" "$pid_keep_pl" 2>/dev/null || true
        cleanup

        echo "================ 06_estabilidad RESUMEN PLANIFICADOR ================"
        grep -E "Módulo: CORE|desconectado|finalizó su ejecución|Tiempo total|Tamaño reservado|Cant\.|ERROR" "$log_dir/planificador.out"
        echo "================ 06_estabilidad PLACA INFO/TLS ================"
        tail -n 30 "$log_dir/placa.out"
        echo "================ 06_estabilidad STORAGE LS ================"
        tail -n 30 "$log_dir/storage.out"
        echo "================ 06_estabilidad REPORTES.LOG ================"
        cat "$runtime_dir/reportes.log" 2>/dev/null || echo "(sin reportes.log)"
        ;;
    valgrind_core_memoria)
        runtime_dir="$FINAL_TEST_ROOT/runtime/02_memoria_lru"
        log_dir="$runtime_dir/logs_valgrind"
        cfg_dir="$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU"
        rm -rf "$runtime_dir"
        mkdir -p "$runtime_dir/storage" "$log_dir"
        cd "$FINAL_TEST_ROOT"

        "$ROOT_DIR/storage/bin/storage" "$cfg_dir/storage.config" >"$log_dir/storage.out" 2>&1 &
        pid_st=$!
        wait_port 8082 "STORAGE"
        "$ROOT_DIR/placa/bin/placa" "$cfg_dir/placa.config" >"$log_dir/placa.out" 2>&1 &
        pid_pl=$!
        wait_port 8081 "PLACA"
        "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "MEMORIA.asm" >"$log_dir/planificador.out" 2>&1 &
        pid_pn=$!
        wait_port 8080 "PLANIFICADOR"

        valgrind --leak-check=full --show-leak-kinds=all --error-exitcode=42 "$ROOT_DIR/core/bin/core" "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/core-1.config" 1 >"$log_dir/core1_vg.out" 2>&1 &
        pid_c1=$!
        sleep 0.5
        "$ROOT_DIR/core/bin/core" "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/core-2.config" 2 >"$log_dir/core2.out" 2>&1 &
        pid_c2=$!

        for _ in $(seq 1 240); do
            cnt=$(grep -c "finalizó su ejecución" "$log_dir/planificador.out" 2>/dev/null || true)
            if [ "$cnt" -ge 3 ]; then
                echo "Completado: $cnt/3 Jobs finalizados."
                sleep 1
                break
            fi
            sleep 1
        done

        kill "$pid_pn" 2>/dev/null || true
        set +e
        wait "$pid_c1"
        vg_rc=$?
        set -e
        kill "$pid_c2" "$pid_pl" "$pid_st" 2>/dev/null || true

        echo "================ CORE 1 VALGRIND (RC=$vg_rc) ================"
        tail -n 35 "$log_dir/core1_vg.out"
        exit "$vg_rc"
        ;;
    valgrind_plani)
        runtime_dir="$FINAL_TEST_ROOT/runtime/01_planificacion_fifo"
        log_dir="$runtime_dir/logs_valgrind"
        cfg_dir="$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/FIFO"
        rm -rf "$runtime_dir"
        mkdir -p "$runtime_dir/storage" "$log_dir"
        cd "$FINAL_TEST_ROOT"

        "$ROOT_DIR/storage/bin/storage" "$cfg_dir/storage.config" >"$log_dir/storage.out" 2>&1 &
        pid_st=$!
        wait_port 8082 "STORAGE"
        "$ROOT_DIR/placa/bin/placa" "$cfg_dir/placa.config" >"$log_dir/placa.out" 2>&1 &
        pid_pl=$!
        wait_port 8081 "PLACA"

        valgrind --leak-check=full --show-leak-kinds=definite,indirect,possible "$ROOT_DIR/planificador/bin/planificador" "$cfg_dir/planificador.config" "PLANIFICACION.asm" >"$log_dir/plani_vg.out" 2>&1 &
        pid_pn=$!
        wait_port 8080 "PLANIFICADOR"

        "$ROOT_DIR/core/bin/core" "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/core-1.config" 1 >"$log_dir/core1.out" 2>&1 &
        pid_c1=$!

        for _ in $(seq 1 90); do
            cnt=$(grep -c "finalizó su ejecución" "$log_dir/plani_vg.out" 2>/dev/null || true)
            if [ "$cnt" -ge 4 ]; then
                echo "Completado: $cnt/4 Jobs."
                sleep 1
                break
            fi
            sleep 1
        done

        kill -TERM "$pid_pn" 2>/dev/null || true
        wait "$pid_pn" 2>/dev/null || true
        kill "$pid_c1" "$pid_pl" "$pid_st" 2>/dev/null || true

        echo "================ PLANIFICADOR VALGRIND ================"
        grep -E "^==" "$log_dir/plani_vg.out" | tail -n 120
        ;;
    valgrind_suite)
        run_valgrind_scenario "01_planificacion (RR)" "01_planificacion_rr" "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/RR" "PLANIFICACION.asm" 1 120 4
        run_valgrind_scenario "03_servicios" "03_servicios" "$FINAL_TEST_ROOT/escenarios/03_servicios/configs" "SERVICIOS.asm" 2 120 4 "PERRO001\nGATO0002\nLORO0003\n"
        run_valgrind_scenario "04_storage (FS Lleno)" "04_storage_fs_lleno" "$FINAL_TEST_ROOT/escenarios/04_storage/configs/fs_lleno" "FS_A.asm" 1 180 3
        run_valgrind_scenario "02_memoria (LRU)" "02_memoria_lru" "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU" "MEMORIA.asm" 2 240 3
        ;;
    redteam_exam_stress)
        RT_BASE="$FINAL_TEST_ROOT/runtime/redteam_stress"
        rm -rf "$RT_BASE"
        mkdir -p "$RT_BASE"
        cd "$FINAL_TEST_ROOT"

        echo "============================================================"
        echo " RT-1: Humano lento (pausas 5s/3s/2s) + input largo/corto/vacio + INFO/TLS en vivo"
        echo "============================================================"
        d1="$RT_BASE/rt1"
        mkdir -p "$d1/storage"
        for src in "$FINAL_TEST_ROOT/escenarios/03_servicios/configs/"*.config; do
            sed "s|./runtime/03_servicios|$d1|g" "$src" > "$d1/$(basename "$src")"
        done
        mkfifo "$d1/pl.in" "$d1/pn.in"
        (sleep 120) > "$d1/pl.in" & kp_pl=$!
        (sleep 120) > "$d1/pn.in" & kp_pn=$!

        "$ROOT_DIR/storage/bin/storage" "$d1/storage.config" < /dev/null > "$d1/st.out" 2>&1 &
        wait_port 8082 "ST-RT1"
        "$ROOT_DIR/placa/bin/placa" "$d1/placa.config" < "$d1/pl.in" > "$d1/pl.out" 2>&1 &
        wait_port 8081 "PL-RT1"
        "$ROOT_DIR/planificador/bin/planificador" "$d1/planificador.config" "SERVICIOS.asm" < "$d1/pn.in" > "$d1/pn.out" 2>&1 &
        wait_port 8080 "PN-RT1"
        "$ROOT_DIR/core/bin/core" "$d1/core-1.config" 1 > "$d1/c1.out" 2>&1 &
        "$ROOT_DIR/core/bin/core" "$d1/core-2.config" 2 > "$d1/c2.out" 2>&1 &

        # Esperar primer prompt de LABEL
        for _ in $(seq 1 40); do
            grep -q "Ingrese 8 caracteres" "$d1/pn.out" 2>/dev/null && break
            sleep 0.5
        done
        echo "[RT-1] Prompt detectado; simulando humano lento 5s + consultando 'info' y 'tls' en Placa..."
        sleep 2
        echo "info" > "$d1/pl.in"
        echo "tls" > "$d1/pl.in"
        sleep 3
        echo "PERRO001_EXCESO_DE_TEXTO_MUY_LARGO_QUE_NO_DEBE_CONTAMINAR_EL_SIGUIENTE_LABEL" > "$d1/pn.in"
        sleep 3
        echo "GATO" > "$d1/pn.in"
        sleep 2
        echo "" > "$d1/pn.in"

        for _ in $(seq 1 60); do
            cnt=$(grep -c "finalizó su ejecución" "$d1/pn.out" 2>/dev/null || true)
            [ "$cnt" -ge 4 ] && break
            sleep 0.5
        done
        echo "INFO" > "$d1/pl.in"
        sleep 1
        kill "$kp_pl" "$kp_pn" 2>/dev/null || true
        cleanup
        echo "[RT-1] Jobs finalizados: $(grep -c 'finalizó su ejecución' "$d1/pn.out" || true)/4"
        echo "[RT-1] Reportes (ultimos 8 bytes de c/u):"
        awk '{print $1, $2, $3, $(NF-7), $(NF-6), $(NF-5), $(NF-4), $(NF-3), $(NF-2), $(NF-1), $NF}' "$d1/reportes.log" || true
        echo "[RT-1] Placa INFO durante espera y al final:"
        grep -E "INFO PLACA|Memoria RAM|Frames Libres|Offload Ocupado|Cantidad de Jobs|Job ID:" "$d1/pl.out" || true

        echo "============================================================"
        echo " RT-2: Ctrl+C (SIGTERM) mientras Labeler espera stdin (bajo Valgrind)"
        echo "============================================================"
        d2="$RT_BASE/rt2"
        mkdir -p "$d2/storage"
        for src in "$FINAL_TEST_ROOT/escenarios/03_servicios/configs/"*.config; do
            sed "s|./runtime/03_servicios|$d2|g" "$src" > "$d2/$(basename "$src")"
        done
        mkfifo "$d2/pn.in"
        (sleep 60) > "$d2/pn.in" & kp2=$!
        "$ROOT_DIR/storage/bin/storage" "$d2/storage.config" < /dev/null > "$d2/st.out" 2>&1 &
        wait_port 8082 "ST-RT2"
        "$ROOT_DIR/placa/bin/placa" "$d2/placa.config" < /dev/null > "$d2/pl.out" 2>&1 &
        wait_port 8081 "PL-RT2"
        valgrind --leak-check=full --show-leak-kinds=definite,indirect --log-file="$d2/vg_pn.log" "$ROOT_DIR/planificador/bin/planificador" "$d2/planificador.config" "SERVICIOS.asm" < "$d2/pn.in" > "$d2/pn.out" 2>&1 &
        pid_pn2=$!
        wait_port 8080 "PN-RT2"
        "$ROOT_DIR/core/bin/core" "$d2/core-1.config" 1 > "$d2/c1.out" 2>&1 &
        for _ in $(seq 1 60); do
            grep -q "Ingrese 8 caracteres" "$d2/pn.out" 2>/dev/null && break
            sleep 0.5
        done
        echo "[RT-2] Labeler bloqueado esperando stdin -> enviando SIGTERM a Planificador..."
        t0=$(date +%s)
        kill -TERM "$pid_pn2" 2>/dev/null || true
        wait "$pid_pn2" 2>/dev/null || true
        t1=$(date +%s)
        echo "[RT-2] Planificador salio limpiamente en $((t1 - t0))s (sin colgarse!)"
        kill "$kp2" 2>/dev/null || true
        cleanup
        grep -E "(definitely lost|indirectly lost|ERROR SUMMARY)" "$d2/vg_pn.log" || true

        echo "============================================================"
        echo " RT-3: RAM ajustada (TAM_MEMORIA=256 = 8 frames) + 2 Cores + 3 Jobs (12 pags) + humano lento"
        echo "============================================================"
        d3="$RT_BASE/rt3"
        mkdir -p "$d3/storage"
        for src in "$FINAL_TEST_ROOT/escenarios/03_servicios/configs/"*.config; do
            sed "s|./runtime/03_servicios|$d3|g" "$src" > "$d3/$(basename "$src")"
        done
        sed -e "s|./runtime/03_servicios|$d3|g" \
            -e "s|TAM_MEMORIA=.*|TAM_MEMORIA=256|g" \
            -e "s|RETARDO_MEMORIA=.*|RETARDO_MEMORIA=10|g" \
            -e "s|RETARDO_OFFLOAD=.*|RETARDO_OFFLOAD=20|g" \
            "$FINAL_TEST_ROOT/escenarios/03_servicios/configs/placa.config" > "$d3/placa.config"
        mkfifo "$d3/pn.in"
        (sleep 90) > "$d3/pn.in" & kp3=$!
        "$ROOT_DIR/storage/bin/storage" "$d3/storage.config" < /dev/null > "$d3/st.out" 2>&1 &
        wait_port 8082 "ST-RT3"
        "$ROOT_DIR/placa/bin/placa" "$d3/placa.config" < /dev/null > "$d3/pl.out" 2>&1 &
        wait_port 8081 "PL-RT3"
        "$ROOT_DIR/planificador/bin/planificador" "$d3/planificador.config" "SERVICIOS.asm" < "$d3/pn.in" > "$d3/pn.out" 2>&1 &
        wait_port 8080 "PN-RT3"
        "$ROOT_DIR/core/bin/core" "$d3/core-1.config" 1 > "$d3/c1.out" 2>&1 &
        "$ROOT_DIR/core/bin/core" "$d3/core-2.config" 2 > "$d3/c2.out" 2>&1 &
        for _ in $(seq 1 40); do
            grep -q "Ingrese 8 caracteres" "$d3/pn.out" 2>/dev/null && break
            sleep 0.5
        done
        sleep 3
        echo "PERRO001" > "$d3/pn.in"
        sleep 2
        echo "GATO0002" > "$d3/pn.in"
        sleep 2
        echo "LORO0003" > "$d3/pn.in"
        for _ in $(seq 1 120); do
            cnt=$(grep -c "finalizó su ejecución" "$d3/pn.out" 2>/dev/null || true)
            [ "$cnt" -ge 4 ] && break
            sleep 0.5
        done
        kill "$kp3" 2>/dev/null || true
        cleanup
        echo "[RT-3] Jobs finalizados con 8 frames totales: $(grep -c 'finalizó su ejecución' "$d3/pn.out" || true)/4"
        echo "[RT-3] Reemplazos diferidos por marcos lockeados: $(grep -c 'difiriendo reemplazo' "$d3/pl.out" || true)"
        echo "[RT-3] Errores en Placa: $(grep -c '\[ERROR\]' "$d3/pl.out" || true)"
        echo "[RT-3] Reportes RT-3:"
        awk '{print $1, $2, $3, $(NF-7), $(NF-6), $(NF-5), $(NF-4), $(NF-3), $(NF-2), $(NF-1), $NF}' "$d3/reportes.log" 2>/dev/null || true

        echo "============================================================"
        echo " RT-4: Config extrema (RETARDO=0, HRRN_ALFA=1.0, ESTIMACION_INICIAL=0, CRLF+espacios, dir nuevo)"
        echo "============================================================"
        d4="$RT_BASE/rt4"
        mkdir -p "$d4/storage"
        for src in "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/HRRN/"*.config; do
            sed "s|./runtime/01_planificacion_hrrn|$d4|g" "$src" > "$d4/$(basename "$src")"
        done
        cp "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/core-1.config" "$d4/"
        sed -e "s|./runtime/01_planificacion_hrrn/reportes.log|$d4/sub_nuevo/reportes_hrrn.log|g" \
            -e "s|./runtime/01_planificacion_hrrn|$d4|g" \
            -e "s|ALGORITMO_PLANIFICACION=.*|ALGORITMO_PLANIFICACION=HRRN   |g" \
            -e "s|HRRN_ALFA=.*|HRRN_ALFA=1.0|g" \
            -e "s|ESTIMACION_INICIAL=.*|ESTIMACION_INICIAL=0|g" \
            -e "s|RETARDO_LOADER=.*|RETARDO_LOADER=0|g" \
            -e 's/$/\r/' \
            "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/HRRN/planificador.config" > "$d4/planificador.config"
        sed -e "s|./runtime/01_planificacion_hrrn|$d4|g" \
            -e "s|RETARDO_MEMORIA=.*|RETARDO_MEMORIA=0|g" \
            -e "s|RETARDO_OFFLOAD=.*|RETARDO_OFFLOAD=0|g" \
            "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/HRRN/placa.config" > "$d4/placa.config"
        sed -e "s|./runtime/01_planificacion_hrrn|$d4|g" \
            -e "s|RETARDO_ACCESO_BLOQUE=.*|RETARDO_ACCESO_BLOQUE=0|g" \
            -e "s|RETARDO_COMMIT=.*|RETARDO_COMMIT=0|g" \
            "$FINAL_TEST_ROOT/escenarios/01_planificacion/configs/HRRN/storage.config" > "$d4/storage.config"
        "$ROOT_DIR/storage/bin/storage" "$d4/storage.config" < /dev/null > "$d4/st.out" 2>&1 &
        wait_port 8082 "ST-RT4"
        "$ROOT_DIR/placa/bin/placa" "$d4/placa.config" < /dev/null > "$d4/pl.out" 2>&1 &
        wait_port 8081 "PL-RT4"
        "$ROOT_DIR/planificador/bin/planificador" "$d4/planificador.config" "PLANIFICACION.asm" < /dev/null > "$d4/pn.out" 2>&1 &
        wait_port 8080 "PN-RT4"
        "$ROOT_DIR/core/bin/core" "$d4/core-1.config" 1 > "$d4/c1.out" 2>&1 &
        for _ in $(seq 1 80); do
            cnt=$(grep -c "finalizó su ejecución" "$d4/pn.out" 2>/dev/null || true)
            [ "$cnt" -ge 4 ] && break
            sleep 0.5
        done
        cleanup
        echo "[RT-4] Jobs finalizados: $(grep -c 'finalizó su ejecución' "$d4/pn.out" || true)/4"
        echo "[RT-4] Apariciones de NaN/inf en HRRN: $(grep -E 'Prioridad HRRN.*(nan|NaN|inf|INF)' "$d4/pn.out" | wc -l)"
        echo "[RT-4] Reportes en subdirectorio nuevo:"
        cat "$d4/sub_nuevo/reportes_hrrn.log" || echo "(NO EXISTE!)"

        echo "============================================================"
        echo " RT-5: OUT_OF_MEMORY (TAM_OFFLOAD=64, ALLOC 320) + RR_QUANTUM=50ms"
        echo "============================================================"
        d5="$RT_BASE/rt5"
        mkdir -p "$d5/storage"
        for src in "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU/"*.config; do
            sed "s|./runtime/02_memoria_lru|$d5|g" "$src" > "$d5/$(basename "$src")"
        done
        cp "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/core-1.config" "$d5/"
        sed -e "s|./runtime/02_memoria_lru|$d5|g" \
            -e "s|TAM_OFFLOAD=.*|TAM_OFFLOAD=64|g" \
            -e "s|RETARDO_MEMORIA=.*|RETARDO_MEMORIA=0|g" \
            "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU/placa.config" > "$d5/placa.config"
        sed -e "s|./runtime/02_memoria_lru|$d5|g" \
            -e "s|RR_QUANTUM=.*|RR_QUANTUM=50|g" \
            "$FINAL_TEST_ROOT/escenarios/02_memoria/configs/LRU/planificador.config" > "$d5/planificador.config"
        "$ROOT_DIR/storage/bin/storage" "$d5/storage.config" < /dev/null > "$d5/st.out" 2>&1 &
        wait_port 8082 "ST-RT5"
        "$ROOT_DIR/placa/bin/placa" "$d5/placa.config" < /dev/null > "$d5/pl.out" 2>&1 &
        wait_port 8081 "PL-RT5"
        "$ROOT_DIR/planificador/bin/planificador" "$d5/planificador.config" "MEMORIA.asm" < /dev/null > "$d5/pn.out" 2>&1 &
        wait_port 8080 "PN-RT5"
        "$ROOT_DIR/core/bin/core" "$d5/core-1.config" 1 > "$d5/c1.out" 2>&1 &
        for _ in $(seq 1 40); do
            cnt=$(grep -c "finalizó su ejecución" "$d5/pn.out" 2>/dev/null || true)
            [ "$cnt" -ge 3 ] && break
            sleep 0.5
        done
        cleanup
        echo "[RT-5] Motivos de finalizacion:"
        grep "finalizó su ejecución" "$d5/pn.out" || true
        echo "[RT-5] Warnings/Errores inesperados en Core:"
        grep -E "\[ERROR\]|\[WARNING\]" "$d5/c1.out" | grep -v "Planificador desconectado" || echo "(NINGUNO)"

        echo "============================================================"
        echo " RT-6: Consola interactiva de Storage (minusculas, hex invalido, cat negativo, rm)"
        echo "============================================================"
        d6="$RT_BASE/rt6"
        mkdir -p "$d6/storage"
        sed -e "s|./runtime/04_storage_checkpoints|$d6|g" \
            -e "s|RETARDO_ACCESO_BLOQUE=.*|RETARDO_ACCESO_BLOQUE=0|g" \
            -e "s|RETARDO_COMMIT=.*|RETARDO_COMMIT=0|g" \
            "$FINAL_TEST_ROOT/escenarios/04_storage/configs/checkpoints/storage.config" > "$d6/storage.config"
        printf "info\nwrite ck_ok aabbccdd\nwrite ck_bad 1G2H\nwrite ck_odd ABC\nwrite nombre_demasiado_largo_12345 AA\nls\ncat ck_ok 4\ncat ck_ok -5\ncat ck_ok abc\nrm ck_ok\nrm no_existe\nls\n" | "$ROOT_DIR/storage/bin/storage" "$d6/storage.config" > "$d6/st.out" 2>&1 &
        pid_st6=$!
        sleep 4
        t0=$(date +%s)
        kill -TERM "$pid_st6" 2>/dev/null || true
        wait "$pid_st6" 2>/dev/null || true
        t1=$(date +%s)
        echo "[RT-6] Storage salio limpiamente en $((t1 - t0))s tras SIGTERM"
        grep -v "^\[INFO\]" "$d6/st.out" || true
        ;;
    *)
        echo "Uso: $0 {build|test|plani_fifo|plani_rr|plani_hrrn|memoria_lru|memoria_clockm|servicios|storage_checkpoints|storage_fs_lleno|journal_a|journal_b|estabilidad}"
        exit 1
        ;;
esac
