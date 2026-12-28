param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$Action,
    [double]$DelaySeconds = 2,
    [ValidateSet("panes", "windows")]
    [string]$Layout = "panes",
    [switch]$Interactive,
    [switch]$AutoClose
)

$ErrorActionPreference = "Stop"

$ImageName = "entrenados-dev:latest"
$RepoPath = (Resolve-Path $PSScriptRoot).Path
$FinalTestHostRoot = Join-Path $RepoPath "pruebasARealizar\entrenados-pruebas-main\entregas_finales"
$FinalTestContainerRoot = "/tp/pruebasARealizar/entrenados-pruebas-main/entregas_finales"

$HasWt = $null -ne (Get-Command wt.exe -ErrorAction SilentlyContinue)
if ($Layout -eq "panes" -and -not $HasWt) {
    Write-Host "[AVISO] wt.exe no esta disponible; cambiando a modo -Layout windows." -ForegroundColor Yellow
    $Layout = "windows"
}

function Write-UnixFile {
    param(
        [string]$Path,
        [string]$Content
    )
    $lf = $Content -replace "`r`n", "`n"
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    [System.IO.File]::WriteAllText($Path, $lf, $utf8NoBom)
}

function Invoke-HumanPause {
    param(
        [string]$Message,
        [double]$Seconds = $DelaySeconds
    )
    if ($Seconds -gt 0) {
        Write-Host ("[Pausa humana {0:0.#}s] {1}" -f $Seconds, $Message) -ForegroundColor DarkCyan
        Start-Sleep -Milliseconds ([int]($Seconds * 1000))
    }
}

function Wait-ContainerPort {
    param(
        [string]$Container,
        [int]$Port,
        [string]$ModuleName,
        [int]$MaxAttempts = 180
    )
    for ($i = 0; $i -lt $MaxAttempts; $i++) {
        $check = docker exec $Container bash -c "ss -H -ltn 'sport = :$Port' 2>/dev/null | grep -q LISTEN && echo OK" 2>$null
        if ($check -eq "OK") {
            Write-Host "[$ModuleName] escuchando en puerto $Port" -ForegroundColor Green
            return
        }
        Start-Sleep -Milliseconds 250
    }
    throw "ERROR: $ModuleName no levanto en el puerto $Port"
}

