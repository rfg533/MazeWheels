@echo off
rem Builds MazeWheels.asi. Needs Visual Studio (run from the x64 Native Tools prompt) and the ViceHook SDK.
rem Usage: build.cmd C:\path\to\ViceHook\SDK
cd /d "%~dp0"
rc /nologo tiles.rc
cl /nologo /W3 /LD /O2 /EHsc /utf-8 /std:c++20 /MT /I"%~1\inc" MazeWheels.cpp tiles.res /Fe:MazeWheels.asi /link "%~1\lib\ViceHook.lib" user32.lib winhttp.lib bcrypt.lib
