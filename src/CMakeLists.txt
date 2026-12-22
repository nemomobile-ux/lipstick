set(PACKAGE lipstick-qt6)

set(PUBLICHEADERS
    utilities/qobjectlistmodel.h
    utilities/closeeventeater.h
    touchscreen/touchscreen.h
    homeapplication.h
    homewindow.h
    lipstickglobal.h
    lipsticksettings.h
    lipstickdbus.h
    lipstickqmlpath.h
    components/launcheritem.h
    components/launchermodel.h
    components/launcherwatchermodel.h
    components/launchermonitor.h
    components/launcherdbus.h
    components/launcherfoldermodel.h
    compositor/lipstickcompositor.h
    compositor/lipstickcompositorwindow.h
    compositor/lipstickcompositorprocwindow.h
    compositor/lipstickkeymap.h
    compositor/windowmodel.h
    notifications/notificationmanager.h
    notifications/lipsticknotification.h
    notifications/notificationlistmodel.h
    notifications/notificationpreviewpresenter.h
    usbmodeselector.h
    localemanager.h
    shutdownscreen.h
    devicestate/displaystate.h
    devicestate/devicestate.h
    vpnagent.h)

set(HEADERS
    ${PUBLICHEADERS}
    3rdparty/synchronizelists.h
    bluetooth/bluetoothagent.h
    bluetooth/bluetoothobexagent.h
    compositor/fileserviceadaptor.h
    compositor/lipstickinputdevices.h
    compositor/lipstickkeymap.h
    compositor/lipstickrecorder.h
    compositor/windowpixmapitem.h
    compositor/windowproperty.h
    compositor/shaders/cornersurfacetexturematerial.h
    compositor/shaders/cornersurfacetextureshader.h
    compositor/shaders/opaquesurfacetexturematerial.h
    compositor/shaders/opaquesurfacetextureshader.h
    compositor/shaders/roundedclipmaterial.h
    compositor/shaders/roundedclipshader.h
    compositor/shaders/roundedmaterial.h
    compositor/shaders/roundedshader.h
    compositor/shaders/snapshottextureprovider.h
    compositor/shaders/surfacenode.h
    compositor/shaders/surfacetexturematerial.h
    compositor/shaders/surfacetextureshader.h
    notifications/categorydefinitionstore.h
    notifications/batterynotifier.h
    notifications/notificationfeedbackplayer.h
    notifications/androidprioritystore.h
    screenlock/screenlock.h
    touchscreen/touchscreen_p.h
    volume/volumecontrol.h
    volume/pulseaudiocontrol.h
    volume/pulseaudioprivateloop.h
    lipstickapi.h
    lipstickqmlpath.h
    screenshotservice.h
    qdbusxml2cpp_dbus_types.h
    notifications/thermalnotifier.h
    devicestate/devicestate_p.h
    devicestate/displaystate_p.h
    logging.h)

