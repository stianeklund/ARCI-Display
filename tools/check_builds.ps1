# Builds the firmware for both boards, and for the P4 also with the client of a radio unit: without it none of the
# sound and waterfall code is compiled. One after the other because they share managed_components.
# Run it in an ESP-IDF PowerShell before a commit that touches code both boards use:
#   tools/check_builds.ps1
# The build folders are build_check_s3, build_check_p4 and build_check_client, so your own build and sdkconfig stay as
# they are.

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
if (-not $env:IDF_PATH) { throw 'Start this in an ESP-IDF PowerShell: IDF_PATH is not set' }

$root = Split-Path $PSScriptRoot
$failed = $false
$lockFiles = Join-Path $root 'dependencies.lock.*'
$locksBefore = (Get-FileHash $lockFiles).Hash

function Invoke-Idf($board, $folder, $command, $log) {
    idf.py -C $root -B $folder "-DIDF_TARGET=$($board.chip)" "-DSDKCONFIG=$folder/sdkconfig" `
        "-DSDKCONFIG_DEFAULTS=$($board.defaults)" $command *>> $log
    return $LASTEXITCODE -eq 0
}

foreach ($board in @{ name = 's3'; chip = 'esp32s3'; defaults = 'sdkconfig.defaults' },
    @{ name = 'p4'; chip = 'esp32p4'; defaults = 'sdkconfig.defaults' },
    @{ name = 'client'; chip = 'esp32p4'; defaults = 'sdkconfig.defaults;sdkconfig.client' }) {
    $folder = Join-Path $root "build_check_$($board.name)"
    New-Item -ItemType Directory -Force $folder | Out-Null
    $log = Join-Path $folder 'check.log'
    Remove-Item $log -ErrorAction SilentlyContinue

    # Configuring fetches the components, and the P4 needs one of them patched before it compiles
    $ok = Invoke-Idf $board $folder 'reconfigure' $log
    if ($ok -and $board.chip -eq 'esp32p4') {
        python (Join-Path $root 'patches/apply_patches.py') *>> $log
        $ok = $LASTEXITCODE -eq 0
    }
    if ($ok) { $ok = Invoke-Idf $board $folder 'build' $log }

    if ($ok) {
        $size = (Get-Item (Join-Path $folder 'ARCI-Display.bin')).Length
        Write-Output "$($board.name): OK, $size bytes"
    } else {
        $failed = $true
        Write-Output "$($board.name): FAILED, see $log"
        Select-String $log -Pattern 'error:|CMake Error|undefined reference' | Select-Object -First 10 | ForEach-Object Line
    }
}

if (Compare-Object $locksBefore (Get-FileHash $lockFiles).Hash) {
    Write-Output 'A lock file changed. Commit it if you changed main/idf_component.yml, otherwise find out why.'
}
if ($failed) { exit 1 }
