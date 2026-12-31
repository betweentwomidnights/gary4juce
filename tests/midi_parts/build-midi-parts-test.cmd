@echo off
rem Builds and runs midi_parts_test.cpp against the plugin's Debug shared-code library. Build the
rem library first: MSBuild Builds\VisualStudio2022\gary4juce_SharedCode.vcxproj /p:Configuration=Debug /p:Platform=x64
rem Usage: build-midi-parts-test.cmd test-folder dettato-packages song.wav [stems-models-folder]
rem dettato-packages holds the release zips, their SHA256SUMS and dettato-f16.gguf, or is "release" to download what the
rem plugin downloads. With a stems-models-folder that has htdemucs, it also downloads the pinned stems.cpp runtime from
rem GitHub and transcribes the song's stems.
rem With "show" for the stems-models-folder it opens the editor in a window instead, to click through by hand.
setlocal enabledelayedexpansion
call "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1

set "HERE=%~dp0"
set "ROOT=%HERE%..\.."
set "OUT=%TEMP%\gary-midi-parts-test"
if not exist "%OUT%" mkdir "%OUT%"
rem The editor checks only run against an isolated storage folder, never the user's session.
set "GARY4JUCE_STORAGE_TEST_DIRECTORY=%~1"
set "GARY4JUCE_DETTATO_PACKAGE_DIR="
if /i not "%~2"=="release" set "GARY4JUCE_DETTATO_PACKAGE_DIR=%~2"

set "DEFS=/D_DEBUG /DDEBUG /DWIN32 /D_WINDOWS /D_CRT_SECURE_NO_WARNINGS"
set "DEFS=%DEFS% /DJUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 /DJUCE_STRICT_REFCOUNTEDPOINTER=1"
set "DEFS=%DEFS% /DJUCE_STANDALONE_APPLICATION=1 /DJUCE_VST3_CAN_REPLACE_VST2=0"
for %%M in (juce_audio_basics juce_audio_devices juce_audio_formats juce_audio_processors juce_audio_utils juce_core juce_cryptography juce_data_structures juce_events juce_graphics juce_gui_basics juce_gui_extra) do (
    set "DEFS=!DEFS! /DJUCE_MODULE_AVAILABLE_%%M=1"
)

cl /nologo /MDd /std:c++17 /EHsc /Zc:__cplusplus /W3 %DEFS% ^
   /I"%ROOT%\JuceLibraryCode" /I"%ROOT%\..\JUCE\modules" ^
   /Fo"%OUT%\\" /Fe"%OUT%\midi_parts_test.exe" "%HERE%midi_parts_test.cpp" ^
   "%ROOT%\Builds\VisualStudio2022\x64\Debug\Shared Code\gary4juce.lib" ^
   /link /SUBSYSTEM:CONSOLE kernel32.lib user32.lib gdi32.lib winmm.lib comdlg32.lib advapi32.lib ^
   shell32.lib ole32.lib oleaut32.lib uuid.lib wininet.lib ws2_32.lib version.lib imm32.lib ^
   rpcrt4.lib shlwapi.lib dxgi.lib d2d1.lib dwrite.lib windowscodecs.lib setupapi.lib
if errorlevel 1 exit /b 1

"%OUT%\midi_parts_test.exe" "%~1" "%~2" "%~3" "%~4"
exit /b %errorlevel%
