$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
python -m venv .venv
& .\.venv\Scripts\python.exe -m pip install -r requirements.txt pyinstaller==6.19.0
if ($LASTEXITCODE -ne 0) { throw 'Dependency installation failed' }
& .\.venv\Scripts\python.exe -m unittest -v
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }
& .\.venv\Scripts\python.exe -m PyInstaller --noconfirm --clean --windowed --onedir --name qDbruce --add-data 'assets;assets' --add-data 'LICENSE;.' --add-data 'licenses;licenses' --add-data 'THIRD-PARTY-NOTICES.md;.' main.py
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
Copy-Item -LiteralPath README.md -Destination dist/qDbruce/README.md
Copy-Item -LiteralPath LICENSE -Destination dist/qDbruce/LICENSE
Copy-Item -LiteralPath THIRD-PARTY-NOTICES.md -Destination dist/qDbruce/THIRD-PARTY-NOTICES.md
Copy-Item -LiteralPath licenses -Destination dist/qDbruce/licenses -Recurse -Force
Write-Output 'Run dist/qDbruce/qDbruce.exe. Keep the _internal folder beside it.'
