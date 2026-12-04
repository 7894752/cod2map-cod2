@echo off
rem Build cod2map.exe. Usage: build.bat <Vc7-folder> <PlatformSDK-folder> <DirectX-SDK-folder> <import-library-folder>
rem Example: build.bat "C:\Program Files\Microsoft Visual Studio .NET 2003\Vc7" C:\sdk\psdk2003sp1 C:\sdk\dxsdk_sum2004 C:\sdk\link_sdk
if "%~4"=="" (
  echo usage: build.bat ^<Vc7-folder^> ^<PlatformSDK-folder^> ^<DirectX-SDK-folder^> ^<import-library-folder^>
  exit /b 2
)
python -I "%~dp0build.py" --vc7 "%~1" --sdk "%~2" --dxsdk "%~3" --link-sdk "%~4" --strict-sources --identical
