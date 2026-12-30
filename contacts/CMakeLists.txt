cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network DBus Sql)
find_package(PkgConfig REQUIRED)
pkg_check_modules(BUTEO REQUIRED buteosyncfw6)
pkg_check_modules(ACCOUNTS REQUIRED accounts-qt6)
pkg_check_modules(QTCONTACTS REQUIRED Qt6Contacts)

add_library(googlecontacts-client MODULE
    src/googlecontactsclient.cpp
    src/googlecontactssyncer.cpp
    src/googlecontactsclient.h
    src/googlecontactssyncer.h
)

target_include_directories(googlecontacts-client PRIVATE
    ${BUTEO_INCLUDE_DIRS}
    ${ACCOUNTS_INCLUDE_DIRS}
    ${QTCONTACTS_INCLUDE_DIRS}
)

target_link_libraries(googlecontacts-client PRIVATE
    Qt6::Core Qt6::Network Qt6::DBus Qt6::Sql
    ${BUTEO_LIBRARIES}
    ${ACCOUNTS_LIBRARIES}
    ${QTCONTACTS_LIBRARIES}
)

target_compile_options(googlecontacts-client PRIVATE ${BUTEO_CFLAGS_OTHER} ${ACCOUNTS_CFLAGS_OTHER} ${QTCONTACTS_CFLAGS_OTHER})

install(TARGETS googlecontacts-client LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/buteo-plugins-qt6/oopp)
install(FILES src/xmls/client/googlecontacts.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/client)
install(FILES src/xmls/sync/google.Contacts.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/sync)
