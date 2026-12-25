@echo off
cd /d %~dp0
set headerfile=TVTestVersionHash.h
set buildnumberfile=TVTestBuildNumber.txt
for /f "usebackq tokens=*" %%i in (`git rev-parse --short HEAD`) do set hash=%%i

rem The commit hash the About box shows. Refreshed only when it differs, and the test is
rem written as "if errorlevel" rather than %errorlevel%: inside a parenthesised block the
rem latter is expanded when the block is parsed, which silently kept an old hash in place.
if "%hash%"=="" goto nobuild
find "%hash%" %headerfile% >nul
if errorlevel 1 (
	echo #define VERSION_HASH_A "%hash%">%headerfile%
)
goto buildnumber

:nobuild
if exist %headerfile% del %headerfile%

:buildnumber
rem The port's own build number: bumped on every build of this project, kept next to
rem the sources and deliberately not tracked, like the hash above. It is the Z in
rem TVTest-PHL x.y.Z, so nobody has to remember to raise it.
set buildnumber=0
if exist %buildnumberfile% (
	for /f "usebackq tokens=*" %%i in ("%buildnumberfile%") do set buildnumber=%%i
)
set /a buildnumber=%buildnumber%+1
>%buildnumberfile% echo %buildnumber%
>TVTestBuildNumber.h echo #define TVTEST_BUILD_NUMBER %buildnumber%
exit /b 0
