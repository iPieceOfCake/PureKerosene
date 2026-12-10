@echo off
rem =================================================================================================
rem  Kerosene {VERSION} - installer
rem
rem  Extract the zip, then double-click this file. It finds your emulator's folder, copies Kerosene in,
rem  and leaves exactly one copy of Kerosene and one of ViceHook there, so nothing runs twice.
rem
rem  What it does, and nothing else:
rem   - works only in this folder and your emulator's folder: no admin rights, no internet, no registry;
rem   - copies Kerosene.asi, ViceHook.dll and the Kerosene folder (from the larp zip also
rem     bin\xinput1_4.dll, the small loader that starts ViceHook under larp);
rem   - moves second copies of Kerosene or ViceHook out of the mods folder (an older Kerosene.asi kept
rem     under another name, ViceVI.asi, "ViceHook - Copy.dll", ...);
rem   - saves everything it replaces or moves in a Kerosene-backup folder next to the mods folder
rem     (the last 3 installs are kept), so you can put anything back;
rem   - keeps your settings, bookmarks and saved outfits (they aren't in the zip);
rem   - remembers your larp folder in %LOCALAPPDATA%\Kerosene\installer-larp-folder.txt for next time.
rem  Rather do it by hand? INSTALL.txt has the steps.
rem
rem  Options (double-clicking needs none):
rem    install.bat victory, darner or both     which emulator (foxhound and Ocean Drive use VIctory's folder)
rem    install.bat "D:\Games\larp"              which larp folder (larp zip)
rem    /y          don't ask; install into what it finds (stops if that isn't clear)
rem    /nopause    don't wait for a key at the end
rem =================================================================================================
setlocal EnableExtensions DisableDelayedExpansion
set "VER={VERSION}"
if "%VER:~0,1%"=="{" set "VER=dev"
title Kerosene %VER% installer

set "SRC=%~dp0"
set "SRC=%SRC:~0,-1%"
set "YES="
set "NOPAUSE="
set "WANT="
set "RC=0"
set "NOTE_SRC="
set /a NDONE=0, NMOVED=0, NC=0

:args
if "%~1"=="" goto args_done
if /i "%~1"=="/y" set "YES=1" & shift & goto args
if /i "%~1"=="-y" set "YES=1" & shift & goto args
if /i "%~1"=="/nopause" set "NOPAUSE=1" & shift & goto args
if /i "%~1"=="-nopause" set "NOPAUSE=1" & shift & goto args
set "WANT=%~1"
shift
goto args
:args_done

echo.
echo  Kerosene %VER% installer
echo  =========================
echo.

if not exist "%SRC%\mods\Kerosene.asi" goto no_files
if not exist "%SRC%\mods\ViceHook.dll" goto no_files
if not exist "%SRC%\mods\Kerosene\" goto no_files

rem A name for this install's backup folder. Sortable, so only the newest 3 are kept.
set "STAMP="
for /f "delims=" %%T in ('powershell -NoProfile -NonInteractive -Command "Get-Date -Format yyyy-MM-dd_HHmmss" 2^>nul') do set "STAMP=%%T"
if not defined STAMP set "STAMP=install-%RANDOM%%RANDOM%"

if exist "%SRC%\bin\xinput1_4.dll" goto larp


rem =================================================================================================
rem  VIctory, foxhound, Ocean Drive and darner: %LOCALAPPDATA%\victory\mods and %LOCALAPPDATA%\darner\mods
rem =================================================================================================
:vd
echo  This zip is for VIctory, foxhound, Ocean Drive and darner.
echo.
set "VIC=%LOCALAPPDATA%\victory"
set "DAR=%LOCALAPPDATA%\darner"
set "DO_V="
set "DO_D="
if /i "%WANT%"=="victory" set "DO_V=1"
if /i "%WANT%"=="foxhound" set "DO_V=1"
if /i "%WANT%"=="oceandrive" set "DO_V=1"
if /i "%WANT%"=="darner" set "DO_D=1"
if /i "%WANT%"=="both" set "DO_V=1" & set "DO_D=1"
if defined WANT if not defined DO_V if not defined DO_D goto vd_bad_option
if defined WANT goto vd_go

set "HAVE_V="
set "HAVE_D="
if exist "%VIC%\" set "HAVE_V=1"
if exist "%DAR%\" set "HAVE_D=1"
if defined HAVE_V if defined HAVE_D goto vd_both
if defined HAVE_V goto vd_only_v
if defined HAVE_D goto vd_only_d
goto vd_none

:vd_both
echo  Found both emulators' folders:
echo    [1] VIctory, foxhound or Ocean Drive:  "%VIC%\mods"
echo    [2] darner:                            "%DAR%\mods"
echo    [3] both
if defined YES set "DO_V=1" & set "DO_D=1" & goto vd_go
choice /c 123Q /n /m " Install into which? Press 1, 2 or 3 (Q quits): "
if errorlevel 4 goto cancelled
if errorlevel 3 set "DO_V=1" & set "DO_D=1" & goto vd_go
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

:vd_only_v
echo  Found VIctory's folder (foxhound and Ocean Drive use it too):
echo    "%VIC%\mods"
if defined YES set "DO_V=1" & goto vd_go
choice /c YDQ /n /m " Install there? Y = yes, D = darner instead, Q = quit: "
if errorlevel 3 goto cancelled
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

:vd_only_d
echo  Found darner's folder:
echo    "%DAR%\mods"
if defined YES set "DO_D=1" & goto vd_go
choice /c YVQ /n /m " Install there? Y = yes, V = VIctory / foxhound / Ocean Drive instead, Q = quit: "
if errorlevel 3 goto cancelled
if errorlevel 2 set "DO_V=1" & goto vd_go
set "DO_D=1"
goto vd_go

:vd_none
echo  There's no VIctory or darner folder in "%LOCALAPPDATA%" yet.
echo  Start your emulator once so it makes its folder, or choose one below to make its mods folder now.
echo  Playing under larp (CNF), GIMZZY's larp build or larp-amd? Download the larp zip instead.
if defined YES set "RC=1" & goto end
echo    [1] VIctory, foxhound or Ocean Drive
echo    [2] darner
choice /c 12Q /n /m " Make the mods folder for which? Press 1 or 2 (Q quits): "
if errorlevel 3 goto cancelled
if errorlevel 2 set "DO_D=1" & goto vd_go
set "DO_V=1"
goto vd_go

:vd_bad_option
echo  "%WANT%" isn't an option for this zip. Use victory, darner or both.
echo  For larp (CNF), GIMZZY's larp build or larp-amd, download the larp zip: it has its own install.bat.
set "RC=1"
goto end

:vd_go
call :wait_closed victory.exe darner.exe
if "%RC%"=="1" goto end
if defined DO_V call :install_mods "%VIC%\mods" "VIctory / foxhound / Ocean Drive" "%VIC%" "F7"
if "%RC%"=="1" goto finish
if defined DO_D call :install_mods "%DAR%\mods" "darner" "%DAR%" "F6 (darner keeps F7 for itself)"
goto finish


rem =================================================================================================
rem  larp (CNF), GIMZZY's larp build, larp-amd: the folder with bin\larp.exe
rem =================================================================================================
:larp
echo  This zip is for larp (CNF), GIMZZY's larp build and larp-amd.
echo.
if defined WANT goto larp_given
rem Extracted into larp's folder, or into a folder inside it?
call :is_larp "%SRC%" && goto larp_here
call :is_larp "%SRC%\.." && goto larp_here
echo  Looking for larp's folder...
call :larp_running
call :larp_remembered
call :larp_scan
echo.
if %NC%==0 goto larp_none
if %NC%==1 goto larp_found_one
goto larp_choose

:larp_given
call :is_larp "%WANT%" && goto larp_go
echo  "%WANT%" isn't larp's folder: there's no bin\larp.exe in it.
set "RC=1"
goto end

:larp_here
echo  This zip was extracted into larp's folder:
goto larp_confirm

:larp_found_one
call set "LARP=%%CAND1%%"
echo  Found larp:

:larp_confirm
echo    "%LARP%"
if defined YES goto larp_go
choice /c YNQ /n /m " Install there? Y = yes, N = another folder, Q = quit: "
if errorlevel 3 goto cancelled
if errorlevel 2 goto larp_ask
goto larp_go

:larp_none
echo  Couldn't find larp's folder by itself.
if defined YES set "RC=1" & goto end
goto larp_ask

:larp_choose
echo  Found larp in more than one folder:
set /a NN=NC
if %NN% GTR 9 set /a NN=9
set /a I=0
:larp_choose_list
set /a I+=1
if %I% GTR %NN% goto larp_choose_ask
call set "P=%%CAND%I%%%"
echo    [%I%] "%P%"
goto larp_choose_list
:larp_choose_ask
if defined YES goto larp_too_many
echo    [A] all of them   [O] another folder   [Q] quit
set "KEYS=123456789"
call set "KEYS=%%KEYS:~0,%NN%%%"
choice /c %KEYS%AOQ /n /m " Install into which? "
set /a PICK=%ERRORLEVEL%
set /a K_ALL=NN+1, K_OTHER=NN+2
if %PICK% GTR %K_OTHER% goto cancelled
if %PICK%==%K_OTHER% goto larp_ask
if %PICK%==%K_ALL% goto larp_all
call set "LARP=%%CAND%PICK%%%"
goto larp_go

:larp_too_many
echo  Name the folder to use:  install.bat /y "D:\path\to\larp"
set "RC=1"
goto end

:larp_ask
echo.
echo  Drag larp's folder onto this window (or paste its path), then press Enter.
echo  It's the folder with series-x.cmd (play.cmd in GIMZZY's build) and a "bin" folder.
echo  Leave it empty and press Enter to quit.
set "P="
set /p "P= larp folder: "
if not defined P goto cancelled
set "P=%P:"=%"
if not defined P goto cancelled
call :is_larp "%P%" && goto larp_go
echo  There's no bin\larp.exe in "%P%".
goto larp_ask

