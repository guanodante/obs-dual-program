!define PRODUCT_NAME "OBS Dual Program Plugin"
!define PRODUCT_VERSION "1.0.0"
!define PRODUCT_PUBLISHER "StudioV"

Name "${PRODUCT_NAME} ${PRODUCT_VERSION}"
OutFile "OBS_DualProgram_Installer_x64.exe"
InstallDir "$PROGRAMFILES64\obs-studio"
RequestExecutionLevel admin

Page directory
Page instfiles

Section "MainSection" SEC01
  SetOutPath "$INSTDIR\obs-plugins\64bit"
  File "obs-dual-program.dll"

  SetOutPath "$INSTDIR\data\obs-plugins\obs-dual-program\locale"
  File /r "data\locale\*.ini"
SectionEnd
