cmake_minimum_required(VERSION 3.21)
project(headunit VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/utf-8) # fontes em UTF-8 (acentos)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Quick QuickControls2 Multimedia)
find_package(Qt6 6.4 QUIET COMPONENTS Test)

qt_standard_project_setup()
if(QT_KNOWN_POLICY_QTP0001)
    qt_policy(SET QTP0001 OLD) # mantém os QML em qrc:/HeadUnit/
endif()

# ---- Núcleo (sem interface): HAL, mídia, controle do app, métricas -------------
qt_add_library(headunit_core STATIC
    src/hal/DrivingRules.h
    src/hal/VehicleHal.h src/hal/VehicleHal.cpp
    src/hal/SimulatedVehicleHal.h src/hal/SimulatedVehicleHal.cpp
    src/hal/RadioHal.h src/hal/RadioHal.cpp
    src/hal/SimulatedRadioHal.h src/hal/SimulatedRadioHal.cpp
    src/hal/PhoneHal.h src/hal/PhoneHal.cpp
    src/hal/SimulatedPhoneHal.h src/hal/SimulatedPhoneHal.cpp
    src/hal/BluetoothHal.h src/hal/BluetoothHal.cpp
    src/hal/SimulatedBluetoothHal.h src/hal/SimulatedBluetoothHal.cpp
    src/hal/VCard.h src/hal/VCard.cpp
    src/audio/Equalizer.h src/audio/Equalizer.cpp
    src/audio/CallAudioRouter.h src/audio/CallAudioRouter.cpp
    src/audio/PipeWireEqualizer.h src/audio/PipeWireEqualizer.cpp
    src/media/MediaLibrary.h src/media/MediaLibrary.cpp
    src/media/MediaPlayerController.h src/media/MediaPlayerController.cpp
    src/app/AppController.h src/app/AppController.cpp
    src/app/AppSettings.h src/app/AppSettings.cpp
    src/perf/PerfMonitor.h src/perf/PerfMonitor.cpp
    src/camera/CameraModel.h src/camera/CameraModel.cpp
    src/camera/Undistort.h src/camera/Undistort.cpp
    src/camera/Guidelines.h src/camera/Guidelines.cpp
    src/camera/SyntheticScene.h src/camera/SyntheticScene.cpp
    src/camera/CameraSettings.h src/camera/CameraSettings.cpp
    src/camera/ReverseCameraItem.h src/camera/ReverseCameraItem.cpp
    src/logo/LogoManager.h src/logo/LogoManager.cpp
    src/media/FolderTree.h
    src/projection/DongleProtocol.h src/projection/DongleProtocol.cpp
    src/projection/DongleTransport.h
    src/projection/SimulatedDongleTransport.h src/projection/SimulatedDongleTransport.cpp
    src/projection/H264Decoder.h src/projection/H264Decoder.cpp
    src/projection/ProjectionController.h src/projection/ProjectionController.cpp
    src/projection/ProjectionView.h src/projection/ProjectionView.cpp
)

# ---- Dongle CarPlay/Android Auto: USB real (libusb) e vídeo (FFmpeg), se houver --------
# Linux: pelo pkg-config. Windows (MSVC, sem pkg-config): pastas dos pacotes prontos em
# HEADUNIT_LIBUSB_ROOT (libusb-1.0.x.7z oficial) e HEADUNIT_FFMPEG_ROOT (FFmpeg "shared" com
# include/, lib/ e bin/). Ver docs/dongle.md.
set(HEADUNIT_LIBUSB_ROOT "" CACHE PATH "Pasta do libusb (pacote oficial extraído)")
set(HEADUNIT_FFMPEG_ROOT "" CACHE PATH "Pasta do FFmpeg compartilhado (include, lib, bin)")
option(HEADUNIT_DEPS_PKGCONFIG "Procurar libusb/FFmpeg pelo pkg-config (OFF testa o caminho do Windows)" ON)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND AND HEADUNIT_DEPS_PKGCONFIG)
    pkg_check_modules(LIBUSB IMPORTED_TARGET libusb-1.0)
    pkg_check_modules(FFMPEG IMPORTED_TARGET libavcodec libavutil libswscale)
endif()
set(HEADUNIT_RUNTIME_DLLS "")
if(LIBUSB_FOUND)
    set(HEADUNIT_LIBUSB_TARGET PkgConfig::LIBUSB)