:larp_all
set /a J=0
:larp_all_next
set /a J+=1
if %J% GTR %NC% goto finish
call set "LARP=%%CAND%J%%%"
call :install_larp "%LARP%"
if "%RC%"=="1" goto finish
goto larp_all_next

:larp_go
call :install_larp "%LARP%"
goto finish


rem =================================================================================================
rem  The end
rem =================================================================================================
:finish
echo.
if "%RC%"=="1" goto finish_failed
if %NDONE%==0 goto finish_nothing
echo  Done: Kerosene %VER% is installed.
if %NMOVED% GTR 0 echo  Extra copies moved out so nothing runs twice: %NMOVED% (they're in the Kerosene-backup folder).
if defined NOTE_SRC echo  You extracted the zip into the mods folder. Nothing loads from it there: you can delete "%SRC%" now.
echo  Start the game: a message says "Kerosene ... ready". Controls and help: INSTALL.txt, https://kerosene.gg
goto end

:finish_nothing
echo  Nothing was installed.
goto end

:finish_failed
echo  The install stopped. Files changed so far were saved in the Kerosene-backup folder named above.
echo  INSTALL.txt shows how to install by hand. Help: https://kerosene.gg/support/
goto end

:no_files
echo  The Kerosene files aren't next to install.bat.
echo  Extract the whole zip first (right-click it, Extract All...), then run install.bat from the
echo  extracted folder. Running it from inside the zip doesn't work.
set "RC=1"
goto end

:cancelled
echo.
echo  Cancelled. Nothing was changed.
goto end

:end
if not defined NOPAUSE echo.
if not defined NOPAUSE pause
endlocal & exit /b %RC%


rem =================================================================================================
rem  Subroutines
rem =================================================================================================

rem ---- Install into one mods folder ---------------------------------------------------------------
rem %1 the mods folder   %2 what it's for   %3 the folder Kerosene-backup goes in   %4 the menu key, or ""
:install_mods
set "T=%~f1"
set "BKROOT=%~f3\Kerosene-backup"
set "BK=%BKROOT%\%STAMP%"
echo.
echo  %~2:
echo    "%T%"
set "SAME="
if /i "%T%"=="%SRC%\mods" set "SAME=1"
if not exist "%T%\" mkdir "%T%" 2>nul
if not exist "%T%\" goto im_cant_make
call :in_use "%T%\ViceHook.dll" && goto im_in_use
call :in_use "%T%\Kerosene.asi" && goto im_in_use
rem Second copies of Kerosene: any other .asi with Kerosene's code in it. ViceHook loads every .asi in
rem this folder, so each one would run Kerosene again.
for %%F in ("%T%\*.asi") do call :check_asi "%%~fF"
if "%RC%"=="1" exit /b 1
rem Second copies of ViceHook: the emulator loads every .dll here, and each ViceHook loads the plugins again.
for %%F in ("%T%\*.dll") do call :check_dll "%%~fF"
if "%RC%"=="1" exit /b 1
rem The zip's mods folder copied into the mods folder (mods\mods): nothing in it loads, but it's a second copy.
if exist "%T%\mods\Kerosene.asi" if /i not "%T%\mods"=="%SRC%\mods" call :to_backup "%T%\mods" "a second copy in mods\mods"
if "%RC%"=="1" exit /b 1
for /d %%D in ("%T%\Kerosene-*") do call :stray_zip "%%~fD"
if defined SAME goto im_check
rem Save what gets replaced, then copy.
call :save_file "%T%\Kerosene.asi" "%SRC%\mods\Kerosene.asi"
if "%RC%"=="1" exit /b 1
call :save_file "%T%\ViceHook.dll" "%SRC%\mods\ViceHook.dll"
if "%RC%"=="1" exit /b 1
if exist "%T%\Kerosene\" call :save_dir "%T%\Kerosene"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\mods\Kerosene.asi" "%T%\Kerosene.asi" >nul 2>&1 || goto im_copy_failed
copy /y "%SRC%\mods\ViceHook.dll" "%T%\ViceHook.dll" >nul 2>&1 || goto im_copy_failed
xcopy /e /i /q /y "%SRC%\mods\Kerosene" "%T%\Kerosene" >nul 2>&1 || goto im_copy_failed
:im_check
fc /b "%SRC%\mods\Kerosene.asi" "%T%\Kerosene.asi" >nul 2>&1 || goto im_copy_failed
fc /b "%SRC%\mods\ViceHook.dll" "%T%\ViceHook.dll" >nul 2>&1 || goto im_copy_failed
if not exist "%T%\Kerosene\settings.ini" if not exist "%T%\Kerosene\themes\" goto im_copy_failed
echo    Installed: Kerosene.asi, ViceHook.dll and the Kerosene folder.
if exist "%BK%\" echo    Old files saved in "%BK%"
if not "%~4"=="" echo    In game, open the menu with %~4.
set /a NDONE+=1
call :prune
exit /b 0

:im_cant_make
echo    Couldn't make this folder. Is the path right, and can you write there?
set "RC=1"
exit /b 1

:im_in_use
echo    Kerosene or ViceHook here is in use (or read-only). Close the game, then run install.bat again.
set "RC=1"
exit /b 1

:im_copy_failed
echo    Copying failed: is the disk full, or the game still running? Close the game and run install.bat again.
set "RC=1"
exit /b 1

rem ---- Install into one larp folder ---------------------------------------------------------------
rem %1 larp's folder (the one with bin\larp.exe)
:install_larp
if "%~1"=="" set "RC=1" & exit /b 1
set "R=%~f1"
if "%R:~-1%"=="\" set "R=%R:~0,-1%"
set "LD=%R%\bin\xinput1_4.dll"
set "LD_SAME="
call :wait_closed larp.exe
if "%RC%"=="1" exit /b 1
call :in_use "%LD%" && goto il_in_use
rem bin\xinput1_4.dll: Kerosene's loader, an older ViceHook loader, or another mod's file of that name?
if not exist "%LD%" goto il_mods
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 && set "LD_SAME=1"
if defined LD_SAME goto il_mods
if exist "%R%\mods\ViceHookLoader.log" goto il_mods
if exist "%R%\mods\ViceHook.dll" goto il_mods
echo.
echo  "%R%"
echo    bin\xinput1_4.dll is already there and it isn't ViceHook's loader (another mod's?).
echo    Kerosene needs that file. If you go on, the old one is saved in the Kerosene-backup folder.
if defined YES goto il_mods
choice /c YN /n /m "    Replace it? (Y/N) "
if errorlevel 2 goto il_skipped
:il_mods
call :install_mods "%R%\mods" "larp" "%R%" ""
if "%RC%"=="1" exit /b 1
if defined LD_SAME goto il_loader_ok
if /i "%SRC%"=="%R%" goto il_loader_ok
call :save_file "%LD%" "%SRC%\bin\xinput1_4.dll"
if "%RC%"=="1" exit /b 1
copy /y "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
:il_loader_ok
fc /b "%SRC%\bin\xinput1_4.dll" "%LD%" >nul 2>&1 || goto im_copy_failed
echo    Installed: bin\xinput1_4.dll (the loader that starts ViceHook when larp starts).
rem Kerosene or ViceHook put where nothing loads them (bin\, or larp's folder itself).
for %%F in ("%R%\bin\Kerosene.asi" "%R%\Kerosene.asi") do if exist "%%~F" call :to_backup "%%~F" "a Kerosene.asi in the wrong folder"
for %%F in ("%R%\bin\ViceHook.dll" "%R%\ViceHook.dll") do if exist "%%~F" call :to_backup "%%~F" "a ViceHook.dll in the wrong folder"
if "%RC%"=="1" exit /b 1
echo    In game, open the menu with F5 (larp keeps F7 for its first-person view).
if not exist "%LOCALAPPDATA%\Kerosene\" mkdir "%LOCALAPPDATA%\Kerosene" 2>nul
> "%LOCALAPPDATA%\Kerosene\installer-larp-folder.txt" echo "%R%"
exit /b 0

:il_in_use
echo.
echo  "%R%"
echo    bin\xinput1_4.dll is in use: close larp, then run install.bat again.
set "RC=1"
exit /b 1

:il_skipped
echo    Skipped this folder; nothing was changed in it.
exit /b 0

rem ---- Is %1 larp's folder (or its bin folder)? Sets LARP to larp's folder. ------------------------
:is_larp
if "%~1"=="" exit /b 1
set "P=%~f1"
if "%P:~-1%"=="\" set "P=%P:~0,-1%"
if exist "%P%\bin\larp*.exe" goto is_larp_yes
if not exist "%P%\larp*.exe" exit /b 1
for %%I in ("%P%") do set "PN=%%~nxI"
if /i not "%PN%"=="bin" exit /b 1
for %%I in ("%P%\..") do set "P=%%~fI"
if "%P:~-1%"=="\" set "P=%P:~0,-1%"
:is_larp_yes
set "LARP=%P%"
exit /b 0

rem ---- Add the larp folder :is_larp just found to the list (LARP is read here, after :is_larp set it) --
:add_larp
call :add_cand "%LARP%"
exit /b 0

rem ---- Add a larp folder to the list, once ---------------------------------------------------------
:add_cand
if "%~1"=="" exit /b 0
set "NEW=%~f1"
if "%NEW:~-1%"=="\" set "NEW=%NEW:~0,-1%"
set /a I=0
:add_cand_loop
set /a I+=1
if %I% GTR %NC% goto add_cand_new
call set "OLD=%%CAND%I%%%"
if /i "%OLD%"=="%NEW%" exit /b 0
goto add_cand_loop
:add_cand_new
set /a NC+=1
set "CAND%NC%=%NEW%"
exit /b 0

rem ---- larp running now? Its path names its folder. ------------------------------------------------
:larp_running
if defined KEROSENE_LARP_SEARCH exit /b 0
for /f "delims=" %%P in ('powershell -NoProfile -NonInteractive -Command "(Get-Process -Name 'larp*' -ErrorAction SilentlyContinue).Path" 2^>nul') do call :larp_running_one "%%P"
exit /b 0
:larp_running_one
call :is_larp "%~dp1." && call :add_larp
exit /b 0

rem ---- The larp folder used last time --------------------------------------------------------------
:larp_remembered
set "MEMO=%LOCALAPPDATA%\Kerosene\installer-larp-folder.txt"
if not exist "%MEMO%" exit /b 0
set "M="
set /p M=<"%MEMO%"
if not defined M exit /b 0
set "M=%M:"=%"
if not defined M exit /b 0
call :is_larp "%M%" && call :add_larp
exit /b 0

rem ---- Look for bin\larp.exe: Desktop, Downloads, Documents, Games, your user folder, and the top
rem      three folder levels of every fixed drive (not Windows, Program Files, ProgramData or Users). ----
:larp_scan
if defined KEROSENE_LARP_SEARCH goto larp_scan_custom
for %%R in ("%USERPROFILE%\Desktop" "%USERPROFILE%\Downloads" "%USERPROFILE%\Documents" "%USERPROFILE%\Games") do if exist "%%~R\" call :scan "%%~R" 3
if defined OneDrive for %%R in ("%OneDrive%\Desktop" "%OneDrive%\Documents") do if exist "%%~R\" call :scan "%%~R" 3
if exist "%USERPROFILE%\" call :scan "%USERPROFILE%" 1
set "DRIVES="
for /f "delims=" %%D in ('powershell -NoProfile -NonInteractive -Command "foreach ($d in [IO.DriveInfo]::GetDrives()) { if ($d.DriveType -eq 'Fixed' -and $d.IsReady) { $d.Name } }" 2^>nul') do set "DRIVES=1" & call :scan "%%D" 3
if not defined DRIVES if exist "%SystemDrive%\" call :scan "%SystemDrive%\" 3
exit /b 0
:larp_scan_custom
for %%R in ("%KEROSENE_LARP_SEARCH:;=" "%") do if exist "%%~R\" call :scan "%%~R" 3
exit /b 0

:scan
if exist "%~1\bin\larp*.exe" call :add_cand "%~1"
if "%~2"=="0" exit /b 0
set /a SD=%~2-1
for /d %%S in ("%~1\*") do call :scan_dir "%%~fS" %SD%
exit /b 0
:scan_dir
for %%X in (Windows "Program Files" "Program Files (x86)" ProgramData Users AppData "$Recycle.Bin" "System Volume Information" Recovery PerfLogs WinSxS node_modules Kerosene-backup) do if /i "%~nx1"=="%%~X" exit /b 0
call :scan "%~1" %~2
exit /b 0

rem ---- A second copy of Kerosene? (an .asi other than Kerosene.asi with Kerosene's code in it) --------
:check_asi
if /i "%~nx1"=="Kerosene.asi" exit /b 0
findstr /m /l /c:"Despawn Previous" "%~1" >nul 2>&1 || exit /b 0
set "IS="
findstr /m /l /c:"[Kerosene] " "%~1" >nul 2>&1 && set "IS=1"
findstr /m /l /c:"[ViceVI]" "%~1" >nul 2>&1 && set "IS=1"
if not defined IS exit /b 0
call :to_backup "%~1" "a second copy of Kerosene"
exit /b 0

rem ---- A second copy of ViceHook? (a .dll other than ViceHook.dll with ViceHook's code in it) ---------
:check_dll
if /i "%~nx1"=="ViceHook.dll" exit /b 0
findstr /m /l /c:"no .asi plugins in the ViceHook folder" "%~1" >nul 2>&1 || exit /b 0
call :to_backup "%~1" "a second copy of ViceHook"
exit /b 0

rem ---- A whole extracted Kerosene zip inside the mods folder: nothing loads from it ----------------
:stray_zip
if not exist "%~1\mods\Kerosene.asi" exit /b 0
if /i "%~f1"=="%SRC%" set "NOTE_SRC=1" & exit /b 0
echo    Note: "%~nx1" here is an extracted Kerosene zip. Nothing loads from it: you can delete it.
exit /b 0

rem ---- Move a file or folder into this install's backup folder --------------------------------------
:to_backup
call :make_backup || exit /b 1
set "DEST=%BK%\%~nx1"
if exist "%DEST%" set "DEST=%BK%\%~n1-%RANDOM%%~x1"
move /y "%~1" "%DEST%" >nul 2>&1 || goto to_backup_failed
echo    Moved %~2 out: "%~nx1"
set /a NMOVED+=1
exit /b 0
:to_backup_failed
echo    Couldn't move "%~1" (in use?). Close the game and run install.bat again.
set "RC=1"
exit /b 1

rem ---- Save a copy of a file about to be replaced (unless it's the same file) ---------------------
:save_file
if not exist "%~1" exit /b 0
fc /b "%~1" "%~2" >nul 2>&1 && exit /b 0
call :make_backup || exit /b 1
copy /y "%~1" "%BK%\%~nx1" >nul 2>&1 && exit /b 0
echo    Couldn't save a copy of "%~1", so it wasn't replaced.
set "RC=1"
exit /b 1

:save_dir
call :make_backup || exit /b 1
xcopy /e /i /q /y "%~1" "%BK%\%~nx1" >nul 2>&1 && exit /b 0
echo    Couldn't save a copy of "%~1", so it wasn't replaced.
set "RC=1"
exit /b 1

:make_backup
if exist "%BK%\" exit /b 0
mkdir "%BK%" 2>nul
if exist "%BK%\" exit /b 0
echo    Couldn't make the backup folder "%BK%", so nothing here was changed.
set "RC=1"
exit /b 1

rem ---- Keep the newest 3 backups (only folders this installer named) --------------------------------
:prune
if not exist "%BKROOT%\" exit /b 0
for /f "skip=3 delims=" %%D in ('dir /b /ad /o-n "%BKROOT%\20??-??-??_*" 2^>nul') do rd /s /q "%BKROOT%\%%D" 2>nul
exit /b 0

rem ---- Is a file in use? (errorlevel 0: yes) ------------------------------------------------------
:in_use
if not exist "%~1" exit /b 1
2>nul (>>"%~1" (call )) && exit /b 1
exit /b 0

rem ---- Wait until none of these programs runs -------------------------------------------------------
:wait_closed
set "RUNNING="
for %%E in (%*) do tasklist /nh /fi "imagename eq %%~E" 2>nul | find /i "%%~E" >nul && set "RUNNING=%%~E"
if not defined RUNNING exit /b 0
echo.
echo  %RUNNING% is running. Close the game first: its files can't be replaced while it runs.
if defined YES set "RC=1" & exit /b 1
echo  Close it, then press a key here to go on (or close this window to stop).
pause >nul
goto wait_closed
