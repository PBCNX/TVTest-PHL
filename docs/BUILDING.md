# Building TVTest-PHL

From a fresh clone, in a Visual Studio 2022 developer prompt (Build Tools with the C++ workload are
enough):

```text
git clone --recursive https://github.com/PBCNX/TVTest-PHL.git
cd TVTest-PHL
```

A fresh copy calls itself 0.1.1. Before the first build, write `-1` into
`src\TVTestBuildNumber.txt` so the first build is 0.1.0 (in PowerShell):

```powershell
Set-Content -LiteralPath src\TVTestBuildNumber.txt -Value -1 -Encoding ascii
```

Then build:

```text
msbuild src\LibISDB\Projects\LibISDB.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\LibISDBWindows.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\fdk-aac.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\liba52.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\libfaad.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\libmad.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\LibISDB\Projects\BaseClasses.vcxproj /p:Configuration=Release /p:Platform=x64
msbuild src\TVTest.sln -t:TVTest /p:Configuration=Release /p:Platform=x64
msbuild src\TVTest_en-US.vcxproj /p:Configuration=Release /p:Platform=x64
```

The results are in `src\x64\Release\`: `TVTest-PHL.exe`, `TVTest.en-US.dll` and
`TVTest_Image.dll`. Only the x64 Release configuration is supported.
