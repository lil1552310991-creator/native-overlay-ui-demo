$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
function Run([string]$exe,[string[]]$a){& $exe @a;if($LASTEXITCODE){throw "$exe failed $LASTEXITCODE"}}
$sdk="$env:LOCALAPPDATA/Android/Sdk"
Run cmake @('-S','.','-B','build','-G','Ninja',"-DCMAKE_MAKE_PROGRAM=$sdk/cmake/3.22.1/bin/ninja.exe","-DCMAKE_TOOLCHAIN_FILE=$sdk/ndk/27.2.12479018/build/cmake/android.toolchain.cmake",'-DANDROID_ABI=arm64-v8a','-DANDROID_PLATFORM=android-30','-DANDROID_STL=c++_static','-DCMAKE_BUILD_TYPE=Release')
Run cmake @('--build','build','--parallel','8')
New-Item -ItemType Directory -Force -Path out/classes,out/bundle/assets | Out-Null
Run javac (@('-encoding','UTF-8','--release','8','-classpath',"$sdk/platforms/android-36/android.jar",'-d','out/classes')+(Get-ChildItem stubs/android/view/*.java).FullName+(Get-ChildItem java/dev/persona/overlay/*.java).FullName)
Run jar @('cf','out/root-classes.jar','-C','out/classes','dev')
Run "$sdk/build-tools/36.0.0/d8.bat" @('--min-api','30','--lib',"$sdk/platforms/android-36/android.jar",'--output','out/bundle/root-host.jar','out/root-classes.jar')
Copy-Item -LiteralPath build/libpersona_root.so -Destination out/bundle
Copy-Item -LiteralPath build/libpersona_song.so -Destination out/bundle
Copy-Item -Path '../persona-android-demo/assets/*' -Destination out/bundle/assets
$hashes=@{}
$aliases=foreach($i in 1..5){$key=(Get-FileHash "out/bundle/assets/cover-$i.jpg").Hash;if(!$hashes.ContainsKey($key)){$hashes[$key]=$i};$hashes[$key]}
[IO.File]::WriteAllText((Join-Path $PSScriptRoot 'out/bundle/assets/cover-aliases.txt'),($aliases -join ' '))
Get-ChildItem out/bundle -File | Select-Object Name,Length
