# Build the one-file Windows installer: installer\dist\NBT-AndroidAuto-Installer.exe
# Needs: python installer\make_payload.py run first (installer\payload\manifest.json), a venv with pyinstaller + paramiko:
#   python -m venv build\installer-venv; build\installer-venv\Scripts\python -m pip install pyinstaller "paramiko>=3.4,<4"
param([string]$Python = "$PSScriptRoot\..\build\installer-venv\Scripts\python.exe")
$ErrorActionPreference = 'Stop'
if (-not (Test-Path "$PSScriptRoot\payload\manifest.json")) { throw 'payload missing: run python installer\make_payload.py' }
Push-Location $PSScriptRoot
try {
    # Python 3.15 ships abi3t-compat\python3t.dll for abi3t wheels (cryptography/bcrypt, needed by paramiko);
    # PyInstaller does not search abi3t-compat automatically, so include it when present.
    $extra = @()
    $basePrefix = & $Python -c "import sys; print(sys.base_prefix)"
    $py3t = Join-Path $basePrefix 'abi3t-compat\python3t.dll'
    if (Test-Path $py3t) { $extra += @('--add-binary', "$py3t;.") }
    if (Test-Path "$PSScriptRoot\..\local\nbt_ssh_open.py") {
        $extra += @(
            '--add-data', "$PSScriptRoot\..\local\nbt_ssh_open.py;.",
            '--hidden-import', 'uuid',
            '--hidden-import', 'dataclasses',
            '--hidden-import', 'ipaddress',
            '--hidden-import', 'logging',
            '--hidden-import', 'math',
            '--hidden-import', 'datetime'
        )
    }
    & $Python -m PyInstaller --noconfirm --clean --onefile --windowed --name NBT-AndroidAuto-Installer `
        --add-data "$PSScriptRoot\payload;payload" @extra --distpath dist --workpath build --specpath build "$PSScriptRoot\nbt_aa_installer.py"
    if ($LASTEXITCODE -ne 0) { throw 'PyInstaller failed' }
    Get-Item dist\NBT-AndroidAuto-Installer.exe | Select-Object Name, Length
} finally { Pop-Location }
