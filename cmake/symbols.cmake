# 脚本模式：构建期按需复制或下载单个资产
if(CMAKE_SCRIPT_MODE_FILE)
    get_filename_component(_output_dir "${OUTPUT}" DIRECTORY)
    file(MAKE_DIRECTORY "${_output_dir}")

    if(FONT_DIR)
        set(_local "${FONT_DIR}/${SOURCE_NAME}")
        if(NOT EXISTS "${_local}")
            message(
                FATAL_ERROR
                "CREEPER_QT_SYMBOLS_FONT_DIR 中缺少文件：${_local}"
            )
        endif()
        if(NOT "${_local}" STREQUAL "${OUTPUT}")
            file(COPY_FILE "${_local}" "${OUTPUT}")
        endif()
        return()
    endif()

    if(EXISTS "${OUTPUT}")
        file(SHA256 "${OUTPUT}" _actual_sha256)
        if("${_actual_sha256}" STREQUAL "${SHA256}")
            file(TOUCH "${OUTPUT}")
            return()
        endif()
    endif()

    set(_temporary "${OUTPUT}.tmp")
    file(REMOVE "${_temporary}")

    foreach(_attempt RANGE 1 5)
        file(
            DOWNLOAD "${URL}" "${_temporary}"
            TLS_VERIFY ON
            STATUS _download_status
        )
        list(GET _download_status 0 _download_code)
        list(GET _download_status 1 _download_message)
        if(_download_code EQUAL 0)
            file(SHA256 "${_temporary}" _downloaded_sha256)
            if("${_downloaded_sha256}" STREQUAL "${SHA256}")
                file(RENAME "${_temporary}" "${OUTPUT}")
                return()
            endif()
            set(
                _download_message
                "SHA256 mismatch: ${_downloaded_sha256}, expected ${SHA256}"
            )
        endif()

        file(REMOVE "${_temporary}")
        if(_attempt LESS 5)
            execute_process(COMMAND "${CMAKE_COMMAND}" -E sleep 2)
        endif()
    endforeach()

    file(REMOVE "${_temporary}")
    message(
        FATAL_ERROR
        "下载 ${NAME} 失败：${URL}\nSHA256=${SHA256}\n${_download_message}"
    )
endif()

include_guard(GLOBAL)

# 通用的定义
set(CREEPER_QT_SYMBOLS_COMMIT "10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7")
set(CREEPER_QT_SYMBOLS_FONT_DIR "" CACHE PATH "可选的 Material Symbols 字体目录")
set(
    CREEPER_QT_SYMBOLS_CACHE_DIR
    "${CMAKE_BINARY_DIR}/_deps/creeper-qt-symbols"
    CACHE PATH "Material Symbols 下载缓存目录"
)

set(_cq_symbols_script "${CMAKE_CURRENT_LIST_FILE}")
set(
    _cq_symbols_base_url
    "https://raw.githubusercontent.com/google/material-design-icons/${CREEPER_QT_SYMBOLS_COMMIT}"
)
set(_cq_symbols_resource_prefix "/creeper-qt/symbols")
set(_cq_symbols_targets "")

function(_cq_symbols_add_resource_target name source_name resource_name url sha256)
    string(TOLOWER "${name}" _suffix)
    string(TOUPPER "${name}" _macro_suffix)
    set(_object_target "creeper-qt-symbols-${_suffix}-objects")
    set(_target "creeper-qt-symbols-${_suffix}")
    set(_output "${CREEPER_QT_SYMBOLS_CACHE_DIR}/${resource_name}")
    set(_resource_path ":${_cq_symbols_resource_prefix}/${resource_name}")

    set(_depends "${_cq_symbols_script}")
    if(CREEPER_QT_SYMBOLS_FONT_DIR)
        set(_local "${CREEPER_QT_SYMBOLS_FONT_DIR}/${source_name}")
        if(EXISTS "${_local}" AND NOT "${_local}" STREQUAL "${_output}")
            list(APPEND _depends "${_local}")
        endif()
    endif()

    add_custom_command(
        OUTPUT "${_output}"
        COMMAND
            "${CMAKE_COMMAND}"
            "-DNAME=${_suffix}"
            "-DSOURCE_NAME=${source_name}"
            "-DURL=${url}"
            "-DSHA256=${sha256}"
            "-DOUTPUT=${_output}"
            "-DFONT_DIR=${CREEPER_QT_SYMBOLS_FONT_DIR}"
            -P "${_cq_symbols_script}"
        DEPENDS ${_depends}
        COMMENT "Fetching Material Symbols asset: ${resource_name}"
        VERBATIM
    )

    add_library("${_object_target}" OBJECT EXCLUDE_FROM_ALL)
    add_library("${_target}" INTERFACE)
    add_library("creeper-qt::symbols::${_suffix}" ALIAS "${_target}")

    target_link_libraries("${_object_target}" PUBLIC Qt6::Core)
    target_link_libraries(
        "${_target}"
        INTERFACE
            "${_object_target}"
            "$<TARGET_OBJECTS:${_object_target}>"
    )
    target_compile_definitions(
        "${_target}"
        INTERFACE
            "CREEPER_QT_SYMBOLS_${_macro_suffix}=\"${_resource_path}\""
    )

    set_source_files_properties(
        "${_output}"
        PROPERTIES
            GENERATED TRUE
            QT_RESOURCE_ALIAS "${resource_name}"
    )
    qt_add_resources(
        "${_object_target}"
        "${_suffix}"
        PREFIX "${_cq_symbols_resource_prefix}"
        FILES "${_output}"
    )
endfunction()

_cq_symbols_add_resource_target(
    license
    "LICENSE"
    "LICENSE-Apache-2.0.txt"
    "${_cq_symbols_base_url}/LICENSE"
    "58d1e17ffe5109a7ae296caafcadfdbe6a7d176f0bc4ab01e12a689b0499d8bd"
)

# 针对某一特定字体的函数
function(_cq_symbols_add_font style sha256)
    string(TOLOWER "${style}" _suffix)
    set(
        _url
        "${_cq_symbols_base_url}/variablefont/MaterialSymbols${style}%5BFILL%2CGRAD%2Copsz%2Cwght%5D.ttf"
    )

    _cq_symbols_add_resource_target(
        "${_suffix}"
        "MaterialSymbols${style}[FILL,GRAD,opsz,wght].ttf"
        "MaterialSymbols${style}.ttf"
        "${_url}"
        "${sha256}"
    )
    target_link_libraries(
        "creeper-qt-symbols-${_suffix}"
        INTERFACE
            creeper-qt::symbols::license
    )

    list(APPEND _cq_symbols_targets "creeper-qt::symbols::${_suffix}")
    set(_cq_symbols_targets "${_cq_symbols_targets}" PARENT_SCOPE)
endfunction()

# 一种字体一个函数调用块
_cq_symbols_add_font(
    Outlined
    "f7837ba8573d9a7a74931618ced8307bc81f96d49af296bf6c8052c772ed5282"
)
_cq_symbols_add_font(
    Rounded
    "7e74e36533ccee12c2b81e75bfcf3ccf123d3bb7e7e46d65d94445f23db0c97c"
)
_cq_symbols_add_font(
    Sharp
    "1fd72f99ec1f44ec461c74f99341c1dcfa8c140d7087a2902e747d4ee01e379b"
)

# 汇总
add_library(creeper-qt-symbols-all INTERFACE)
add_library(creeper-qt::symbols::all ALIAS creeper-qt-symbols-all)
target_link_libraries(
    creeper-qt-symbols-all
    INTERFACE
        ${_cq_symbols_targets}
)
