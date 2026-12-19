cmake_minimum_required(VERSION 3.18)
project("rootaim")

add_library(rootaim SHARED main.cpp)

target_link_libraries(rootaim log android EGL GLESv2 m)
