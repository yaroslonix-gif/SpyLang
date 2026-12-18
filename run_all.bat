@echo off
setlocal

set BINSRC=bin\
set "name=%~1"

if not exist "%name%.txt" goto :err_not_existing_file

if not exist build\logs mkdir build\logs

echo.
echo === Step 1/5: %name%.txt -^> build\savefile_%name%.txt ===
%BINSRC%ast_builder.exe "%name%"
if errorlevel 1 goto :err

echo.
echo === Step 2/5: simplify AST ===
%BINSRC%middle_end.exe "%name%"
if errorlevel 1 goto :err

echo.
echo === Step 3/5: build\savefile_%name%.txt -^> build\code\%name%.asm ===
%BINSRC%code_generator.exe "%name%"
if errorlevel 1 goto :err

echo.
echo === Step 4/5: build\code\%name%.asm -^> build\code\bin_%name%.asm.bin ===
%BINSRC%assembler.exe "%name%.asm"
if errorlevel 1 goto :err

echo.
echo === Step 5/5: run build\code\bin_%name%.asm.bin ===
%BINSRC%vm.exe "bin_%name%.asm.bin"
if errorlevel 1 goto :err

echo.
echo === Pipeline OK ===
endlocal
exit /b 0

:err
echo.
echo *** PIPELINE FAILED (see logg.htm) ***
endlocal
exit /b 1

:err_not_existing_file
echo.
echo *** UNKNOWN filename: %name% ***
endlocal
exit /b 1