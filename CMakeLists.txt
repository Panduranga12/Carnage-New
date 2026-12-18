cmake_minimum_required(VERSION 3.22)

project(CarnageNew LANGUAGES CXX)

if(NOT WIN32)
  add_compile_definitions(_GLIBCXX_USE_CXX11_ABI=0)
endif()

set(RLBOT_CPP_ENABLE_LTO OFF CACHE BOOL "" FORCE)
add_subdirectory(cpp-interface EXCLUDE_FROM_ALL)

if(NOT DEFINED LIBTORCH_ROOT)
  if(WIN32)
    set(LIBTORCH_ROOT "$ENV{LOCALAPPDATA}/RLBot5/bots/torch-archive/torch")
  else()
    message(FATAL_ERROR "LIBTORCH_ROOT not set. Pass -DLIBTORCH_ROOT=<path/to/torch-archive/torch>.")
  endif()
endif()

set(Torch_DIR "${LIBTORCH_ROOT}/share/cmake/Torch")
if(NOT EXISTS "${Torch_DIR}/TorchConfig.cmake")
  message(FATAL_ERROR "Could not find TorchConfig.cmake at: ${Torch_DIR}/TorchConfig.cmake")
endif()
find_package(Torch REQUIRED CONFIG)

add_executable(CarnageCore
  src/RLBotClient.cpp
  src/RLBotClient.h
  src/RLBotMain.cpp
  src/CarnageAction.h
  src/CarnagePolicy.h
  src/DefaultObsPadded.h
  src/Types.h
)

target_compile_features(CarnageCore PRIVATE cxx_std_20)
target_include_directories(CarnageCore PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_include_directories(CarnageCore SYSTEM PRIVATE ${TORCH_INCLUDE_DIRS})
target_link_libraries(CarnageCore PRIVATE RLBotCPP-static)

if(WIN32)
  target_link_libraries(CarnageCore PRIVATE
    "${LIBTORCH_ROOT}/lib/torch_cpu.lib"
    "${LIBTORCH_ROOT}/lib/c10.lib"
  )
  target_compile_options(CarnageCore PRIVATE /utf-8 /bigobj)
else()
  target_link_libraries(CarnageCore PRIVATE
    "${LIBTORCH_ROOT}/lib/libtorch_cpu.so"
    "${LIBTORCH_ROOT}/lib/libc10.so"
    pthread
    dl
  )
  set_target_properties(CarnageCore PROPERTIES SKIP_BUILD_RPATH ON INSTALL_RPATH "")
endif()

add_executable(CarnageNew launcher/Launcher.cpp)
target_compile_features(CarnageNew PRIVATE cxx_std_20)
if(WIN32)
  set_target_properties(CarnageNew PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
  target_link_libraries(CarnageNew PRIVATE shell32)
endif()
