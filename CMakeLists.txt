cmake_minimum_required(VERSION 3.20)
file(STRINGS VERSION APP_VERSION LIMIT_COUNT 1)
project(csv2json VERSION ${APP_VERSION} LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CJSON REQUIRED IMPORTED_TARGET libcjson)
pkg_check_modules(MHD REQUIRED IMPORTED_TARGET libmicrohttpd)
find_library(CSV_LIBRARY NAMES csv REQUIRED)

add_library(csvcore STATIC src/core.c)
target_include_directories(csvcore PUBLIC src)
target_link_libraries(csvcore PUBLIC PkgConfig::CJSON ${CSV_LIBRARY})

add_executable(csv2json src/main.c src/server.c)
target_compile_definitions(csv2json PRIVATE APP_VERSION="${PROJECT_VERSION}")
target_link_libraries(csv2json PRIVATE csvcore PkgConfig::MHD)

install(TARGETS csv2json RUNTIME DESTINATION bin)
install(FILES packaging/csv2json.conf DESTINATION /etc/csv2json)


include(CTest)
if(BUILD_TESTING)
    add_executable(test_core tests/test_core.c)
    target_link_libraries(test_core PRIVATE csvcore)
    add_test(NAME core COMMAND test_core)

    set(EXAMPLES ${PROJECT_SOURCE_DIR}/examples)
    add_test(NAME cli_version COMMAND csv2json --version)
    set_tests_properties(cli_version PROPERTIES
        PASS_REGULAR_EXPRESSION "csv2json ${PROJECT_VERSION}")
    add_test(NAME cli_convert
        COMMAND csv2json convert -d ";" ${EXAMPLES}/people_semicolon.csv)
    set_tests_properties(cli_convert PROPERTIES
        PASS_REGULAR_EXPRESSION "Санкт-Петербург. центр")
    add_test(NAME cli_bad_args COMMAND csv2json --no-such-option)
    set_tests_properties(cli_bad_args PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_no_file COMMAND csv2json convert no-such-file.csv)
    set_tests_properties(cli_no_file PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_serve_bad_port COMMAND csv2json serve)
    set_tests_properties(cli_serve_bad_port PROPERTIES WILL_FAIL TRUE
        ENVIRONMENT "APP_PORT=abc;CSV2JSON_CONF=${PROJECT_SOURCE_DIR}/packaging/csv2json.conf")

    # Тесты не зависят от /etc, а отчет санитайзера всегда проваливает тест
    set_tests_properties(cli_version cli_convert cli_bad_args cli_no_file PROPERTIES
        ENVIRONMENT "CSV2JSON_CONF=${PROJECT_SOURCE_DIR}/packaging/csv2json.conf")
    set_tests_properties(cli_version cli_convert PROPERTIES
        FAIL_REGULAR_EXPRESSION "Sanitizer;runtime error")
endif()