function New-ModuleLauncherScript {
    param(
        [string]$HostLogDir,
        [string]$ContainerLogDir,
        [string]$ScriptName,
        [string]$ScenarioTitle,
        [string]$ModuleLabel,
        [string]$ColorCode,
        [string]$CommandLine,
        [string]$LogFileName,
        [string]$StdinRedirect = "",
        [string]$PostCommand = ""
    )
    $hostScriptPath = Join-Path $HostLogDir $ScriptName
    $containerScriptPath = "$ContainerLogDir/$ScriptName"
    $containerLogFile = "$ContainerLogDir/$LogFileName"

    $redirectPart = ""
    if ($StdinRedirect -ne "") {
        $redirectPart = " < `"$StdinRedirect`""
    }

    $content = @"
#!/usr/bin/env bash
set -o pipefail
cd "$FinalTestContainerRoot"
printf '\033]0;[$ScenarioTitle] $ModuleLabel\007'
printf '\033[1;${ColorCode}m============================================================\033[0m\n'
printf '\033[1;${ColorCode}m  [$ScenarioTitle] $ModuleLabel\033[0m\n'
printf '\033[0;37m  Log: $containerLogFile\033[0m\n'
printf '\033[1;${ColorCode}m============================================================\033[0m\n'
stdbuf -oL -eL $CommandLine$redirectPart 2>&1 | tee "$containerLogFile"
rc=`${PIPESTATUS[0]}
$PostCommand
printf '\n\033[1;32m============================================================\033[0m\n'
printf '\033[1;32m  [FIN] $ModuleLabel finalizado (exit=%s)\033[0m\n' "`$rc"
printf '\033[1;32m============================================================\033[0m\n'
"@
    Write-UnixFile -Path $hostScriptPath -Content $content
    return $containerScriptPath
}

function Open-ModuleTerminal {
    param(
        [string]$Container,
        [string]$WindowId,
        [string]$ScenarioTitle,
        [string]$ModuleLabel,
        [string]$ContainerScriptPath,
        [ValidateSet("first", "split-v", "split-h", "left-split-h", "right-split-h", "new-tab")]
        [string]$Placement = "first"
    )
    $noExitFlag = if ($AutoClose) { @() } else { @("-NoExit") }

    if ($Layout -eq "windows") {
        $psCmdWin = "`$Host.UI.RawUI.WindowTitle = '[$ScenarioTitle] $ModuleLabel'; docker exec -it $Container bash '$ContainerScriptPath'"
        $argsList = @("-NoLogo") + $noExitFlag + @("-Command", $psCmdWin)
        Start-Process powershell.exe -ArgumentList $argsList | Out-Null
        return
    }

    # Layout: panes (Windows Terminal) - sin ';' dentro del comando para no interferir con separadores de wt.exe
    $psCmdWt = "docker exec -it $Container bash '$ContainerScriptPath'"
    $baseShellArgs = @("powershell.exe", "-NoLogo") + $noExitFlag + @("-Command", $psCmdWt)
    switch ($Placement) {
        "first" {
            $wtArgs = @("-w", $WindowId, "new-tab", "--title", "$ScenarioTitle - $ModuleLabel") + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 700
        }
        "new-tab" {
            $wtArgs = @("-w", $WindowId, "new-tab", "--title", "$ScenarioTitle - $ModuleLabel") + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 400
        }
        "split-v" {
            $wtArgs = @("-w", $WindowId, "split-pane", "-V", "--title", $ModuleLabel) + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 400
        }
        "split-h" {
            $wtArgs = @("-w", $WindowId, "split-pane", "-H", "--title", $ModuleLabel) + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 400
        }
        "left-split-h" {
            $wtArgs = @("-w", $WindowId, "move-focus", "left", ";", "split-pane", "-H", "--title", $ModuleLabel) + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 400
        }
        "right-split-h" {
            $wtArgs = @("-w", $WindowId, "move-focus", "right", ";", "split-pane", "-H", "--title", $ModuleLabel) + $baseShellArgs
            & wt.exe @wtArgs
            Start-Sleep -Milliseconds 400
        }
    }
}

function Stop-ModulesGracefully {
    param([string]$Container)
    docker exec $Container bash -c "killall -TERM planificador 2>/dev/null || true" 2>$null | Out-Null
    Start-Sleep -Milliseconds 400
    docker exec $Container bash -c "killall -TERM core 2>/dev/null || true" 2>$null | Out-Null
    Start-Sleep -Milliseconds 400
    docker exec $Container bash -c "killall -TERM placa 2>/dev/null || true" 2>$null | Out-Null
    Start-Sleep -Milliseconds 400
    docker exec $Container bash -c "killall -TERM storage 2>/dev/null || true" 2>$null | Out-Null
    for ($i = 0; $i -lt 20; $i++) {
        $alive = docker exec $Container bash -c "pgrep -x 'storage|placa|planificador|core' | wc -l" 2>$null
        if ([string]::IsNullOrWhiteSpace($alive) -or [int]$alive -eq 0) {
            break
        }
        Start-Sleep -Milliseconds 250
    }
    docker exec $Container bash -c "killall -9 core planificador placa storage 2>/dev/null || true" 2>$null | Out-Null
}

function Start-LiveContainer {
    param([string]$ContainerName)
    docker rm -f $ContainerName 2>$null | Out-Null
    docker run -d --rm --name $ContainerName --user 1000:1000 --sysctl net.ipv4.ip_unprivileged_port_start=1024 -v "${RepoPath}:/tp" -w /tp $ImageName sleep infinity | Out-Null
    if ($LASTEXITCODE -ne 0) {
        throw "No se pudo iniciar el contenedor Docker $ContainerName"
    }
}

function Resolve-CoreConfigPaths {
    param(
        [string]$CfgRelPath,
        [string]$HostCfgDir,
        [string]$ContainerCfgDir
    )
    $hostCoreCfgBase = Split-Path -Parent $HostCfgDir
    if (-not (Test-Path (Join-Path $hostCoreCfgBase "core-1.config"))) {
        return @{
            HostBase      = $HostCfgDir
            ContainerBase = $ContainerCfgDir
        }
    }
    $parentRel = ($CfgRelPath -replace "/[^/]+$", "")
    return @{
        HostBase      = $hostCoreCfgBase
        ContainerBase = "$FinalTestContainerRoot/$parentRel"
    }
}

function Start-VisualScenarioCores {
    param(
        [string]$Container,
        [string]$WindowId,
        [string]$Title,
        [string]$HostLogDir,
        [string]$ContainerLogDir,
        [string]$HostCoreCfgBase,
        [string]$ContainerCoreCfgBase,
        [int]$NumCores
    )
    for ($c = 1; $c -le $NumCores; $c++) {
        $hostCoreCfg = Join-Path $HostCoreCfgBase "core-$c.config"
        $containerCoreCfg = if (Test-Path $hostCoreCfg) { "$ContainerCoreCfgBase/core-$c.config" } else { "/tp/core/configs/core.config" }
        $coreScript = New-ModuleLauncherScript `
            -HostLogDir $HostLogDir -ContainerLogDir $ContainerLogDir `
            -ScriptName "launch_core_$c.sh" -ScenarioTitle $Title -ModuleLabel "CORE $c" `
            -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCoreCfg`" $c" `
            -LogFileName "core_$c.out"
        $placement = switch ($c) {
            1 { "right-split-h" }
            2 { "split-v" }
            default { "new-tab" }
        }
        Write-Host "[4/4] Abriendo terminal de CORE $c..." -ForegroundColor Green
        Open-ModuleTerminal -Container $Container -WindowId $WindowId -ScenarioTitle $Title -ModuleLabel "CORE $c" -ContainerScriptPath $coreScript -Placement $placement
        if ($c -lt $NumCores) {
            Invoke-HumanPause -Message "Esperando antes de iniciar CORE $($c + 1)..."
        }
    }
}

function Try-SendAutoLabel {
    param(
        [string]$Container,
        [string]$HostPlaniOut,
        [string]$PlaniStdin,
        [string[]]$AutoLabels,
        [int]$LabelsSent
    )
    if ($LabelsSent -ge $AutoLabels.Count -or -not (Test-Path $HostPlaniOut)) {
        return 0
    }
    $promptMatches = Select-String -Path $HostPlaniOut -Encoding UTF8 -Pattern "Ingrese 8 caracteres" -ErrorAction SilentlyContinue
    $promptCount = if ($promptMatches) { @($promptMatches).Count } else { 0 }
    if ($promptCount -le $LabelsSent) {
        return 0
    }
    $label = $AutoLabels[$LabelsSent]
    $typeDelay = if ($DelaySeconds -gt 0) { $DelaySeconds } else { 1 }
    Write-Host ("[HUMANO] Prompt #{0} detectado -> esperando {1:0.#}s y escribiendo '{2}'" -f ($LabelsSent + 1), $typeDelay, $label) -ForegroundColor Yellow
    Start-Sleep -Milliseconds ([int]($typeDelay * 1000))
    docker exec $Container bash -c "printf '%s\n' '$label' > '$PlaniStdin'" | Out-Null
    return [int][math]::Ceiling($typeDelay)
}

function Get-FinishedJobsCount {
    param([string]$HostPlaniOut)
    if (-not (Test-Path $HostPlaniOut)) {
        return 0
    }
    $m = Select-String -Path $HostPlaniOut -Encoding UTF8 -Pattern "finalizó su ejecución" -ErrorAction SilentlyContinue
    if ($m) { return @($m).Count }
    return 0
}

function Wait-VisualScenarioCompletion {
    param(
        [string]$Container,
        [string]$HostLogDir,
        [string]$PlaniStdin,
        [string[]]$AutoLabels,
        [bool]$UseLabelFifo,
        [int]$TimeoutSec,
        [int]$ExpectedExits
    )
    $elapsed = 0
    $labelsSent = 0
    $lastFinished = -1
    $hostPlaniOut = Join-Path $HostLogDir "planificador.out"

    while ($elapsed -lt $TimeoutSec) {
        if ($UseLabelFifo) {
            $waited = Try-SendAutoLabel -Container $Container -HostPlaniOut $hostPlaniOut -PlaniStdin $PlaniStdin -AutoLabels $AutoLabels -LabelsSent $labelsSent
            if ($waited -gt 0) {
                $labelsSent++
                $elapsed += $waited
                continue
            }
        }

        $finished = Get-FinishedJobsCount -HostPlaniOut $hostPlaniOut
        if ($finished -ne $lastFinished) {
            Write-Host "  Progreso: $finished/$ExpectedExits Jobs finalizados (${elapsed}s)" -ForegroundColor Gray
            $lastFinished = $finished
        }
        if ($finished -ge $ExpectedExits) {
            Write-Host "Completado: $finished/$ExpectedExits Jobs finalizados en ${elapsed}s." -ForegroundColor Green
            Start-Sleep -Milliseconds 1500
            return $true
        }
        Start-Sleep -Seconds 1
        $elapsed++
    }

    Write-Host "[TIMEOUT] Se alcanzo el limite de ${TimeoutSec}s con $lastFinished/$ExpectedExits Jobs finalizados." -ForegroundColor Red
    return $false
}

function Invoke-PostStorageLsCheck {
    param(
        [string]$Container,
        [string]$WindowId,
        [string]$Title,
        [string]$HostLogDir,
        [string]$ContainerLogDir,
        [string]$ContainerCfgDir
    )
    Invoke-HumanPause -Message "Reiniciando STORAGE para verificar persistencia con LS..."
    $lsFifo = "$ContainerLogDir/st_ls.in"
    docker exec $Container bash -c "mkfifo '$lsFifo' && (sleep 2; printf 'LS\n'; sleep 2) > '$lsFifo' &" | Out-Null
    $stLsScript = New-ModuleLauncherScript `
        -HostLogDir $HostLogDir -ContainerLogDir $ContainerLogDir `
        -ScriptName "launch_storage_ls.sh" -ScenarioTitle "$Title (Reinicio LS)" -ModuleLabel "STORAGE REINICIO + LS" `
        -ColorCode "35" -CommandLine "/tp/storage/bin/storage `"$ContainerCfgDir/storage.config`"" `
        -LogFileName "storage_reinicio_ls.out" -StdinRedirect $lsFifo
    Open-ModuleTerminal -Container $Container -WindowId $WindowId -ScenarioTitle "$Title (LS)" -ModuleLabel "STORAGE LS" -ContainerScriptPath $stLsScript -Placement "new-tab"
    Start-Sleep -Seconds 5
    Stop-ModulesGracefully -Container $Container
}

function Invoke-VisualScenario {
    param(
        [string]$Title,
        [string]$RuntimeSub,
        [string]$CfgRelPath,
        [string]$ScriptAsm,
        [int]$NumCores,
        [int]$TimeoutSec,
        [int]$ExpectedExits,
        [string[]]$AutoLabels = @(),
        [switch]$PostStorageLs
    )

    $containerName = "entrenados-live-$RuntimeSub"
    $winId = "entrenados-$RuntimeSub"
    $hostRuntimeDir = Join-Path $FinalTestHostRoot "runtime\$RuntimeSub"
    $hostLogDir = Join-Path $hostRuntimeDir "logs_headless"
    $containerRuntimeDir = "$FinalTestContainerRoot/runtime/$RuntimeSub"
    $containerLogDir = "$containerRuntimeDir/logs_headless"
    $containerCfgDir = "$FinalTestContainerRoot/$CfgRelPath"
    $hostCfgDir = Join-Path $FinalTestHostRoot ($CfgRelPath -replace "/", "\")
    $corePaths = Resolve-CoreConfigPaths -CfgRelPath $CfgRelPath -HostCfgDir $hostCfgDir -ContainerCfgDir $containerCfgDir

    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host " MODO VISUAL EN VIVO: $Title | Cores: $NumCores | Delay: ${DelaySeconds}s" -ForegroundColor Cyan
    Write-Host " Layout: $Layout | Interactive: $Interactive" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan

    Start-LiveContainer -ContainerName $containerName
    try {
        docker exec $containerName bash -c "rm -rf '$containerRuntimeDir' && mkdir -p '$containerRuntimeDir/storage' '$containerLogDir'" | Out-Null

        $useLabelFifo = ($AutoLabels.Count -gt 0 -and -not $Interactive)
        $planiStdin = ""
        if ($useLabelFifo) {
            $planiStdin = "$containerLogDir/plani.in"
            docker exec $containerName bash -c "mkfifo '$planiStdin' && (sleep $($TimeoutSec + 60) > '$planiStdin') &" | Out-Null
        }

        $stScript = New-ModuleLauncherScript `
            -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir `
            -ScriptName "launch_storage.sh" -ScenarioTitle $Title -ModuleLabel "STORAGE (puerto 8082)" `
            -ColorCode "35" -CommandLine "/tp/storage/bin/storage `"$containerCfgDir/storage.config`"" `
            -LogFileName "storage.out"
        Write-Host "[1/4] Abriendo terminal de STORAGE..." -ForegroundColor Magenta
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $Title -ModuleLabel "STORAGE" -ContainerScriptPath $stScript -Placement "first"
        Wait-ContainerPort -Container $containerName -Port 8082 -ModuleName "STORAGE"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLACA..."

        $plScript = New-ModuleLauncherScript `
            -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir `
            -ScriptName "launch_placa.sh" -ScenarioTitle $Title -ModuleLabel "PLACA (puerto 8081)" `
            -ColorCode "33" -CommandLine "/tp/placa/bin/placa `"$containerCfgDir/placa.config`"" `
            -LogFileName "placa.out"
        Write-Host "[2/4] Abriendo terminal de PLACA..." -ForegroundColor Yellow
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $Title -ModuleLabel "PLACA" -ContainerScriptPath $plScript -Placement "split-v"
        Wait-ContainerPort -Container $containerName -Port 8081 -ModuleName "PLACA"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLANIFICADOR..."

        $pnScript = New-ModuleLauncherScript `
            -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir `
            -ScriptName "launch_planificador.sh" -ScenarioTitle $Title -ModuleLabel "PLANIFICADOR (puerto 8080)" `
            -ColorCode "36" -CommandLine "/tp/planificador/bin/planificador `"$containerCfgDir/planificador.config`" `"$ScriptAsm`"" `
            -LogFileName "planificador.out" -StdinRedirect $planiStdin
        Write-Host "[3/4] Abriendo terminal de PLANIFICADOR..." -ForegroundColor Cyan
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $Title -ModuleLabel "PLANIFICADOR" -ContainerScriptPath $pnScript -Placement "left-split-h"
        Wait-ContainerPort -Container $containerName -Port 8080 -ModuleName "PLANIFICADOR"
        Invoke-HumanPause -Message "Esperando antes de iniciar CORE 1..."

        Start-VisualScenarioCores `
            -Container $containerName -WindowId $winId -Title $Title `
            -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir `
            -HostCoreCfgBase $corePaths.HostBase -ContainerCoreCfgBase $corePaths.ContainerBase `
            -NumCores $NumCores

        Write-Host ""
        Write-Host "Ejecutando en vivo (esperando $ExpectedExits Jobs finalizados o timeout ${TimeoutSec}s)..." -ForegroundColor White
        if ($Interactive -and $AutoLabels.Count -gt 0) {
            Write-Host "[MODO INTERACTIVO] Escribi las etiquetas directamente en el panel del PLANIFICADOR cuando te las pida." -ForegroundColor Yellow
        }

        Wait-VisualScenarioCompletion `
            -Container $containerName -HostLogDir $hostLogDir -PlaniStdin $planiStdin `
            -AutoLabels $AutoLabels -UseLabelFifo $useLabelFifo `
            -TimeoutSec $TimeoutSec -ExpectedExits $ExpectedExits | Out-Null

        Write-Host "Cerrando modulos ordenadamente (SIGTERM)..." -ForegroundColor Cyan
        Stop-ModulesGracefully -Container $containerName

        if ($PostStorageLs) {
            Invoke-PostStorageLsCheck `
                -Container $containerName -WindowId $winId -Title $Title `
                -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir `
                -ContainerCfgDir $containerCfgDir
        }

        $reportesPath = Join-Path $hostRuntimeDir "reportes.log"
        if (Test-Path $reportesPath) {
            Write-Host ""
            Write-Host "================ REPORTES.LOG ================" -ForegroundColor Green
            Get-Content $reportesPath
        }
        Write-Host ""
        Write-Host "Logs completos guardados en: $hostLogDir" -ForegroundColor Gray
    }
    finally {
        docker rm -f $containerName 2>$null | Out-Null
    }
}

function Invoke-VisualJournal {
    param(
        [string]$Mode,
        [string]$RuntimeSub,
        [string]$Trigger,
        [string]$VerifAsm
    )
    $title = "05_journal (Corte $Mode)"
    $containerName = "entrenados-live-$RuntimeSub"
    $winId = "entrenados-$RuntimeSub"
    $hostRuntimeDir = Join-Path $FinalTestHostRoot "runtime\$RuntimeSub"
    $hostLogDir = Join-Path $hostRuntimeDir "logs_headless"
    $containerRuntimeDir = "$FinalTestContainerRoot/runtime/$RuntimeSub"
    $containerLogDir = "$containerRuntimeDir/logs_headless"
    $containerCfgDir = "$FinalTestContainerRoot/escenarios/05_journal/configs/$Mode"
    $containerCoreCfg = "$FinalTestContainerRoot/escenarios/05_journal/configs/core-1.config"

    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host " MODO VISUAL EN VIVO: $title | Trigger: $Trigger" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan

    Start-LiveContainer -ContainerName $containerName
    try {
        docker exec $containerName bash -c "rm -rf '$containerRuntimeDir' && mkdir -p '$containerRuntimeDir/storage' '$containerLogDir'" | Out-Null

        # FASE 1: Ejecucion hasta trigger y kill -9 Storage
        $st1 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_st1.sh" -ScenarioTitle "$title F1" -ModuleLabel "STORAGE FASE 1" -ColorCode "35" -CommandLine "/tp/storage/bin/storage `"$containerCfgDir/storage.config`"" -LogFileName "st1.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F1" -ModuleLabel "STORAGE F1" -ContainerScriptPath $st1 -Placement "first"
        Wait-ContainerPort -Container $containerName -Port 8082 -ModuleName "STORAGE-1"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLACA (Fase 1)..."

        $pl1 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_pl1.sh" -ScenarioTitle "$title F1" -ModuleLabel "PLACA FASE 1" -ColorCode "33" -CommandLine "/tp/placa/bin/placa `"$containerCfgDir/placa.config`"" -LogFileName "pl1.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F1" -ModuleLabel "PLACA F1" -ContainerScriptPath $pl1 -Placement "split-v"
        Wait-ContainerPort -Container $containerName -Port 8081 -ModuleName "PLACA-1"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLANIFICADOR (Fase 1)..."

        $pn1 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_pn1.sh" -ScenarioTitle "$title F1" -ModuleLabel "PLANIFICADOR FASE 1" -ColorCode "36" -CommandLine "/tp/planificador/bin/planificador `"$containerCfgDir/planificador.config`" JOURNAL.asm" -LogFileName "pn1.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F1" -ModuleLabel "PLANIFICADOR F1" -ContainerScriptPath $pn1 -Placement "left-split-h"
        Wait-ContainerPort -Container $containerName -Port 8080 -ModuleName "PLANIFICADOR-1"
        Invoke-HumanPause -Message "Esperando antes de iniciar CORE 1 (Fase 1)..."

        $co1 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_co1.sh" -ScenarioTitle "$title F1" -ModuleLabel "CORE 1 FASE 1" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCoreCfg`" 1" -LogFileName "co1.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F1" -ModuleLabel "CORE 1 F1" -ContainerScriptPath $co1 -Placement "right-split-h"

        $hostSt1Out = Join-Path $hostLogDir "st1.out"
        $triggered = $false
        for ($i = 0; $i -lt 240; $i++) {
            if ((Test-Path $hostSt1Out) -and (Select-String -Path $hostSt1Out -Encoding UTF8 -SimpleMatch $Trigger -Quiet -ErrorAction SilentlyContinue)) {
                Write-Host "[Corte $Mode] Trigger '$Trigger' detectado -> enviando kill -9 a STORAGE!" -ForegroundColor Red
                docker exec $containerName bash -c "killall -9 storage 2>/dev/null || true" | Out-Null
                $triggered = $true
                break
            }
            Start-Sleep -Milliseconds 250
        }
        if (-not $triggered) {
            throw "ERROR: No se detecto el trigger '$Trigger' en Storage"
        }
        Start-Sleep -Seconds 1
        Stop-ModulesGracefully -Container $containerName
        Invoke-HumanPause -Message "Iniciando FASE 2 (Crash Recovery + $VerifAsm)..."

        # FASE 2: Crash Recovery + Verificacion
        $st2 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_st2.sh" -ScenarioTitle "$title RECOVERY" -ModuleLabel "STORAGE RECOVERY" -ColorCode "35" -CommandLine "/tp/storage/bin/storage `"$containerCfgDir/storage.config`"" -LogFileName "st2.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F2" -ModuleLabel "STORAGE RECOVERY" -ContainerScriptPath $st2 -Placement "new-tab"
        Wait-ContainerPort -Container $containerName -Port 8082 -ModuleName "STORAGE-2"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLACA (Fase 2)..."

        $pl2 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_pl2.sh" -ScenarioTitle "$title RECOVERY" -ModuleLabel "PLACA FASE 2" -ColorCode "33" -CommandLine "/tp/placa/bin/placa `"$containerCfgDir/placa.config`"" -LogFileName "pl2.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F2" -ModuleLabel "PLACA F2" -ContainerScriptPath $pl2 -Placement "split-v"
        Wait-ContainerPort -Container $containerName -Port 8081 -ModuleName "PLACA-2"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLANIFICADOR ($VerifAsm)..."

        $pn2 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_pn2.sh" -ScenarioTitle "$title RECOVERY" -ModuleLabel "PLANIFICADOR ($VerifAsm)" -ColorCode "36" -CommandLine "/tp/planificador/bin/planificador `"$containerCfgDir/planificador.config`" `"$VerifAsm`"" -LogFileName "pn2.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F2" -ModuleLabel "PLANIFICADOR F2" -ContainerScriptPath $pn2 -Placement "left-split-h"
        Wait-ContainerPort -Container $containerName -Port 8080 -ModuleName "PLANIFICADOR-2"
        Invoke-HumanPause -Message "Esperando antes de iniciar CORE 1 (Fase 2)..."

        $co2 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_co2.sh" -ScenarioTitle "$title RECOVERY" -ModuleLabel "CORE 1 FASE 2" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCoreCfg`" 1" -LogFileName "co2.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle "$title F2" -ModuleLabel "CORE 1 F2" -ContainerScriptPath $co2 -Placement "right-split-h"

        $hostPn2Out = Join-Path $hostLogDir "pn2.out"
        for ($i = 0; $i -lt 160; $i++) {
            if ((Test-Path $hostPn2Out) -and (Select-String -Path $hostPn2Out -Encoding UTF8 -Pattern "finalizó su ejecución" -Quiet -ErrorAction SilentlyContinue)) {
                Start-Sleep -Seconds 1
                break
            }
            Start-Sleep -Milliseconds 500
        }
        Stop-ModulesGracefully -Container $containerName

        $reportesPath = Join-Path $hostRuntimeDir "reportes.log"
        if (Test-Path $reportesPath) {
            Write-Host ""
            Write-Host "================ REPORTES.LOG ($title) ================" -ForegroundColor Green
            Get-Content $reportesPath
        }
        Write-Host "Logs completos guardados en: $hostLogDir" -ForegroundColor Gray
    }
    finally {
        docker rm -f $containerName 2>$null | Out-Null
    }
}

function Invoke-VisualEstabilidad {
    $title = "06_estabilidad"
    $runtimeSub = "06_estabilidad"
    $containerName = "entrenados-live-$runtimeSub"
    $winId = "entrenados-$runtimeSub"
    $hostRuntimeDir = Join-Path $FinalTestHostRoot "runtime\$runtimeSub"
    $hostLogDir = Join-Path $hostRuntimeDir "logs_headless"
    $containerRuntimeDir = "$FinalTestContainerRoot/runtime/$runtimeSub"
    $containerLogDir = "$containerRuntimeDir/logs_headless"
    $containerCfgDir = "$FinalTestContainerRoot/escenarios/06_estabilidad/configs"

    Write-Host "============================================================" -ForegroundColor Cyan
    Write-Host " MODO VISUAL EN VIVO: 06_estabilidad (Dinamica de 4 Cores)" -ForegroundColor Cyan
    Write-Host "============================================================" -ForegroundColor Cyan

    Start-LiveContainer -ContainerName $containerName
    try {
        docker exec $containerName bash -c "rm -rf '$containerRuntimeDir' && mkdir -p '$containerRuntimeDir/storage' '$containerLogDir'" | Out-Null
        $plFifo = "$containerLogDir/placa.in"
        $stFifo = "$containerLogDir/storage.in"
        docker exec $containerName bash -c "mkfifo '$plFifo' '$stFifo' && (sleep 700 > '$stFifo') & (sleep 700 > '$plFifo') &" | Out-Null

        $stScript = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_storage.sh" -ScenarioTitle $title -ModuleLabel "STORAGE" -ColorCode "35" -CommandLine "/tp/storage/bin/storage `"$containerCfgDir/storage.config`"" -LogFileName "storage.out" -StdinRedirect $stFifo
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "STORAGE" -ContainerScriptPath $stScript -Placement "first"
        Wait-ContainerPort -Container $containerName -Port 8082 -ModuleName "STORAGE"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLACA..."

        $plScript = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_placa.sh" -ScenarioTitle $title -ModuleLabel "PLACA" -ColorCode "33" -CommandLine "/tp/placa/bin/placa `"$containerCfgDir/placa.config`"" -LogFileName "placa.out" -StdinRedirect $plFifo
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "PLACA" -ContainerScriptPath $plScript -Placement "split-v"
        Wait-ContainerPort -Container $containerName -Port 8081 -ModuleName "PLACA"
        Invoke-HumanPause -Message "Esperando antes de iniciar PLANIFICADOR..."

        $pnScript = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_planificador.sh" -ScenarioTitle $title -ModuleLabel "PLANIFICADOR" -ColorCode "36" -CommandLine "/tp/planificador/bin/planificador `"$containerCfgDir/planificador.config`" ESTABILIDAD.asm" -LogFileName "planificador.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "PLANIFICADOR" -ContainerScriptPath $pnScript -Placement "left-split-h"
        Wait-ContainerPort -Container $containerName -Port 8080 -ModuleName "PLANIFICADOR"
        Invoke-HumanPause -Message "Esperando antes de iniciar CORE 1..."

        $c1 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_core_1.sh" -ScenarioTitle $title -ModuleLabel "CORE 1" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCfgDir/core-1.config`" 1" -LogFileName "core_1.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "CORE 1" -ContainerScriptPath $c1 -Placement "right-split-h"
        Invoke-HumanPause -Message "Esperando antes de iniciar CORE 2..."

        $c2 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_core_2.sh" -ScenarioTitle $title -ModuleLabel "CORE 2" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCfgDir/core-2.config`" 2" -LogFileName "core_2.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "CORE 2" -ContainerScriptPath $c2 -Placement "split-v"

        Start-Sleep -Seconds 3
        Write-Host "[Dinamica] Conectando CORE 3 en caliente..." -ForegroundColor Yellow
        $c3 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_core_3.sh" -ScenarioTitle $title -ModuleLabel "CORE 3" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCfgDir/core-3.config`" 3" -LogFileName "core_3.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "CORE 3" -ContainerScriptPath $c3 -Placement "new-tab"

        Start-Sleep -Seconds 3
        Write-Host "[Dinamica] Matando CORE 2 con kill -9..." -ForegroundColor Red
        docker exec $containerName bash -c "pkill -9 -f '/tp/core/bin/core .* 2$' 2>/dev/null || true" | Out-Null

        Start-Sleep -Seconds 3
        Write-Host "[Dinamica] Reconectando CORE 2 y levantando CORE 4..." -ForegroundColor Yellow
        $c2r = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_core_2_reconnect.sh" -ScenarioTitle $title -ModuleLabel "CORE 2 (RECONECTADO)" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCfgDir/core-2.config`" 2" -LogFileName "core_2_reconnect.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "CORE 2 (RECON)" -ContainerScriptPath $c2r -Placement "split-v"
        Invoke-HumanPause -Message "Esperando antes de levantar CORE 4..."

        $c4 = New-ModuleLauncherScript -HostLogDir $hostLogDir -ContainerLogDir $containerLogDir -ScriptName "launch_core_4.sh" -ScenarioTitle $title -ModuleLabel "CORE 4" -ColorCode "32" -CommandLine "/tp/core/bin/core `"$containerCfgDir/core-4.config`" 4" -LogFileName "core_4.out"
        Open-ModuleTerminal -Container $containerName -WindowId $winId -ScenarioTitle $title -ModuleLabel "CORE 4" -ContainerScriptPath $c4 -Placement "split-h"

        $elapsed = 0
        $lastFinished = -1
        $hostPlaniOut = Join-Path $hostLogDir "planificador.out"
        while ($elapsed -lt 660) {
            $finished = 0
            if (Test-Path $hostPlaniOut) {
                $m = Select-String -Path $hostPlaniOut -Encoding UTF8 -Pattern "finalizó su ejecución" -ErrorAction SilentlyContinue
                $finished = if ($m) { @($m).Count } else { 0 }
            }
            if ($finished -ne $lastFinished) {
                Write-Host "  Progreso: $finished/13 Jobs finalizados (${elapsed}s)" -ForegroundColor Gray
                $lastFinished = $finished
            }
            if ($finished -ge 13) {
                Write-Host "Completado: $finished/13 Jobs finalizados en ${elapsed}s." -ForegroundColor Green
                break
            }
            Start-Sleep -Seconds 1
            $elapsed++
        }

        Write-Host "Ejecutando INFO y TLS en Placa, y LS en Storage..." -ForegroundColor Cyan
        docker exec $containerName bash -c "echo INFO > '$plFifo'; sleep 0.5; echo TLS > '$plFifo'; echo LS > '$stFifo'" | Out-Null
        Start-Sleep -Seconds 2
        Stop-ModulesGracefully -Container $containerName

        $reportesPath = Join-Path $hostRuntimeDir "reportes.log"
        if (Test-Path $reportesPath) {
            Write-Host ""
            Write-Host "================ REPORTES.LOG (06_estabilidad) ================" -ForegroundColor Green
            Get-Content $reportesPath
        }
        Write-Host "Logs completos guardados en: $hostLogDir" -ForegroundColor Gray
    }
    finally {
        docker rm -f $containerName 2>$null | Out-Null
    }
}

switch ($Action) {
    "plani_fifo" {
        Invoke-VisualScenario -Title "01_planificacion (FIFO)" -RuntimeSub "01_planificacion_fifo" -CfgRelPath "escenarios/01_planificacion/configs/FIFO" -ScriptAsm "PLANIFICACION.asm" -NumCores 1 -TimeoutSec 180 -ExpectedExits 4
    }
    "plani_rr" {
        Invoke-VisualScenario -Title "01_planificacion (RR)" -RuntimeSub "01_planificacion_rr" -CfgRelPath "escenarios/01_planificacion/configs/RR" -ScriptAsm "PLANIFICACION.asm" -NumCores 1 -TimeoutSec 180 -ExpectedExits 4
    }
    "plani_hrrn" {
        Invoke-VisualScenario -Title "01_planificacion (HRRN)" -RuntimeSub "01_planificacion_hrrn" -CfgRelPath "escenarios/01_planificacion/configs/HRRN" -ScriptAsm "PLANIFICACION.asm" -NumCores 1 -TimeoutSec 180 -ExpectedExits 4
    }
    "memoria_lru" {
        Invoke-VisualScenario -Title "02_memoria (LRU)" -RuntimeSub "02_memoria_lru" -CfgRelPath "escenarios/02_memoria/configs/LRU" -ScriptAsm "MEMORIA.asm" -NumCores 2 -TimeoutSec 300 -ExpectedExits 3
    }
    "memoria_clockm" {
        Invoke-VisualScenario -Title "02_memoria (CLOCK-M)" -RuntimeSub "02_memoria_clockm" -CfgRelPath "escenarios/02_memoria/configs/CLOCK-M" -ScriptAsm "MEMORIA.asm" -NumCores 2 -TimeoutSec 300 -ExpectedExits 3
    }
    "servicios" {
        Invoke-VisualScenario -Title "03_servicios" -RuntimeSub "03_servicios" -CfgRelPath "escenarios/03_servicios/configs" -ScriptAsm "SERVICIOS.asm" -NumCores 2 -TimeoutSec 180 -ExpectedExits 4 -AutoLabels @("PERRO001", "GATO0002", "LORO0003")
    }
    "storage_checkpoints" {
        Invoke-VisualScenario -Title "04_storage (Checkpoints)" -RuntimeSub "04_storage_checkpoints" -CfgRelPath "escenarios/04_storage/configs/checkpoints" -ScriptAsm "ST_ENTRENAR.asm" -NumCores 1 -TimeoutSec 260 -ExpectedExits 3 -PostStorageLs
    }
    "storage_fs_lleno" {
        Invoke-VisualScenario -Title "04_storage (FS Lleno)" -RuntimeSub "04_storage_fs_lleno" -CfgRelPath "escenarios/04_storage/configs/fs_lleno" -ScriptAsm "FS_A.asm" -NumCores 1 -TimeoutSec 120 -ExpectedExits 3
    }
    "journal_a" {
        Invoke-VisualJournal -Mode "A" -RuntimeSub "05_journal_a" -Trigger "Asiento: 2 - Modificacion" -VerifAsm "JOURNAL_VERIFICAR_A.asm"
    }
    "journal_b" {
        Invoke-VisualJournal -Mode "B" -RuntimeSub "05_journal_b" -Trigger "asiento: 2: - COMMIT" -VerifAsm "JOURNAL_VERIFICAR_B.asm"
    }
    "estabilidad" {
        Invoke-VisualEstabilidad
    }
    default {
        Write-Host "Escenario visual no reconocido: $Action" -ForegroundColor Red
        exit 1
    }
}
