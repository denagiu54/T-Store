@echo off
if not defined TSTORE_ZIG exit /b 1
"%TSTORE_ZIG%" cc %*