elseif(HEADUNIT_LIBUSB_ROOT)
    find_path(HEADUNIT_LIBUSB_INCLUDE libusb.h HINTS ${HEADUNIT_LIBUSB_ROOT}
              PATH_SUFFIXES include include/libusb-1.0 NO_DEFAULT_PATH)
    find_library(HEADUNIT_LIBUSB_LIB NAMES libusb-1.0 usb-1.0 HINTS ${HEADUNIT_LIBUSB_ROOT}
                 PATH_SUFFIXES VS2022/MS64/dll VS2019/MS64/dll MS64/dll lib NO_DEFAULT_PATH)
    if(HEADUNIT_LIBUSB_INCLUDE AND HEADUNIT_LIBUSB_LIB)
        add_library(headunit_libusb INTERFACE IMPORTED)
        set_target_properties(headunit_libusb PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${HEADUNIT_LIBUSB_INCLUDE}"
            INTERFACE_LINK_LIBRARIES "${HEADUNIT_LIBUSB_LIB}")
        set(HEADUNIT_LIBUSB_TARGET headunit_libusb)
        set(LIBUSB_FOUND TRUE)
        get_filename_component(_libusb_dir "${HEADUNIT_LIBUSB_LIB}" DIRECTORY)
        file(GLOB _dlls "${_libusb_dir}/*.dll")
        list(APPEND HEADUNIT_RUNTIME_DLLS ${_dlls})
    endif()
endif()
if(FFMPEG_FOUND)
    set(HEADUNIT_FFMPEG_TARGET PkgConfig::FFMPEG)
elseif(HEADUNIT_FFMPEG_ROOT)
    find_path(HEADUNIT_FFMPEG_INCLUDE libavcodec/avcodec.h HINTS ${HEADUNIT_FFMPEG_ROOT} PATH_SUFFIXES include NO_DEFAULT_PATH)
    set(_ff_libs "")
    foreach(_lib avcodec avutil swscale)
        find_library(HEADUNIT_FFMPEG_${_lib} NAMES ${_lib} HINTS ${HEADUNIT_FFMPEG_ROOT} PATH_SUFFIXES lib NO_DEFAULT_PATH)
        list(APPEND _ff_libs ${HEADUNIT_FFMPEG_${_lib}})
    endforeach()
    if(HEADUNIT_FFMPEG_INCLUDE AND HEADUNIT_FFMPEG_avcodec AND HEADUNIT_FFMPEG_avutil AND HEADUNIT_FFMPEG_swscale)
        add_library(headunit_ffmpeg INTERFACE IMPORTED)
        set_target_properties(headunit_ffmpeg PROPERTIES
            INTERFACE_INCLUDE_DIRECTORIES "${HEADUNIT_FFMPEG_INCLUDE}"
            INTERFACE_LINK_LIBRARIES "${_ff_libs}")
        set(HEADUNIT_FFMPEG_TARGET headunit_ffmpeg)
        set(FFMPEG_FOUND TRUE)
        file(GLOB _dlls "${HEADUNIT_FFMPEG_ROOT}/bin/*.dll")
        list(APPEND HEADUNIT_RUNTIME_DLLS ${_dlls})
    endif()
endif()
if(LIBUSB_FOUND)
    target_sources(headunit_core PRIVATE src/projection/UsbDongleTransport.h src/projection/UsbDongleTransport.cpp)
    target_compile_definitions(headunit_core PUBLIC HEADUNIT_HAVE_LIBUSB)
    target_link_libraries(headunit_core PUBLIC ${HEADUNIT_LIBUSB_TARGET})
    message(STATUS "Dongle USB: libusb encontrada")
else()
    message(STATUS "Dongle USB: sem libusb (só dongle simulado)")
endif()
if(FFMPEG_FOUND)
    target_compile_definitions(headunit_core PUBLIC HEADUNIT_HAVE_FFMPEG)
    target_link_libraries(headunit_core PUBLIC ${HEADUNIT_FFMPEG_TARGET})
    message(STATUS "Vídeo H.264: FFmpeg encontrado")
else()
    message(STATUS "Vídeo H.264: sem FFmpeg (vídeo do dongle real não será decodificado)")
endif()
# ---- Telefone real (oFono/BlueZ via D-Bus): só no Linux --------------------------------
option(HEADUNIT_PHONE_DBUS "Telefone real via oFono/obexd (D-Bus)" ON)
if(UNIX AND NOT APPLE AND HEADUNIT_PHONE_DBUS)
    find_package(Qt6 6.4 QUIET COMPONENTS DBus)