set(SOURCES
    bluetooth/bluetoothagent.cpp
    bluetooth/bluetoothobexagent.cpp
    homeapplication.cpp
    homewindow.cpp
    lipsticksettings.cpp
    lipstickqmlpath.cpp
    utilities/qobjectlistmodel.cpp
    utilities/closeeventeater.cpp
    components/launcheritem.cpp
    components/launchermodel.cpp
    components/launcherwatchermodel.cpp
    components/launchermonitor.cpp
    components/launcherdbus.cpp
    components/launcherfoldermodel.cpp
    compositor/fileserviceadaptor.cpp
    compositor/lipstickcompositor.cpp
    compositor/lipstickcompositorwindow.cpp
    compositor/lipstickcompositorprocwindow.cpp
    compositor/lipstickinputdevices.cpp
    compositor/lipstickkeymap.cpp
    compositor/lipstickrecorder.cpp
    compositor/lipstickfractionalscale.cpp
    compositor/lipstickxdgactivation.cpp
    compositor/windowmodel.cpp
    compositor/windowpixmapitem.cpp
    compositor/windowproperty.cpp
    compositor/shaders/cornersurfacetexturematerial.cpp
    compositor/shaders/cornersurfacetextureshader.cpp
    compositor/shaders/opaquesurfacetexturematerial.cpp
    compositor/shaders/opaquesurfacetextureshader.cpp
    compositor/shaders/roundedclipmaterial.cpp
    compositor/shaders/roundedclipshader.cpp
    compositor/shaders/roundedmaterial.cpp
    compositor/shaders/roundedshader.cpp
    compositor/shaders/snapshottextureprovider.cpp
    compositor/shaders/surfacenode.cpp
    compositor/shaders/surfacetexturematerial.cpp
    compositor/shaders/surfacetextureshader.cpp
    notifications/notificationmanager.cpp
    notifications/lipsticknotification.cpp
    notifications/categorydefinitionstore.cpp
    notifications/notificationlistmodel.cpp
    notifications/notificationpreviewpresenter.cpp
    notifications/batterynotifier.cpp
    notifications/androidprioritystore.cpp
    screenlock/screenlock.cpp
    touchscreen/touchscreen.cpp
    volume/volumecontrol.cpp
    volume/pulseaudiocontrol.cpp
    volume/pulseaudioprivateloop.cpp
    notifications/notificationfeedbackplayer.cpp
    usbmodeselector.cpp
    localemanager.cpp
    shutdownscreen.cpp
    vpnagent.cpp
    lipstickapi.cpp
    screenshotservice.cpp
    notifications/thermalnotifier.cpp
    devicestate/displaystate.cpp
    devicestate/devicestate.cpp
    logging.cpp
    connmanvpnagent.cpp)

add_definitions(-DLIPSTICK_BUILD_LIBRARY)
add_definitions(-DMESA_EGL_NO_X11_HEADERS)
add_definitions(-DQT_COMPOSITOR_QUICK)
add_definitions(-DEGL_NO_X11)
add_definitions(-Wfatal-errors)
add_definitions(-DVERSION="${CMAKE_PROJECT_VERSION}")

set_source_files_properties("${CMAKE_SOURCE_DIR}/src/net.connman.vpn.xml"
    PROPERTIES
    INCLUDE "qdbusxml2cpp_dbus_types.h"
    CLASSNAME "ConnmanVpnProxy")

qt_add_dbus_interface(SOURCES "${CMAKE_SOURCE_DIR}/src/net.connman.vpn.xml" "connmanvpnproxy")

qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/notifications/notificationmanager.xml"
    "notifications/notificationmanager.h"
    "NotificationManager"
    "notifications/notificationmanageradaptor"
    "NotificationManagerAdaptor")
qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/screenlock/screenlock.xml"
    "screenlock/screenlock.h"
    "ScreenLock"
    "screenlock/screenlockadaptor"
    "ScreenLockAdaptor")
qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/screenshotservice.xml"
    "screenshotservice.h"
    "ScreenshotService"
    "screenshotserviceadaptor"
    "ScreenshotServiceAdaptor")
qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/shutdownscreen.xml"
    "shutdownscreen.h"
    "ShutdownScreen"
    "shutdownscreenadaptor"
    "ShutdownScreenAdaptor")
qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/net.connman.vpn.Agent.xml"
    "vpnagent.h"
    "VpnAgent"
    "connmanvpnagent"
    "ConnmanVpnAgentAdaptor")
qt_add_dbus_adaptor(SOURCES "${CMAKE_SOURCE_DIR}/src/compositor/compositor.xml"
    "lipstickcompositor.h"
    "LipstickCompositor"
    "lipstickcompositoradaptor"
    "LipstickCompositorAdaptor")

add_library(${PACKAGE} SHARED ${SOURCES} ${HEADERS})

qt6_add_shaders(${PACKAGE} "shaders"
    PREFIX "/"
    BATCHABLE
    GLSL "100es,120,150,300es,330,440"
    FILES
        compositor/shaders/corner.vert
        compositor/shaders/corner.frag
        compositor/shaders/opaque.vert
        compositor/shaders/opaque.frag
        compositor/shaders/roundedclip.vert
        compositor/shaders/roundedclip.frag
)

