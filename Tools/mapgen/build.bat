@echo off
rem The map generator's tools, without the game: mapgen.exe (make maps) and sweep.exe (check hundreds).
rem Usage: build.bat [mapgen|sweep|landgen|trees|forms]. Output in Tools\mapgen\bin
call "R:\vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin\land mkdir bin\land
rem (the generator itself is the game's: Source\MapGen)
set GEN=..\..\Source\MapGen
set FLAGS=/nologo /std:c++17 /O2 /EHsc /W3 /fp:strict /utf-8 /Fobin\
if "%1"=="trees" goto trees
if "%1"=="forms" goto forms
if "%1"=="landgen" goto land
if not "%1"=="mapgen" cl %FLAGS% sweep.cpp %GEN%\field_plan.cpp %GEN%\map_layout.cpp %GEN%\map_check.cpp %GEN%\map_random.cpp /Febin\sweep.exe || exit /b 1
if not "%1"=="sweep" cl %FLAGS% main.cpp %GEN%\field_plan.cpp %GEN%\field_level.cpp %GEN%\land_trees.cpp %GEN%\map_layout.cpp %GEN%\map_check.cpp %GEN%\map_random.cpp %GEN%\map_terrain.cpp %GEN%\map_level.cpp %GEN%\map_png.cpp /Febin\mapgen.exe || exit /b 1
if not "%1"=="" exit /b 0
:land
cl %FLAGS% /Fobin\land\ land_main.cpp %GEN%\land_check.cpp %GEN%\land_cover.cpp %GEN%\land_ground.cpp %GEN%\land_level.cpp %GEN%\land_look.cpp %GEN%\land_places.cpp %GEN%\land_terrain.cpp %GEN%\land_forms.cpp %GEN%\land_trees.cpp %GEN%\land_uneven.cpp %GEN%\land_view.cpp %GEN%\map_random.cpp %GEN%\map_png.cpp /Febin\landgen.exe || exit /b 1
if not "%1"=="" exit /b 0
:trees
cl %FLAGS% trees_main.cpp %GEN%\tree_baker.cpp %GEN%\bark.cpp %GEN%\card_baker.cpp %GEN%\plant_baker.cpp /Febin\trees.exe || exit /b 1
exit /b 0
:forms
if not exist bin\forms mkdir bin\forms
cl %FLAGS:bin\=bin\forms\% forms_main.cpp %GEN%\land_terrain.cpp %GEN%\land_forms.cpp %GEN%\land_view.cpp %GEN%\map_random.cpp %GEN%\map_png.cpp /Febin\forms.exe || exit /b 1
