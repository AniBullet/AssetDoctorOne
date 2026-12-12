# AssetDoctorOne: the daily development loop on Windows.
#
#   .\Dev.ps1 link  -Project D:\Proj\Proj.uproject              link the plugin into the project's Plugins folder (no copying)
#   .\Dev.ps1 build -Project D:\Proj\Proj.uproject              compile the project's editor with the plugin
#   .\Dev.ps1 test  -Project D:\Proj\Proj.uproject              run the plugin's automation tests headless
#   .\Dev.ps1 scan  -Project D:\Proj\Proj.uproject -Folder /Game/Env [-Deep]   run the command line check, write JSON
#   .\Dev.ps1 smoke -Project D:\Proj\Proj.uproject              end-to-end check: create wrong assets, scan, fix, verify, clean up
#   .\Dev.ps1 shot  -Project D:\Proj\Proj.uproject              screenshots of the rules page, Chinese and English, into Saved\UiShot
#   .\Dev.ps1 open  -Project D:\Proj\Proj.uproject              start the editor with verbose plugin logging
#   .\Dev.ps1 log   -Project D:\Proj\Proj.uproject              print the plugin's lines from the last editor log
#   .\Dev.ps1 core                                              host tests of the pure C++ core (needs g++ or WSL)
#
# -Project is remembered in .dev-project after the first use. -Engine 5.7 overrides the version in the .uproject.

param(
    [Parameter(Position = 0)][ValidateSet("link", "build", "test", "scan", "smoke", "shot", "open", "log", "core")][string]$Command = "build",
    [string]$Project,
    [string]$Engine,
    [string]$Folder = "/Game",
    [switch]$Deep
)

$ErrorActionPreference = "Stop"
$PluginName = "AssetDoctorOne"
$Root = $PSScriptRoot
$Remembered = Join-Path $Root ".dev-project"

function Stop-WithMessage([string]$Message) {
    Write-Host $Message -ForegroundColor Red
    exit 1
}

if ($Command -eq "core") {
    if (Get-Command bash -ErrorAction SilentlyContinue) { & bash (Join-Path $Root "Tests/run.sh"); exit $LASTEXITCODE }
    Stop-WithMessage "bash not found. Install Git for Windows or WSL, or let CI run the core tests."
}

if (-not $Project -and (Test-Path $Remembered)) { $Project = (Get-Content $Remembered -Raw).Trim() }
if (-not $Project -or -not (Test-Path $Project)) { Stop-WithMessage "Pass -Project <path to .uproject> (remembered afterwards)." }
$Project = (Resolve-Path $Project).Path
Set-Content -Path $Remembered -Value $Project -Encoding UTF8
$ProjectDir = Split-Path $Project -Parent
$ProjectName = [System.IO.Path]::GetFileNameWithoutExtension($Project)

