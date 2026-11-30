param(
    [string]$Executable = (Join-Path $PSScriptRoot "..\build\json-mini.exe")
)

$ErrorActionPreference = "Stop"

function Assert-True {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) {
        throw "FAIL: $Message"
    }
}

$tempFile = [System.IO.Path]::GetTempFileName()
try {
    [System.IO.File]::WriteAllText(
        $tempFile,
        '{"a/b":[10,20],"name":"json-mini"}',
        (New-Object System.Text.UTF8Encoding($false))
    )

    $result = & $Executable --pointer "/a~1b/1" --file $tempFile
    Assert-True ($LASTEXITCODE -eq 0) "pointer command succeeds"
    Assert-True (($result | Out-String).Trim() -eq "20") "pointer selects array value"

    $result = & $Executable --pretty --file $tempFile
    Assert-True ($LASTEXITCODE -eq 0) "pretty command succeeds"
    Assert-True (($result | Out-String) -match '"name": "json-mini"') "pretty output is formatted"

    $ErrorActionPreference = "Continue"
    $null = & $Executable --pointer "/missing" --file $tempFile 2>$null
    $exitCode = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    Assert-True ($exitCode -eq 1) "missing pointer returns parse/runtime exit code"

    [System.IO.File]::WriteAllText(
        $tempFile,
        '{"a":',
        (New-Object System.Text.UTF8Encoding($false))
    )
    $ErrorActionPreference = "Continue"
    $null = & $Executable --validate --file $tempFile 2>$null
    $exitCode = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    Assert-True ($exitCode -eq 1) "invalid JSON returns parse/runtime exit code"
} finally {
    Remove-Item $tempFile -Force
}

$result = & $Executable --validate --file (Join-Path $PSScriptRoot "..\samples\example.json")
Assert-True ($LASTEXITCODE -eq 0) "file validation succeeds"
Assert-True (($result | Out-String).Length -eq 0) "validate produces no output"

$ErrorActionPreference = "Continue"
$null = & $Executable --unknown 2>$null
$exitCode = $LASTEXITCODE
$ErrorActionPreference = "Stop"
Assert-True ($exitCode -eq 2) "unknown option returns usage exit code"

Write-Host "test_cli: ok"
