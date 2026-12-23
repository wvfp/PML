# Build a self-contained VSCode extension (.vsix).
#
# Steps: release build -> stage pml.exe + MSVC runtime + stdlib/ + schemas/
#        -> compile TypeScript -> vsce package
#
# Usage (from repo root or anywhere):
#   pwsh -File tools/prepare-vsix.ps1
#   pwsh -File tools/prepare-vsix.ps1 -SkipBuild     # reuse existing release exe
#   pwsh -File tools/prepare-vsix.ps1 -Jobs 8

param(
    [switch]$SkipBuild,
    [int]$Jobs = 6
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$ext  = Join-Path $root 'pml-vscode'
$bin  = Join-Path $ext 'pml-bin'

function Step($msg) { Write-Host "==> $msg" -ForegroundColor Cyan }

# ── 1. Release build ──────────────────────────────────────────────────────────
$exe = Join-Path $root 'build\release\src\pml\cli\Release\pml.exe'
if (-not $SkipBuild) {
    if (-not (Test-Path (Join-Path $root 'build\release\CMakeCache.txt'))) {
        Step 'Configure release preset'
        cmake --preset release | Out-Null
        if ($LASTEXITCODE -ne 0) { throw 'cmake --preset release failed' }
    }
    Step "Build pml (Release, /m:$Jobs)"
    cmake --build (Join-Path $root 'build\release') --config Release --target pml -- "/m:$Jobs"
    if ($LASTEXITCODE -ne 0) { throw 'release build failed' }
}
if (-not (Test-Path $exe)) { throw "release pml.exe not found: $exe" }

# ── 2. Stage binary + runtime DLLs ────────────────────────────────────────────
Step 'Stage pml.exe'
New-Item -ItemType Directory -Force -Path $bin | Out-Null
Copy-Item $exe (Join-Path $bin 'pml.exe') -Force

$dlls = 'MSVCP140.dll', 'VCRUNTIME140.dll', 'VCRUNTIME140_1.dll'
foreach ($dll in $dlls) {
    $dst = Join-Path $bin $dll
    if (Test-Path $dst) { continue }
    $src = Join-Path $env:SystemRoot "System32\$dll"
    if (Test-Path $src) {
        Copy-Item $src $dst -Force
        Write-Host "    $dll <- System32"
    } else {
        Write-Warning "$dll not found; install the VC++ redistributable on the target machine"
    }
}

# ── 3. Stage stdlib + schemas ────────────────────────────────────────────────
Step 'Stage stdlib/ (templates the binary resolves relative to itself)'
$stdlibDst = Join-Path $bin 'stdlib'
if (Test-Path $stdlibDst) { Remove-Item $stdlibDst -Recurse -Force }
Copy-Item (Join-Path $root 'stdlib') $stdlibDst -Recurse

Step 'Stage schemas/'
$schemaDst = Join-Path $ext 'schemas'
if (Test-Path $schemaDst) { Remove-Item $schemaDst -Recurse -Force }
Copy-Item (Join-Path $root 'schemas') $schemaDst -Recurse

# ── 4. Compile TypeScript ────────────────────────────────────────────────────
Step 'Compile extension'
Push-Location $ext
try {
    npx tsc -p ./tsconfig.json
    if ($LASTEXITCODE -ne 0) { throw 'tsc failed' }

    # ── 5. Package ───────────────────────────────────────────────────────────
    $version = (Get-Content (Join-Path $ext 'package.json') -Raw | ConvertFrom-Json).version
    $out = Join-Path $ext "pml-vscode-$version.vsix"
    Step "Package $version"
    npx vsce package --out $out
    if ($LASTEXITCODE -ne 0) { throw 'vsce package failed' }
} finally {
    Pop-Location
}

# ── 6. Verify payload ────────────────────────────────────────────────────────
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($out)
try {
    $names = $zip.Entries | ForEach-Object { $_.FullName }
} finally { $zip.Dispose() }

$required = @(
    'extension/pml-bin/pml.exe',
    'extension/pml-bin/stdlib/assets/icon.item.template.json',
    'extension/pml-bin/stdlib/assets/prop/object.pml',
    'extension/schemas/pml.project.schema.json'
)
$missing = $required | Where-Object { $names -notcontains $_ }
if ($missing) { throw "vsix is missing: $($missing -join ', ')" }

$sizeMb = [math]::Round((Get-Item $out).Length / 1MB, 2)
Write-Host ''
Write-Host "OK  $out  ($sizeMb MB, $($names.Count) entries)" -ForegroundColor Green
Write-Host "    pml.exe      $([math]::Round((Get-Item (Join-Path $bin 'pml.exe')).Length / 1MB, 2)) MB"
Write-Host "    stdlib files $((Get-ChildItem $stdlibDst -Recurse -File).Count)"