function Get-EngineDir {
    $Association = if ($Engine) { $Engine } else { (Get-Content $Project -Raw | ConvertFrom-Json).EngineAssociation }
    # Launcher installs are registered by version, source builds by GUID.
    $Dir = (Get-ItemProperty "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -ErrorAction SilentlyContinue).InstalledDirectory
    if (-not $Dir) { $Dir = (Get-ItemProperty "HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds" -ErrorAction SilentlyContinue).$Association }
    if (-not $Dir -or -not (Test-Path $Dir)) { Stop-WithMessage "Unreal Engine '$Association' not found. Pass -Engine 5.7 (an installed version)." }
    return $Dir
}

function Get-EditorCmd {
    return Join-Path (Get-EngineDir) "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
}

function Show-PluginLog {
    $Log = Join-Path $ProjectDir "Saved\Logs\$ProjectName.log"
    if (-not (Test-Path $Log)) { Stop-WithMessage "No log at $Log" }
    Select-String -Path $Log -Pattern "LogAssetDoctor|AssetDoctorOne|Error:|Ensure condition failed" | ForEach-Object { $_.Line }
}

switch ($Command) {
    "link" {
        $Target = Join-Path $ProjectDir "Plugins\$PluginName"
        New-Item -ItemType Directory -Path (Split-Path $Target -Parent) -Force | Out-Null
        if (Test-Path $Target) { Stop-WithMessage "$Target already exists. Remove it first if it is an old copy." }
        # A junction needs no admin rights; edits in this repository are live in the project.
        New-Item -ItemType Junction -Path $Target -Target (Join-Path $Root $PluginName) | Out-Null
        Write-Host "Linked $Target -> $(Join-Path $Root $PluginName)" -ForegroundColor Green
    }
    "build" {
        $Build = Join-Path (Get-EngineDir) "Engine\Build\BatchFiles\Build.bat"
        & $Build "${ProjectName}Editor" Win64 Development "-Project=$Project" -WaitMutex
        if ($LASTEXITCODE -ne 0) { Stop-WithMessage "Build failed. The first error above is the one to fix; later ones often follow from it. (A Blueprint-only project has no editor target: add any C++ class to it once.)" }
        Write-Host "Build OK" -ForegroundColor Green
    }
    "test" {
        $Report = Join-Path $ProjectDir "Saved\AssetDoctorOne\TestReport"
        & (Get-EditorCmd) $Project "-ExecCmds=Automation RunTests $PluginName; Quit" "-ReportExportPath=$Report" -unattended -nopause -nosplash -nullrhi -log | Out-Null
        $Index = Join-Path $Report "index.json"
        if (-not (Test-Path $Index)) { Show-PluginLog; Stop-WithMessage "No test report was written. See the log lines above." }
        $Result = Get-Content $Index -Raw -Encoding UTF8 | ConvertFrom-Json
        Write-Host "Tests: $($Result.succeeded) passed, $($Result.failed) failed" -ForegroundColor $(if ($Result.failed -eq 0) { "Green" } else { "Red" })
        foreach ($Test in $Result.tests | Where-Object { $_.state -ne "Success" }) {
            Write-Host "  $($Test.fullTestPath)" -ForegroundColor Red
            $Test.entries | Where-Object { $_.event.type -eq "Error" } | ForEach-Object { Write-Host "    $($_.event.message)" -ForegroundColor Yellow }
        }
        if ($Result.failed -ne 0) { exit 1 }
    }
    "scan" {
        $Json = Join-Path $ProjectDir "Saved\AssetDoctorOne\Report.json"
        $Arguments = @($Project, "-run=AssetDoctor", $Folder, "-Json=$Json", "-FailOn=none", "-unattended", "-nopause", "-nosplash", "-nullrhi")
        if ($Deep) { $Arguments += "-Deep" }
        & (Get-EditorCmd) @Arguments | Select-String -Pattern "Asset Doctor|LogAssetDoctor" | ForEach-Object { $_.Line }
        Write-Host "JSON: $Json" -ForegroundColor Cyan
    }
    "smoke" {
        # Needs the project's Python Editor Script Plugin (on by default). Creates and deletes /Game/_AssetDoctorSmoke.
        $Script = Join-Path $Root "Tools\smoke_test.py"
        $Lines = & (Get-EditorCmd) $Project "-run=pythonscript" "-script=$Script" "-unattended" "-nopause" "-nosplash" "-nullrhi" |
            Select-String -Pattern "\[smoke\]" | ForEach-Object { $_.Line }
        $Lines | ForEach-Object { Write-Host $_ -ForegroundColor $(if ($_ -match "FAIL") { "Red" } else { "Gray" }) }
        if (-not ($Lines -match "\[smoke\] PASSED")) { Stop-WithMessage "Smoke test did not pass. If there is no [smoke] output at all, run .\Dev.ps1 log." }
        Write-Host "Smoke test passed." -ForegroundColor Green
    }
    "shot" {
        # Drawn offscreen with a real renderer (no window opens); under -nullrhi the test skips itself.
        $Out = Join-Path $ProjectDir "Saved\UiShot"
        $Report = Join-Path $ProjectDir "Saved\AssetDoctorOne\ShotReport"
        if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }
        New-Item -ItemType Directory -Path $Out -Force | Out-Null
        & (Get-EditorCmd) $Project "-ExecCmds=Automation RunTests $PluginName.UiShot; Quit" "-ReportExportPath=$Report" "-UiShotDir=$Out" -RenderOffscreen -unattended -nopause -nosplash -log | Out-Null
        $Index = Join-Path $Report "index.json"
        if (-not (Test-Path $Index)) { Show-PluginLog; Stop-WithMessage "No test report was written. See the log lines above." }
        $Result = Get-Content $Index -Raw -Encoding UTF8 | ConvertFrom-Json
        foreach ($Test in $Result.tests) {
            $Test.entries | Where-Object { $_.event.type -eq "Error" } | ForEach-Object { Write-Host "  $($_.event.message)" -ForegroundColor Yellow }
            $Test.entries | Where-Object { $_.event.message -match "\[uishot\] (background|skipped)" } | ForEach-Object { Write-Host "  $($_.event.message)" }
        }
        $Pngs = @(Get-ChildItem $Out -Filter *.png)
        Write-Host "$($Pngs.Count) screenshots in $Out (zh_* and en_*, each with a .txt of its texts)" -ForegroundColor $(if ($Result.failed -eq 0 -and $Pngs.Count -gt 0) { "Green" } else { "Red" })
        if ($Result.failed -ne 0 -or $Pngs.Count -eq 0) { exit 1 }
    }
    "open" {
        $Editor = Join-Path (Get-EngineDir) "Engine\Binaries\Win64\UnrealEditor.exe"
        Start-Process $Editor -ArgumentList "`"$Project`"", "-LogCmds=`"LogAssetDoctor Verbose`""
    }
    "log" { Show-PluginLog }
}
exit 0
