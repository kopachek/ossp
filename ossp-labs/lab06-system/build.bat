@echo off
cl /EHsc /W3 /utf-8 hook.cpp user32.lib shell32.lib /Fe:hook.exe
