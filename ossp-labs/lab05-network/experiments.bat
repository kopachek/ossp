@echo off
rem Usage: experiments.bat STUDENT_ID   (server.exe --id STUDENT_ID must be running)
set ID=%1
if "%ID%"=="" set ID=1
for %%S in (64 1000) do for %%C in (100 500) do for %%R in (1 2 3) do (
    client.exe --id %ID% --size %%S --count %%C
)
