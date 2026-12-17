@echo off
rem Автоматический эксперимент: 20/100/500 сообщений по 3 запуска
hook.exe -auto -runs 3 -counts 20,100,500 -timer 1000 -log hook.log -csv results.csv
python plot.py results.csv hook.log
