param([string]$Devkit='', [switch]$Package, [string]$BuildDirectory='build\native')
$ErrorActionPreference='Stop'
$projectRoot=$PSScriptRoot
$nativeBuild=Join-Path $projectRoot $BuildDirectory
$vswhere='C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -version '[17.0,18.0)' -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(-not $vs){throw 'Visual Studio 2022 C++ required'}
$cmake=Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest=Join-Path (Split-Path $cmake) 'ctest.exe'
if(-not $Devkit){$Devkit=Join-Path $projectRoot 'build\devkit'}
if(-not(Test-Path -LiteralPath (Join-Path $Devkit 'frida-core.lib'))){
 New-Item -ItemType Directory -Path $Devkit -Force|Out-Null
 $archive=Join-Path $projectRoot 'build\frida-core-devkit-17.18.0-windows-x86_64.tar.xz'
 Invoke-WebRequest -Uri 'https://github.com/frida/frida/releases/download/17.18.0/frida-core-devkit-17.18.0-windows-x86_64.tar.xz' -OutFile $archive
 if((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne '5fb67c41dae5a2ca78dc07e52280f23e80ebb9c71fcc9d4208fde3bb5f0b756c'){throw 'Frida archive hash mismatch'}
 tar -xf $archive -C $Devkit
 if($LASTEXITCODE){throw 'Frida extraction failed'}
}
foreach($entry in @(@('frida-core.lib','390131c3f3ba7434235eba190280979a7925d06ecf18ceb4021fecf12171f195'),@('frida-core.h','164e14fec1cb02550af690c5122f96f86a88069e40f3953f96acbd001a425b43'))){if((Get-FileHash -LiteralPath (Join-Path $Devkit $entry[0])).Hash.ToLowerInvariant() -ne $entry[1]){throw "Devkit mismatch: $($entry[0])"}}
& $cmake -S $projectRoot -B $nativeBuild -G 'Visual Studio 17 2022' -A x64 -T v143 -D "FRIDA_DEVKIT=$Devkit" -D CMAKE_SYSTEM_VERSION=10.0.26100.0
if($LASTEXITCODE){throw 'Configure failed'}
& $cmake --build $nativeBuild --config Release --parallel
if($LASTEXITCODE){throw 'Build failed'}
& $ctest --test-dir $nativeBuild -C Release --output-on-failure --output-junit (Join-Path $nativeBuild 'test-results.xml')
if($LASTEXITCODE){throw 'Regression failed'}
if($Package){
 if(git -C $projectRoot status --porcelain){throw 'Package requires a clean committed source tree'}
 $revision=git -C $projectRoot rev-parse --short=12 HEAD
 $packageDirectory=Join-Path $projectRoot "dist\AerisFPV-0.2.9-$revision"
 New-Item -ItemType Directory -Path $packageDirectory -Force|Out-Null
 Copy-Item -LiteralPath (Join-Path $nativeBuild 'Release\AerisFPV.exe'),(Join-Path $nativeBuild 'Release\AerisFPV.pdb'),(Join-Path $projectRoot 'README.md'),(Join-Path $projectRoot 'THIRD_PARTY_NOTICES.md'),(Join-Path $projectRoot 'config.example.json') -Destination $packageDirectory
 Copy-Item -LiteralPath (Join-Path $projectRoot 'third_party\frida-COPYING'),(Join-Path $projectRoot 'third_party\nlohmann-LICENSE.MIT') -Destination $packageDirectory
 Copy-Item -LiteralPath (Join-Path $projectRoot 'docs') -Destination $packageDirectory -Recurse -Force
 $checks=Join-Path $packageDirectory 'verification'
 New-Item -ItemType Directory -Path $checks -Force|Out-Null
 Copy-Item -LiteralPath (Join-Path $nativeBuild 'test-results.xml'),(Join-Path $nativeBuild 'Testing\Temporary\LastTest.log'),(Join-Path $nativeBuild 'renderer-check\renderer-report.json'),(Join-Path $nativeBuild 'instrumentation-check\instrumentation-report.json') -Destination $checks
 [ordered]@{source_revision=(git -C $projectRoot rev-parse HEAD);game_build_id='23452483';exe_sha256=(Get-FileHash -LiteralPath (Join-Path $packageDirectory 'AerisFPV.exe')).Hash;compiler='MSVC v143';sdk='10.0.26100.0'}|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $packageDirectory 'build-manifest.json')
 python (Join-Path $projectRoot 'scripts\package_licenses.py') --project $projectRoot --build $nativeBuild --destination $packageDirectory --devkit $Devkit
 if($LASTEXITCODE){throw 'License and relink package verification failed'}
 Write-Output $packageDirectory
}
