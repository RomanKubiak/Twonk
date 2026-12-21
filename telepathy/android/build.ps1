# Telepathy for Android: writes the Projucer project, has Projucer make the Android Studio (Gradle)
# project from it, builds the APK with Gradle and puts it on the phone over adb.
#
#   powershell -ExecutionPolicy Bypass -File telepathy\android\build.ps1 [-Release] [-NoInstall] [-Run] [-Log]
#
# The build happens outside the repository (Gradle and an SMB share do not get on), in $Work. The
# sources stay here and are referred to where they are. See scripture/telepathy.md.
param(
    [switch]$Release,     # a release build (not signed for the store yet: debug is what installs)
    [switch]$NoInstall,   # build only
    [switch]$Run,         # start it on the phone after installing
    [switch]$Log,         # then follow its log (logcat, tag Telepathy) until Ctrl+C
    [string]$Work = "$env:USERPROFILE\Twonk-build\telepathy-android",
    [string]$Sdk = "C:\Android",
    [string]$Juce = "$env:USERPROFILE\Twonk-build\telepathy\_deps\juce-src",
    [string]$Asio = "$env:USERPROFILE\Twonk-build\telepathy\_deps\asio-src",
    [string]$Projucer = "$env:USERPROFILE\Twonk-build\projucer\extras\Projucer\Projucer_artefacts\Release\Projucer.exe"
)
$ErrorActionPreference = "Stop"

$here = $PSScriptRoot
$telepathy = (Resolve-Path "$here\..").Path
$brain = (Resolve-Path "$here\..\..\brain").Path
$env:JAVA_HOME = "$Sdk\jdk-17"
$env:ANDROID_HOME = $Sdk
$env:ANDROID_SDK_ROOT = $Sdk
$adb = "$Sdk\platform-tools\adb.exe"

foreach ($need in @($env:JAVA_HOME, "$Sdk\platforms\android-36", "$Sdk\ndk\28.1.13356709", "$Juce\modules", "$Asio\asio\include", $Projucer)) {
    if (-not (Test-Path $need)) { throw "missing: $need (see scripture/telepathy.md for the tools)" }
}

function Slash([string]$p) { return ($p -replace '\\', '/') }
function Esc([string]$s) { return [System.Security.SecurityElement]::Escape($s) }

# --- the Projucer project, with every path written out where it is ---
New-Item -ItemType Directory -Force $Work | Out-Null
$sources = @(
    @{ name = "Main.cpp";      path = "$here\Source\Main.cpp" },
    @{ name = "Audio.cpp";     path = "$here\Source\Audio.cpp" },
    @{ name = "SessionScreen.cpp"; path = "$here\Source\SessionScreen.cpp" },
    # the plugin's processor and its neon, used as they are: the session behaves as it does there
    @{ name = "Plugin.cpp";    path = "$telepathy\plugin\Source\Plugin.cpp" },
    @{ name = "Editor.cpp";    path = "$telepathy\plugin\Source\Editor.cpp" },
    @{ name = "Neon.cpp";      path = "$telepathy\plugin\Source\Neon.cpp" },
    @{ name = "LoopPlayer.cpp"; path = "$telepathy\plugin\Source\LoopPlayer.cpp" },
    @{ name = "LoopCapture.cpp"; path = "$telepathy\plugin\Source\LoopCapture.cpp" },
    @{ name = "Client.cpp";    path = "$telepathy\src\Client.cpp" },
    @{ name = "Protocol.cpp";  path = "$telepathy\src\Protocol.cpp" },
    @{ name = "Frame.cpp";     path = "$telepathy\src\Frame.cpp" },
    @{ name = "Auth.cpp";      path = "$telepathy\src\Auth.cpp" },
    @{ name = "Sha256.cpp";    path = "$brain\src\Sha256.cpp" }
)
$files = ($sources | ForEach-Object -Begin { $i = 0 } -Process {
    $i++; "      <FILE id=`"src$i`" name=`"$($_.name)`" compile=`"1`" resource=`"0`" file=`"$(Esc (Slash $_.path))`"/>"
}) -join "`n"
$headers = @("$here\Source", "$telepathy\plugin\Source", "$telepathy\include", "$brain\include", "$brain\third_party\json", "$Asio\asio\include") | ForEach-Object { Slash $_ }
$headerPath = Esc ($headers -join ";")
$modules = "juce_core", "juce_data_structures", "juce_events", "juce_graphics", "juce_gui_basics", "juce_gui_extra", "juce_opengl",
    "juce_audio_basics", "juce_audio_devices", "juce_audio_formats", "juce_audio_processors", "juce_cryptography"
