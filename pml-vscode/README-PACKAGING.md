This file is used to deploy the VSCode extension with updated PML binary.

Usage:
  powershell -ExecutionPolicy Bypass -File copy-pml-bin.ps1

This script:
1. Copies the latest pml.exe from the build directory to the pml-vscode/pml-bin directory
2. Verifies the copy was successful
3. Shows file size information

Key benefits:
- Ensures the extension uses the latest PML binary with Unicode support
- Handles version upgrades (including the 2.65x size increase from 4.91MB to 13.01MB)
- Provides clear status messages for deployment
- Includes error handling for file operations

The new pml.exe includes full UTF-8 support from commit 3909e8b (fix unicode)
and updated examples from commit 1a25ec4 (docs examples with Unicode).