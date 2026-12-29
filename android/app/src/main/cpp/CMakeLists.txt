cmake_minimum_required(VERSION 3.22)
project(paddisplay CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_library(paddisplay SHARED jni.cpp instant_display.cpp egl.cpp frame_images.cpp front_buffer.cpp gl_program.cpp patches.cpp patch_codec.cpp patch_draw.cpp patch_order.cpp scene.cpp)
target_compile_options(paddisplay PRIVATE -Wall -Wextra -Werror -fno-exceptions -fno-rtti -fvisibility=hidden)
# Android 15 devices can have 16 KB memory pages.
target_link_options(paddisplay PRIVATE -Wl,-z,max-page-size=16384)
target_link_libraries(paddisplay EGL GLESv3 android mediandk nativewindow log)
