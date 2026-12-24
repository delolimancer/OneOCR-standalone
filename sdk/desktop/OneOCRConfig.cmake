# Prebuilt desktop SDK. Point OneOCR_DIR at this directory.
if(TARGET OneOCR::Core)
    return()
endif()

function(_oneocr_import_sdk root)
    set(implib "")
    set(extra "")
    if(WIN32)
        set(core "${root}/bin/oneocr_core.dll")
        set(ort "${root}/bin/onnxruntime.dll")
        set(implib "${root}/lib/oneocr_core.lib")
        set(extra "${root}/bin/msvcp140.dll" "${root}/bin/msvcp140_1.dll"
                  "${root}/bin/vcruntime140.dll")
        if(EXISTS "${root}/bin/vcruntime140_1.dll")
            list(APPEND extra "${root}/bin/vcruntime140_1.dll")
        endif()
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set(core "${root}/lib/oneocr_core.so")
        set(ort "${root}/lib/libonnxruntime.so")
        set(extra "${root}/lib/libicuuc.so.72")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        set(core "${root}/lib/oneocr_core.dylib")
        set(ort "${root}/lib/libonnxruntime.dylib")
    else()
        message(FATAL_ERROR "OneOCR requires a Windows, Linux or macOS desktop SDK.")
    endif()
    foreach(path IN ITEMS "${root}/include/oneocr_core.h" "${root}/sdk/cpp/oneocr.hpp"
                          "${core}" "${ort}" ${implib} ${extra})
        if(NOT EXISTS "${path}")
            message(FATAL_ERROR "Missing ${path}. Extract the complete OneOCR SDK for the target OS and CPU.")
        endif()
    endforeach()

    get_filename_component(ort_name "${ort}" NAME)
    add_library(OneOCR::Core SHARED IMPORTED)
    set_target_properties(OneOCR::Core PROPERTIES
        IMPORTED_LOCATION "${core}"
        ONEOCR_ORT_NAME "${ort_name}"
        INTERFACE_INCLUDE_DIRECTORIES "${root}/include;${root}/sdk/cpp"
        ONEOCR_RUNTIME_FILES "${core};${ort};${extra}"
        ONEOCR_WORDLISTS "${root}/wordlists")
    if(WIN32)
        set_property(TARGET OneOCR::Core PROPERTY IMPORTED_IMPLIB "${implib}")
    endif()
endfunction()
_oneocr_import_sdk("${CMAKE_CURRENT_LIST_DIR}")

# Optional. Stage libraries next to the development executable after linking.
# Never copy model files. The consuming app owns its installation and signing rules.
function(oneocr_stage_runtime app)
    get_target_property(runtime OneOCR::Core ONEOCR_RUNTIME_FILES)
    foreach(path IN LISTS runtime)
        get_filename_component(realpath "${path}" REALPATH)
        get_filename_component(name "${path}" NAME)
        add_custom_command(TARGET "${app}" POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${realpath}" "$<TARGET_FILE_DIR:${app}>/${name}"
            VERBATIM)
    endforeach()
    # The word lists of the optional modes "best" and "lexicon".
    get_target_property(lists OneOCR::Core ONEOCR_WORDLISTS)
    if(EXISTS "${lists}/lexicon.oolx")
        add_custom_command(TARGET "${app}" POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_directory "${lists}" "$<TARGET_FILE_DIR:${app}>/wordlists"
            VERBATIM)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        set_property(TARGET "${app}" APPEND PROPERTY BUILD_RPATH "$ORIGIN")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        set_property(TARGET "${app}" APPEND PROPERTY BUILD_RPATH "@loader_path")
    endif()
endfunction()