set_target_properties(${PACKAGE}
    PROPERTIES VERSION ${CMAKE_PROJECT_VERSION}
    SOVERSION ${CMAKE_PROJECT_VERSION})

qt6_generate_wayland_protocol_server_sources(${PACKAGE}
    FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/../protocol/lipstick-recorder.xml
        ${WaylandProtocols_PREFIX}/share/wayland-protocols/staging/fractional-scale/fractional-scale-v1.xml
        ${WaylandProtocols_PREFIX}/share/wayland-protocols/staging/xdg-activation/xdg-activation-v1.xml
)

include_directories(utilities
    touchscreen
    components
    compositor
    3rdparty
    devicestate
    ${CMAKE_CURRENT_BINARY_DIR}/notifications
    ${CMAKE_CURRENT_BINARY_DIR}/screenlock
    ${CMAKE_CURRENT_BINARY_DIR})

if(CONTENTACTION_FOUND)
    target_link_libraries(${PACKAGE} PUBLIC PkgConfig::CONTENTACTION)
endif()

target_link_libraries(${PACKAGE} PUBLIC
    Qt6::DBus
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickPrivate
    Qt6::Sql
    Qt6::Gui
    Qt6::QuickPrivate
    Qt6::Sensors
    Qt6::ShaderTools
    Qt6::WaylandCompositor
    Qt6::WaylandCompositorPrivate
    PkgConfig::DBUS
    PkgConfig::DSME_DBUS
    PkgConfig::KEEPALIVE
    PkgConfig::LIBRESOURCE
    PkgConfig::LIBSYSTEMD
    PkgConfig::MLITE
    PkgConfig::MCE
    PkgConfig::MCE_QT
    PkgConfig::NEMODEVICELOCK
    PkgConfig::NEMOCONNECTIVITY
    PkgConfig::NGF_QT6
    PkgConfig::THERMALMANAGER_DBUS
    PkgConfig::SYSTEMSETTINGS
    PkgConfig::TIMED_QT
    PkgConfig::WAYLAND_SERVER
    PkgConfig::USB_MODED_QT
    PkgConfig::PULSE
    KF6::BluezQt
    -lrt -lEGL)

configure_file(${PACKAGE}.pc.in ${PACKAGE}.pc @ONLY)

# Translations
file(GLOB TS_FILES ../i18n/*.ts)
qt_add_lupdate(${PACKAGE} ${TS_FILES} no_check_exist)
qt6_add_translation(QM_FILES ${TS_FILES})
add_custom_target(translations DEPENDS ${QM_FILES})
add_dependencies(lipstick-qt6 translations)

# Engineering English: the //% texts of all qtTrId() ids. HomeApplication loads lipstick_eng_en.qm before the
# language file, so a language without a lipstick translation (en_US) shows English instead of the ids.
file(GLOB_RECURSE ENG_EN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.qml)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.qm
    COMMAND Qt6::lupdate -silent -locations none ${CMAKE_CURRENT_SOURCE_DIR}
        -ts ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.ts
    COMMAND Qt6::lrelease -silent ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.ts
        -qm ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.qm
    DEPENDS ${ENG_EN_SOURCES})
add_custom_target(eng_en ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.qm)

install(TARGETS ${PACKAGE} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES ${PUBLICHEADERS} DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/lipstick-qt6)
install(FILES lipstick.conf DESTINATION /etc/dbus-1/system.d)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/${PACKAGE}.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
install(DIRECTORY notificationcategories/
    DESTINATION ${CMAKE_INSTALL_DATADIR}/lipstick/notificationcategories
    FILES_MATCHING PATTERN "*.conf")
install(FILES androidnotificationpriorities DESTINATION ${CMAKE_INSTALL_DATADIR}/lipstick)
install(FILES ${QM_FILES} ${CMAKE_CURRENT_BINARY_DIR}/lipstick_eng_en.qm
    DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/translations)