endif()
if(HEADUNIT_PHONE_DBUS AND TARGET Qt6::DBus)
    target_sources(headunit_core PRIVATE
        src/hal/OfonoTypes.h
        src/hal/OfonoPhoneHal.h src/hal/OfonoPhoneHal.cpp
        src/hal/PbapClient.h src/hal/PbapClient.cpp
        src/hal/BluezBluetoothHal.h src/hal/BluezBluetoothHal.cpp)
    target_compile_definitions(headunit_core PUBLIC HEADUNIT_HAVE_DBUS)
    target_link_libraries(headunit_core PUBLIC Qt6::DBus)
    message(STATUS "Telefone: oFono/PBAP via D-Bus disponível")
else()
    message(STATUS "Telefone: sem D-Bus (só telefone simulado)")
endif()
target_include_directories(headunit_core PUBLIC src)
target_link_libraries(headunit_core PUBLIC Qt6::Core Qt6::Gui Qt6::Quick Qt6::Multimedia)
if(WIN32)
    target_link_libraries(headunit_core PUBLIC psapi)
    # libusb.h inclui windows.h: sem as macros min/max e o resto do windows.h.
    target_compile_definitions(headunit_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# ---- Aplicativo -----------------------------------------------------------------
qt_add_executable(headunit src/main.cpp)
target_compile_definitions(headunit PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")

set(QML_FILES
    qml/Main.qml
    qml/Theme.qml
    qml/StatusBar.qml
    qml/NavRail.qml
    qml/HomePage.qml
    qml/MediaPage.qml
    qml/RadioPage.qml
    qml/VehiclePage.qml
    qml/ProjectionPage.qml
    qml/SettingsPage.qml
    qml/PhonePage.qml
    qml/CallOverlay.qml
    qml/EqualizerPage.qml
    qml/CameraSetupPage.qml
    qml/BootSplash.qml
    qml/DefaultLogo.qml
    qml/ReverseCameraOverlay.qml
    qml/PowerOffOverlay.qml
    qml/SimulatorWindow.qml
    qml/Card.qml
    qml/IconButton.qml
    qml/BluetoothPage.qml
    qml/PairingDialog.qml
)
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(f ${QML_FILES})
    get_filename_component(name ${f} NAME)
    set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()

set_source_files_properties(qml/images/boot_logo.jpg PROPERTIES QT_RESOURCE_ALIAS boot_logo.jpg)
qt_add_qml_module(headunit
    URI HeadUnit
    VERSION 1.0
    QML_FILES ${QML_FILES}
    RESOURCES qml/images/boot_logo.jpg
)
target_link_libraries(headunit PRIVATE headunit_core Qt6::Quick Qt6::QuickControls2 Qt6::Multimedia)
# Windows: copia as DLLs do libusb/FFmpeg para junto do .exe (e dos testes, na mesma pasta).
if(HEADUNIT_RUNTIME_DLLS)
    add_custom_command(TARGET headunit POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${HEADUNIT_RUNTIME_DLLS} $<TARGET_FILE_DIR:headunit>
        COMMENT "Copiando DLLs do libusb/FFmpeg")
endif()

# ---- Testes ---------------------------------------------------------------------
if(TARGET Qt6::Test)
    enable_testing()
    foreach(t tst_radio tst_driving_rules tst_media_library tst_camera tst_logo_folders tst_phone_eq tst_dongle tst_vcard tst_screen tst_call_audio tst_pw_equalizer)
        qt_add_executable(${t} tests/${t}.cpp)
        target_link_libraries(${t} PRIVATE headunit_core Qt6::Test)
        add_test(NAME ${t} COMMAND ${t})
        set_tests_properties(${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
    # oFono e obexd falsos num D-Bus de sessão próprio (dbus-run-session), sem Bluetooth.
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(HEADUNIT_PHONE_DBUS AND TARGET Qt6::DBus AND DBUS_RUN_SESSION)
        qt_add_executable(tst_ofono tests/tst_ofono.cpp)
        target_link_libraries(tst_ofono PRIVATE headunit_core Qt6::Test Qt6::DBus)
        add_test(NAME tst_ofono COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_ofono>)
        set_tests_properties(tst_ofono PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        qt_add_executable(tst_bluez tests/tst_bluez.cpp)
        target_link_libraries(tst_bluez PRIVATE headunit_core Qt6::Test Qt6::DBus)
        add_test(NAME tst_bluez COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_bluez>)
        set_tests_properties(tst_bluez PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
