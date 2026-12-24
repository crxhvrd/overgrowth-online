@echo off
rem camp_land.exe: the land of the online camp (camp_land.cpp). Output in Tools\camp\bin
call "R:\vs\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0"
if not exist bin mkdir bin
set GEN=..\..\Source\MapGen
cl /nologo /std:c++17 /O2 /EHsc /W3 /fp:strict /utf-8 /MP /Fobin\ camp_land.cpp %GEN%\land_check.cpp %GEN%\land_cover.cpp %GEN%\land_ground.cpp %GEN%\land_level.cpp %GEN%\land_look.cpp %GEN%\land_places.cpp %GEN%\land_terrain.cpp %GEN%\land_forms.cpp %GEN%\land_trees.cpp %GEN%\land_view.cpp %GEN%\map_random.cpp %GEN%\map_png.cpp /Febin\camp_land.exe || exit /b 1
