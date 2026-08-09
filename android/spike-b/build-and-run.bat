@echo off
setlocal
REM Build and run the compiled C-API solver seed on the x86_64 emulator.
REM Physical-device benchmarking is intentionally separate; emulator timings
REM are functional evidence only and never close Gate 1.

set "SERIAL=%~1"
if "%SERIAL%"=="" set "SERIAL=emulator-5554"
if /I not "%SERIAL:~0,9%"=="emulator-" (
  echo REFUSING_NON_EMULATOR_SERIAL=%SERIAL%
  exit /b 2
)

set "REPO=%~dp0..\.."
if "%ANDROID_NDK_HOME%"=="" (
  echo ANDROID_NDK_HOME is not set.
  exit /b 2
)
if "%ANDROID_HOME%"=="" (
  echo ANDROID_HOME is not set.
  exit /b 2
)

set "BUILD=%REPO%\build-solver-seed-android-x86_64"
cmake -S "%REPO%\android\solver" -B "%BUILD%" -G Ninja ^
  -DCMAKE_TOOLCHAIN_FILE="%ANDROID_NDK_HOME%\build\cmake\android.toolchain.cmake" ^
  -DANDROID_ABI=x86_64 -DANDROID_PLATFORM=android-26 -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1

cmake --build "%BUILD%" --parallel
if errorlevel 1 exit /b 1

set "ADB=%ANDROID_HOME%\platform-tools\adb.exe"
"%ADB%" -s %SERIAL% push "%BUILD%\trussline_solver_bench" /data/local/tmp/trussline_solver_bench
if errorlevel 1 exit /b 1
"%ADB%" -s %SERIAL% shell chmod 755 /data/local/tmp/trussline_solver_bench
if errorlevel 1 exit /b 1
"%ADB%" -s %SERIAL% shell /data/local/tmp/trussline_solver_bench 20000
exit /b %ERRORLEVEL%
