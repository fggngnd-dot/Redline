@echo off
rem Runs the Redline song renderer: band.bat render-all, band.bat render SONG.toml, band.bat preview SONG.toml
python "%~dp0redline_band.py" %*
