@echo off
rem Builds summit.exe: a computer with an NVIDIA card, CUDA and Visual Studio. Only needed to change the mountains.
call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
"%CUDA_PATH%\bin\nvcc" -O3 -std=c++17 --use_fast_math -w -o "%~1" "%~dp0summit.cu"
