@echo off
rem ---------------------------------------------------------------
rem  Сборка MiniPets
rem    src\   — программа на C (Win32, Material You)
rem    rust\  — графическое ядро на Rust (вывод спрайтов, ресайз)
rem    res\   — иконка, манифест, котозаяц по умолчанию
rem  Нужен gcc (MinGW-w64). Rust (cargo) необязателен: без него
rem  собирается версия, где та же графика написана на C.
rem ---------------------------------------------------------------
setlocal enabledelayedexpansion
cd /d "%~dp0"

where gcc >nul 2>nul
if errorlevel 1 (
    echo [Ошибка] gcc не найден в PATH. Установи MinGW-w64 или MSYS2.
    exit /b 1
)

set RES=
where windres >nul 2>nul
if not errorlevel 1 (
    pushd res
    windres pet.rc -O coff -o ..\pet_res.o
    if not errorlevel 1 set RES=pet_res.o
    popd
)

set RUSTLIB=
set RUSTDEF=
set RUSTSYS=
where cargo >nul 2>nul
if not errorlevel 1 (
    echo Собираю графическое ядро на Rust ...
    pushd rust
    cargo build --release --quiet --target x86_64-pc-windows-gnu
    if not errorlevel 1 (
        set RUSTLIB=rust\target\x86_64-pc-windows-gnu\release\libminipets_gfx.a
        set RUSTDEF=-DMP_RUST
    ) else (
        echo [!] Rust не собрался — графика будет на C.
    )
    popd
) else (
    echo [i] cargo не найден — графика будет на C.
)

set LIBS=-luser32 -lgdi32 -lshell32 -lcomctl32 -lole32 -lwindowscodecs -lshlwapi -lwinmm -luuid -ladvapi32 -lcomdlg32

echo Собираю mini_pet.exe ...
gcc -std=c11 -O2 -municode -mwindows -Wall -Wextra %RUSTDEF% ^
    src\mini_pet.c %RES% %RUSTLIB% -o mini_pet.exe %LIBS% 2> build_err.txt

set RC=%ERRORLEVEL%

rem MinGW всегда подсовывает свой пустой манифест; при нашем манифесте
rem линкер ругается, но собирает правильно. Эту строку просто скрываем.
if exist build_err.txt (
    findstr /V /C:".rsrc merge failure" build_err.txt > build_warn.txt
    type build_warn.txt
    del /q build_err.txt build_warn.txt 2>nul
)

if not "%RC%"=="0" (
    echo.
    echo [Ошибка] Сборка не удалась.
    exit /b 1
)

del /q pet_res.o 2>nul

echo.
if defined RUSTDEF (echo Графика: Rust) else (echo Графика: C)
echo Готово: %CD%\mini_pet.exe
echo Запуск: mini_pet.exe
exit /b 0
