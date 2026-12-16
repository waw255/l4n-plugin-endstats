$ErrorActionPreference='Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    & '.\core_tests.exe'
    if($LASTEXITCODE -ne 0) { throw 'Core tests failed' }
    & '.\native_load_test.exe' (Join-Path $PSScriptRoot '..\client\bin\neko\plugins\l4n_srcstats.dll')
    if($LASTEXITCODE -ne 0) { throw 'Native DLL load test failed' }
    & '.\native_tests.exe'
    if($LASTEXITCODE -ne 0) { throw 'Native 32-player adapter tests failed' }
    & '.\review_tests.exe'
    if($LASTEXITCODE -ne 0) { throw 'Review tests failed' }
    & '.\bridge_tests.exe' '.\bridge31.txt' (Join-Path $PSScriptRoot '..\client\bin\neko\plugins\plugin_SrcStats.ini')
    if($LASTEXITCODE -ne 0) { throw 'Bridge or report tests failed' }
    Write-Output 'All SrcStats tests passed.'
} finally { Pop-Location }
