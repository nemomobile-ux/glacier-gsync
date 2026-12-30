cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network DBus Sql)
find_package(PkgConfig REQUIRED)
pkg_check_modules(BUTEO REQUIRED buteosyncfw6)
pkg_check_modules(ACCOUNTS REQUIRED accounts-qt6)
pkg_check_modules(QMFCLIENT REQUIRED QmfClient-qt6)

add_library(googlemail-client MODULE
    src/googlemailclient.cpp
    src/googlemailsyncer.cpp
    src/googlemailclient.h
    src/googlemailsyncer.h
)

target_include_directories(googlemail-client PRIVATE
    ${BUTEO_INCLUDE_DIRS}
    ${ACCOUNTS_INCLUDE_DIRS}
    ${QMFCLIENT_INCLUDE_DIRS}
)

target_link_libraries(googlemail-client PRIVATE
    Qt6::Core Qt6::Network Qt6::DBus Qt6::Sql
    ${BUTEO_LIBRARIES}
    ${ACCOUNTS_LIBRARIES}
    ${QMFCLIENT_LIBRARIES}
)

target_compile_options(googlemail-client PRIVATE ${BUTEO_CFLAGS_OTHER} ${ACCOUNTS_CFLAGS_OTHER} ${QMFCLIENT_CFLAGS_OTHER})

install(TARGETS googlemail-client LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/buteo-plugins-qt6/oopp)
install(FILES src/xmls/client/googlemail.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/client)
install(FILES src/xmls/sync/google.Mail.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/sync)

add_subdirectory(credentials)
