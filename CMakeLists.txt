cmake_minimum_required(VERSION 3.16)
project(glacier-gsync VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

add_subdirectory(calendar)
add_subdirectory(contacts)
add_subdirectory(mail)
