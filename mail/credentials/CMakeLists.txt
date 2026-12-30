find_package(PkgConfig REQUIRED)
pkg_check_modules(SIGNON REQUIRED libsignon-qt6)
pkg_check_modules(ACCOUNTS REQUIRED accounts-qt6)
pkg_check_modules(QMFSERVER REQUIRED QmfMessageServer-qt6)
pkg_check_modules(QMFCLIENT REQUIRED QmfClient-qt6)

add_library(googlemailcredentials MODULE
    googlemailcredentials.cpp
    googlemailcredentials.h
    googlemailcredentialsplugin.cpp
    googlemailcredentialsplugin.h
)

target_include_directories(googlemailcredentials PRIVATE
    ${SIGNON_INCLUDE_DIRS}
    ${ACCOUNTS_INCLUDE_DIRS}
    ${QMFSERVER_INCLUDE_DIRS}
    ${QMFCLIENT_INCLUDE_DIRS}
)

target_link_libraries(googlemailcredentials PRIVATE
    Qt6::Core
    ${SIGNON_LIBRARIES}
    ${ACCOUNTS_LIBRARIES}
    ${QMFSERVER_LIBRARIES}
    ${QMFCLIENT_LIBRARIES}
)

target_compile_options(googlemailcredentials PRIVATE
    ${SIGNON_CFLAGS_OTHER} ${ACCOUNTS_CFLAGS_OTHER}
    ${QMFSERVER_CFLAGS_OTHER} ${QMFCLIENT_CFLAGS_OTHER}
)

install(TARGETS googlemailcredentials LIBRARY
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/qt6/plugins/messagingframework/messagecredentials
)
