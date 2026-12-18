# Build smoke tests for this desktop binary package.
cmake_minimum_required(VERSION 3.18)
project(OneOCRExamples LANGUAGES C CXX)
include("${CMAKE_CURRENT_SOURCE_DIR}/OneOCRConfig.cmake")

add_executable(oneocr_c sdk/c/example.c)
add_executable(oneocr_cpp sdk/cpp/example.cpp)
target_compile_features(oneocr_cpp PRIVATE cxx_std_17)
foreach(app IN ITEMS oneocr_c oneocr_cpp)
    target_link_libraries("${app}" PRIVATE OneOCR::Core)
    # A generator expression keeps multi-config generators from adding another folder.
    set_target_properties("${app}" PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out$<0:>")
    oneocr_stage_runtime("${app}")
endforeach()

# Both apps share an output directory. Serialize the post-build runtime copies.
add_dependencies(oneocr_cpp oneocr_c)

set(ONEOCR_MODEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/model" CACHE PATH "Local OneOCR model directory")
enable_testing()
get_target_property(ort_name OneOCR::Core ONEOCR_ORT_NAME)
foreach(app IN ITEMS oneocr_c oneocr_cpp)
    add_test(NAME "${app}" COMMAND "${app}" "${ONEOCR_MODEL_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/selftest/images/en_small_line.ppm"
        "$<TARGET_FILE_DIR:${app}>/${ort_name}")
    set_tests_properties("${app}" PROPERTIES PASS_REGULAR_EXPRESSION "Small single line 42")
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_tests_properties("${app}" PROPERTIES ENVIRONMENT
            "ONEOCR_ICU_LIB=${CMAKE_BINARY_DIR}/out/libicuuc.so.72")
    endif()
endforeach()
