param(
    [string]$PmlExePath = "G:\\Project\\PML\\build\\debug\\src\\pml\\cli\\Debug\\pml.exe",
    [string]$OutputDir = "G:\\Project\\PML\\pml-vscode"
)

# Copy the new pml.exe to pml-bin directory
$Source = $PmlExePath
$TargetDir = Join-Path $OutputDir "pml-bin"
$TargetFile = Join-Path $TargetDir "pml.exe"

Write-Host "Copying pml.exe to pml-bin directory..." -ForegroundColor Cyan
Write-Host "Source: $Source" -ForegroundColor Yellow
Write-Host "Target: $TargetFile" -ForegroundColor Yellow

# Ensure target directory exists
if (-not (Test-Path $TargetDir)) {
    New-Item -ItemType Directory -Path $TargetDir -Force | Out-Null
    Write-Host "Created directory: $TargetDir" -ForegroundColor Green
}

# Verify source exists
if (-not (Test-Path $Source -PathType Leaf)) {
    Write-Error "Source file not found: $Source"
    exit 1
}

# Copy the file
Copy-Item -Path $Source -Destination $TargetFile -Force
Write-Host "Successfully copied pml.exe to pml-bin directory" -ForegroundColor Green

# Show file size comparison
if (Test-Path $TargetFile) {
    $TargetSize = (Get-Item $TargetFile).Length / 1MB
    Write-Host "Target file size: $([math]::Round($TargetSize, 2)) MB" -ForegroundColor Green

    # Check if there are any existing older pml.exe files
    $ExistingFiles = Get-ChildItem -Path $TargetDir -Filter "*.exe" -File
    if ($ExistingFiles.Count -gt 1) {
        Write-Host "Warning: Multiple .exe files found in pml-bin:" -ForegroundColor Yellow
        $ExistingFiles | ForEach-Object { Write-Host "  - $($_.Name) ($([math]::Round($_.Length / 1MB, 2)) MB)" -ForegroundColor Gray }
    }
}

# Verify the file is executable
if (Test-Path $TargetFile) {
    $FileInfo = Get-Item $TargetFile
    Write-Host "File details:" -ForegroundColor Gray
    Write-Host "  - Size: $([math]::Round($FileInfo.Length / 1MB, 2)) MB" -ForegroundColor Gray
    Write-Host "  - Modified: $($FileInfo.LastWriteTime)" -ForegroundColor Gray
    Write-Host "  - Attributes: $($FileInfo.Attributes)" -ForegroundColor Gray
}

Write-Host "`npml-vscode extension is ready for packaging!" -ForegroundColor Green
Write-Host "Next steps:" -ForegroundColor Cyan
Write-Host "  1. Run 'npm run compile' in pml-vscode directory to compile TypeScript" -ForegroundColor DarkCyan
Write-Host "  2. Run 'vsce package' to create the .vsix file" -ForegroundColor DarkCyan
Write-Host "  3. Update CHANGELOG.md or release notes as needed" -ForegroundColor DarkCyan
Write-Host "  4. Upload the .vsix file to GitHub Releases" -ForegroundColor DarkCyan