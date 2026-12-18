@echo off
setlocal enabledelayedexpansion

set CC=gcc
set CFLAGS=-std=c11 -Wall -Wextra -Wformat=2 -Wshadow -Wconversion -O0 -g
set INCLUDES=-Ibase -Ishared -Ifrontend
set BASESRC=base\base.c
set BINSRC=bin\

if not exist %BINSRC%          mkdir %BINSRC%
if not exist build             mkdir build
if not exist build\logs        mkdir build\logs

echo === 1/6: ast_builder ===
%CC% %CFLAGS% %INCLUDES% -Iast_builder ^
    %BASESRC% shared\atom.c ^
    frontend\tokenizer.c frontend\tree.c frontend\symtab.c ^
    frontend\functab.c frontend\parser.c frontend\save_tree.c ^
    ast_builder\ast_builder.c ^
    -o %BINSRC%ast_builder.exe
if errorlevel 1 goto :err

echo === 2/6: code_generator ===
%CC% %CFLAGS% %INCLUDES% -Icodegen ^
    %BASESRC% shared\atom.c ^
    frontend\tree.c frontend\symtab.c frontend\functab.c ^
    frontend\save_tree.c codegen\codegen.c codegen\verify.c ^
    codegen\code_generator.c ^
    -o %BINSRC%code_generator.exe
if errorlevel 1 goto :err

echo === 3/6 middle_end ===
%CC% %CFLAGS% %INCLUDES% -Imiddle_end ^
    %BASESRC% shared\atom.c ^
    frontend\tree.c frontend\symtab.c frontend\functab.c ^
    frontend\save_tree.c ^
    middle_end\middle_end.c ^
    -o %BINSRC%middle_end.exe
if errorlevel 1 goto :err

echo === 4/6: assembler ===
%CC% %CFLAGS% -Ibase -Ishared ^
    %BASESRC% base\stack_program.c ^
    assembler\compiler.c ^
    -o %BINSRC%assembler.exe
if errorlevel 1 goto :err

echo === 5/6: vm ===
%CC% %CFLAGS% -Ibase -Ishared ^
    %BASESRC% base\stack_program.c ^
    vm\processor.c ^
    -o %BINSRC%vm.exe
if errorlevel 1 goto :err

echo === 6/6 ast_to_code ===
%CC% %CFLAGS% -Ibase -Ishared -Ifrontend ^
    base\base.c shared\atom.c ^
    frontend\tree.c frontend\symtab.c frontend\functab.c ^
    frontend\save_tree.c frontend\code_from_ast.c ^
    frontend\ast_to_code.c ^
    -o %BINSRC%ast_to_code.exe
if errorlevel 1 goto :err


echo.
echo === All 6 binaries built ===
endlocal
exit /b 0

:err
echo.
echo *** BUILD FAILED ***
endlocal
exit /b 1