@echo off
chcp 65001 >nul
setlocal enabledelayedexpansion
pushd "%~dp0"

rem Auto-detect Visual Studio x64 toolchain via vswhere (works on VS 2019/2022/2026 & GitHub Actions)
where cl >nul 2>&1
if errorlevel 1 (
    set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
    if exist "!VSWHERE!" (
        for /f "usebackq tokens=*" %%i in (`"!VSWHERE!" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do (
            set "VSDIR=%%i"
        )
    )
    if not defined VSDIR (
        for %%d in (
            "C:\Program Files\Microsoft Visual Studio\2022\Community"
            "C:\Program Files\Microsoft Visual Studio\2022\BuildTools"
            "C:\Program Files\Microsoft Visual Studio\2022\Enterprise"
            "C:\Program Files (x86)\Microsoft Visual Studio\2019\Community"
            "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools"
        ) do (
            if not defined VSDIR if exist "%%~d\VC\Auxiliary\Build\vcvars64.bat" set "VSDIR=%%~d"
        )
    )
    if not defined VSDIR (
        echo [ERROR] Could not locate Visual Studio C++ x64 build tools.
        popd & exit /b 1
    )
    call "!VSDIR!\VC\Auxiliary\Build\vcvars64.bat" >nul || (popd & exit /b 1)
)

if not exist build mkdir build

echo [1/5] Assembling hooks_x64.asm ...
ml64 /nologo /c /Fo"build\hooks_x64.obj" "src\dll\hooks_x64.asm" || (popd & exit /b 1)

echo [2/5] Compiling mt_tooltip_align.dll ...
cl /nologo /utf-8 /O2 /W4 /EHsc /MT /LD /std:c++17 /I"src\dll" /Fo"build\\" /Fe"build\mt_tooltip_align.dll" "src\dll\dll_main.cpp" "src\dll\align_engine.cpp" "build\hooks_x64.obj" /link /NOLOGO user32.lib || (popd & exit /b 1)

echo [3/5] Compiling resources and GUI EXE ...
rc /nologo /I"src\gui" /fo"build\resources.res" "src\gui\resources.rc" || (popd & exit /b 1)
cl /nologo /utf-8 /O2 /W4 /EHsc /MT /std:c++17 /I"src\core" /I"src\gui" /Fo"build\\" /Fe"build\MT_CJK_Font_Aligner.exe" "src\gui\app_main.cpp" "src\core\mt_core.cpp" "build\resources.res" /link /NOLOGO /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib ole32.lib advapi32.lib || (popd & exit /b 1)

echo [4/5] Compiling unit tests ...
cl /nologo /utf-8 /O2 /W4 /EHsc /MT /std:c++17 /I"src\core" /Fo"build\\" /Fe"build\test_exe_core.exe" "tests\test_exe_core.cpp" "src\core\mt_core.cpp" /link /NOLOGO || (popd & exit /b 1)
cl /nologo /utf-8 /O2 /W4 /EHsc /MT /std:c++17 /I"src\dll" /Fo"build\\" /Fe"build\test_align_engine.exe" "tests\test_align_engine.cpp" "src\dll\align_engine.cpp" /link /NOLOGO || (popd & exit /b 1)

echo [5/5] Running unit tests ...
build\test_exe_core.exe || (popd & exit /b 1)
build\test_align_engine.exe || (popd & exit /b 1)

echo [DONE] Output binaries:
echo   build\MT_CJK_Font_Aligner.exe
echo   build\mt_tooltip_align.dll
popd