$moduleList = ($modules | ForEach-Object { "    <MODULE id=`"$_`" showAllCode=`"1`" useLocalCopy=`"0`" useGlobalPath=`"0`"/>" }) -join "`n"
$modulePaths = ($modules | ForEach-Object { "        <MODULEPATH id=`"$_`" path=`"$(Esc (Slash "$Juce\modules"))`"/>" }) -join "`n"
$defines = "ASIO_STANDALONE=1&#10;ASIO_NO_DEPRECATED=1&#10;JUCE_WEB_BROWSER=0&#10;JUCE_USE_CURL=0"

$jucer = @"
<?xml version="1.0" encoding="UTF-8"?>
<JUCERPROJECT id="TpAndr" name="Telepathy" projectType="guiapp" version="0.1.0" bundleIdentifier="org.twonk.telepathy"
              companyName="twonk" cppLanguageStandard="20" jucerFormatVersion="1" displaySplashScreen="0"
              reportAppUsage="0" defines="$defines">
  <MAINGROUP id="grpMain" name="Telepathy">
    <GROUP id="grpSrc" name="Source">
$files
    </GROUP>
  </MAINGROUP>
  <MODULES>
$moduleList
  </MODULES>
  <JUCEOPTIONS JUCE_STRICT_REFCOUNTEDPOINTER="1"/>
  <EXPORTFORMATS>
    <ANDROIDSTUDIO targetFolder="Builds/Android" androidMinimumSDK="26" androidTargetSDK="36" androidInternetNeeded="1" microphonePermissionNeeded="1"
                   androidScreenOrientation="unspecified" androidTheme="@android:style/Theme.DeviceDefault.NoActionBar"
                   extraCompilerFlags="-fexceptions -frtti -include $(Esc (Slash "$Work\JuceLibraryCode\AppConfig.h"))" androidVersionCode="1">
      <CONFIGURATIONS>
        <CONFIGURATION isDebug="1" name="Debug" headerPath="$headerPath" androidArchitectures="arm64-v8a" optimisation="3"/>
        <CONFIGURATION isDebug="0" name="Release" headerPath="$headerPath" androidArchitectures="arm64-v8a" optimisation="3"/>
      </CONFIGURATIONS>
      <MODULEPATHS>
$modulePaths
      </MODULEPATHS>
    </ANDROIDSTUDIO>
  </EXPORTFORMATS>
</JUCERPROJECT>
"@
$jucerFile = "$Work\Telepathy.jucer"
Set-Content -Path $jucerFile -Value $jucer -Encoding UTF8
Write-Host "projucer: $jucerFile"
$said = & $Projucer --resave $jucerFile 2>&1 | Out-String   # its exit code is not 0 even when it saved
Write-Host $said.Trim()
if ($said -notmatch 'Finished saving: Android' -or -not (Test-Path "$Work\Builds\Android\app\CMakeLists.txt")) {
    throw "Projucer did not write the Android project"
}

# --- Gradle: the SDK where it is here, then the APK ---
$gradleDir = "$Work\Builds\Android"
Set-Content -Path "$gradleDir\local.properties" -Value ("sdk.dir=" + ($Sdk -replace '\\', '\\' -replace ':', '\:')) -Encoding ASCII
# Gradle signs a debug build with the usual Android debug key; make it once if it is not there yet
$debugKey = "$env:USERPROFILE\.android\debug.keystore"
if (-not (Test-Path $debugKey)) {
    New-Item -ItemType Directory -Force (Split-Path $debugKey) | Out-Null
    & "$env:JAVA_HOME\bin\keytool.exe" -genkeypair -v -keystore $debugKey -storepass android -alias androiddebugkey `
        -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US" | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "keytool could not make the debug key" }
}
Push-Location $gradleDir
try {
    $tasks = if ($Release) { "assembleRelease" } else { "assembleDebug" }
    & .\gradlew.bat --no-daemon $tasks
    if ($LASTEXITCODE -ne 0) { throw "gradle failed" }
} finally { Pop-Location }
$apk = Get-ChildItem "$gradleDir\app\build\outputs\apk" -Recurse -Filter *.apk | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $apk) { throw "no APK came out" }
Write-Host "apk: $($apk.FullName)"

if ($NoInstall) { return }
& $adb install -r $apk.FullName
if ($LASTEXITCODE -ne 0) { throw "adb could not install it: is the phone connected and allowed?" }
if ($Run -or $Log) {
    $activity = (& $adb shell cmd package resolve-activity --brief org.twonk.telepathy | Select-Object -Last 1).Trim()
    & $adb shell am start -n $activity | Out-Null
}
if ($Log) {
    & $adb logcat -s Telepathy:V JUCE:V AndroidRuntime:E DEBUG:E
}
