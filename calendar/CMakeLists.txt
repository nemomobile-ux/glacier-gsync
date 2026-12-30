cmake_minimum_required(VERSION 3.16)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network DBus Sql)
find_package(KF6CalendarCore REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(BUTEO REQUIRED buteosyncfw6)
pkg_check_modules(ACCOUNTS REQUIRED accounts-qt6)
pkg_check_modules(MKCAL REQUIRED libmkcal-qt6)

add_library(googlecalendar-client MODULE
    src/googlecalendarclient.cpp
    src/googlecalendarsyncer.cpp
    src/googlecalendarclient.h
    src/googlecalendarsyncer.h
)

target_include_directories(googlecalendar-client PRIVATE
    ${BUTEO_INCLUDE_DIRS}
    ${ACCOUNTS_INCLUDE_DIRS}
    ${MKCAL_INCLUDE_DIRS}
)

target_link_libraries(googlecalendar-client PRIVATE
    Qt6::Core Qt6::Network Qt6::DBus Qt6::Sql
    KF6::CalendarCore
    ${BUTEO_LIBRARIES}
    ${ACCOUNTS_LIBRARIES}
    ${MKCAL_LIBRARIES}
)

target_compile_options(googlecalendar-client PRIVATE ${BUTEO_CFLAGS_OTHER} ${ACCOUNTS_CFLAGS_OTHER} ${MKCAL_CFLAGS_OTHER})

install(TARGETS googlecalendar-client LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/buteo-plugins-qt6/oopp)
install(FILES src/xmls/client/googlecalendar.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/client)
install(FILES src/xmls/sync/google.Calendars.xml DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/buteo/profiles/sync)
