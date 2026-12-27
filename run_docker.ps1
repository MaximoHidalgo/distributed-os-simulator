param(
    [Parameter(Position = 0)]
    [string]$Action = "help",
    [double]$DelaySeconds = 2,
    [ValidateSet("panes", "windows")]
    [string]$Layout = "panes",
    [switch]$Headless,
    [switch]$Interactive,
    [switch]$AutoClose,
    [Parameter(Position = 1, ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ImageName = "entrenados-dev:latest"
$RepoPath = (Resolve-Path $PSScriptRoot).Path

$VisualScenarios = @(
    "plani_fifo", "plani_rr", "plani_hrrn",
    "memoria_lru", "memoria_clockm",
    "servicios",
    "storage_checkpoints", "storage_fs_lleno",
    "journal_a", "journal_b",
    "estabilidad"
)

if ($Action -eq "rebuild-image") {
    docker build -f "$RepoPath\Dockerfile.dev" -t $ImageName "$RepoPath"
    exit $LASTEXITCODE
}

if ($Action -eq "shell") {
    docker run --rm -it --user 1000:1000 --sysctl net.ipv4.ip_unprivileged_port_start=1024 -v "${RepoPath}:/tp" -w /tp $ImageName bash
    exit $LASTEXITCODE
}

if ($Action -eq "cmd") {
    $CommandStr = $ExtraArgs -join " "
    docker run --rm --user 1000:1000 --sysctl net.ipv4.ip_unprivileged_port_start=1024 -v "${RepoPath}:/tp" -w /tp $ImageName bash -lc "$CommandStr"
    exit $LASTEXITCODE
}

if ($Action -eq "help") {
    Write-Host "Uso: .\run_docker.ps1 <accion> [opciones]"
    Write-Host ""
    Write-Host "Acciones:"
    Write-Host "  build               - Compila todos los modulos (make clean && make all)"
    Write-Host "  test                - Corre toda la suite de tests unitarios (CSpec)"
    Write-Host "  plani_fifo          - Corre prueba 01_planificacion (FIFO) con terminales en vivo"
    Write-Host "  plani_rr            - Corre prueba 01_planificacion (RR) con terminales en vivo"
    Write-Host "  plani_hrrn          - Corre prueba 01_planificacion (HRRN) con terminales en vivo"
    Write-Host "  memoria_lru         - Corre prueba 02_memoria (LRU) con terminales en vivo"
    Write-Host "  memoria_clockm      - Corre prueba 02_memoria (CLOCK-M) con terminales en vivo"
    Write-Host "  servicios           - Corre prueba 03_servicios con terminales en vivo"
    Write-Host "  storage_checkpoints - Corre prueba 04_storage (Checkpoints) con terminales en vivo"
    Write-Host "  storage_fs_lleno    - Corre prueba 04_storage (FS Lleno) con terminales en vivo"
    Write-Host "  journal_a           - Corre prueba 05_journal (Corte A antes de COMMIT)"
    Write-Host "  journal_b           - Corre prueba 05_journal (Corte B despues de COMMIT)"
    Write-Host "  estabilidad         - Corre prueba 06_estabilidad (4 Cores, 13 Jobs)"
    Write-Host "  shell               - Abre una terminal bash Linux interactiva en /tp"
    Write-Host "  cmd <comando>       - Ejecuta un comando bash puntual dentro del contenedor"
    Write-Host "  rebuild-image       - Reconstruye la imagen Docker entrenados-dev"
    Write-Host ""
    Write-Host "Opciones para las pruebas finales:"
    Write-Host "  -DelaySeconds <N>   - Pausa humana entre inicio de cada modulo (default: 2s)"
    Write-Host "  -Layout panes       - Paneles simultaneos en Windows Terminal (default)"
    Write-Host "  -Layout windows     - Una ventana PowerShell separada por cada modulo"
    Write-Host "  -Interactive        - En 03_servicios, deja escribir las etiquetas manualmente"
    Write-Host "  -AutoClose          - Cierra las terminales al finalizar (default: quedan abiertas)"
    Write-Host "  -Headless           - Ejecuta en modo silencioso sin abrir terminales"
    exit 0
}

if (-not $Headless -and ($VisualScenarios -contains $Action)) {
    $visualScript = Join-Path $PSScriptRoot "run_prueba_visual.ps1"
    $params = @{
        Action       = $Action
        DelaySeconds = $DelaySeconds
        Layout       = $Layout
    }
    if ($Interactive) { $params.Interactive = $true }
    if ($AutoClose) { $params.AutoClose = $true }
    & $visualScript @params
    exit $LASTEXITCODE
}

docker run --rm --user 1000:1000 --sysctl net.ipv4.ip_unprivileged_port_start=1024 -e "MODULE_START_DELAY=$DelaySeconds" -v "${RepoPath}:/tp" -w /tp $ImageName bash -c "tr -d '\r' < /tp/run_prueba_headless.sh | bash -s -- $Action"
exit $LASTEXITCODE
