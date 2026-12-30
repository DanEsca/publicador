cmake_minimum_required(VERSION 3.22)
project(subida_youtube VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de compilación" FORCE)
endif()

option(SUBIDA_WERROR "Las advertencias detienen la compilación" OFF)
option(SUBIDA_SANITIZE "AddressSanitizer y UBSan" OFF)
option(SUBIDA_BUILD_TESTS "Compilar las pruebas" ON)

find_package(CURL 7.85 REQUIRED)            # HTTP y TLS
find_package(nlohmann_json 3.10 REQUIRED)   # leer y escribir JSON

add_library(subida_warnings INTERFACE)
target_compile_options(subida_warnings INTERFACE
  -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wdeprecated-declarations
  $<$<BOOL:${SUBIDA_WERROR}>:-Werror>)

if(SUBIDA_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=address,undefined)
endif()

add_library(subida STATIC src/http.cpp src/oauth.cpp src/schedule.cpp src/uploader.cpp src/video_text.cpp)
target_include_directories(subida PUBLIC include)
target_link_libraries(subida
  PUBLIC CURL::libcurl
  PRIVATE nlohmann_json::nlohmann_json subida_warnings)

add_executable(subir apps/subir.cpp)
target_link_libraries(subir PRIVATE subida nlohmann_json::nlohmann_json subida_warnings)

if(SUBIDA_BUILD_TESTS)
  enable_testing()
  add_executable(video_text_test tests/video_text_test.cpp)
  target_link_libraries(video_text_test PRIVATE subida subida_warnings)
  add_test(NAME texto COMMAND video_text_test)

  add_executable(schedule_test tests/schedule_test.cpp)
  target_link_libraries(schedule_test PRIVATE subida subida_warnings)
  add_test(NAME hora COMMAND schedule_test)

  find_package(Python3 COMPONENTS Interpreter)
  if(Python3_FOUND)
    # Cada caso levanta su propio YouTube de mentira en 127.0.0.1.
    add_test(NAME servidor_falso
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/integracion.py $<TARGET_FILE:subir>)
  else()
    message(STATUS "Sin Python 3: se omiten las pruebas contra el servidor falso")
  endif()

  find_program(BASH_EXE bash)
  find_program(JQ_EXE jq)
  if(BASH_EXE AND JQ_EXE)
    add_test(NAME guiones_de_github
      COMMAND ${BASH_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/guiones.sh ${CMAKE_CURRENT_SOURCE_DIR}/scripts)
  endif()
endif()
