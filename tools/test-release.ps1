$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    & '.\core_tests.exe'
    if($LASTEXITCODE -ne 0) { throw 'Core tests failed' }
    & '.\native_load_test.exe' (Join-Path $PSScriptRoot '..\bin\neko\plugins\l4n_srcstats.dll')
    if($LASTEXITCODE -ne 0) { throw 'Native DLL load test failed' }
    & '.\native_eight_tests.exe'
    if($LASTEXITCODE -ne 0) { throw 'Native eight-player adapter tests failed' }
    Write-Output 'All SrcStats tests passed.'
} finally { Pop-Location }
