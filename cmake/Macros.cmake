macro(get_sub_dirs result curdir)
    FILE(GLOB children RELATIVE ${curdir} ${curdir}/*)
    SET(dirlist "")
    FOREACH (child ${children})
        IF (IS_DIRECTORY ${curdir}/${child})
            LIST(APPEND dirlist ${child})
        ENDIF ()
    ENDFOREACH ()
    SET(${result} ${dirlist})
endmacro(get_sub_dirs)

function(recursive_zip_folder in_dir out_dir)
    get_filename_component(FROM_DIR_NAME ${in_dir} NAME)
    set(TMP_FILE_DIR ${CMAKE_BINARY_DIR}/tmp/${name})
    get_sub_dirs(SUB_DIRS "${in_dir}")
    file(MAKE_DIRECTORY ${out_dir})

    foreach (ZIP_DIR ${SUB_DIRS})
        if ("${ZIP_DIR}" STREQUAL ".git")
            continue()
        endif ()
        if (ANDROID AND ("${ZIP_DIR}" STREQUAL "mygui" OR "${ZIP_DIR}" STREQUAL "dashboards"))
            continue()
        endif ()

        # List files only. Passing a directory makes `cmake -E tar` recurse,
        # store its contents without normal zip compression, and duplicate any
        # descendants that are also listed. Runtime code derives directories
        # from each file path, so explicit directory entries are unnecessary.
        file(GLOB_RECURSE ZIP_FILES LIST_DIRECTORIES FALSE "${in_dir}/${ZIP_DIR}/*")

        set(ZIP_FILES_TXT "")
        set(ZIP_FILES_DEP "")
        foreach (ZIP_FILE ${ZIP_FILES})
            file(RELATIVE_PATH REL_PATH "${in_dir}/${ZIP_DIR}" "${ZIP_FILE}")
            set(ZIP_FILES_TXT "${ZIP_FILES_TXT}${REL_PATH}\n")
            list(APPEND ZIP_FILES_DEP ${ZIP_FILE})
        endforeach ()
        file(WRITE "${TMP_FILE_DIR}/${ZIP_DIR}-filelist.txt" ${ZIP_FILES_TXT})

        set(ZIP_NAME "${out_dir}/${ZIP_DIR}.zip")
        add_custom_command(
                OUTPUT ${ZIP_NAME}
                # The generated list is also an input. A removed source file no
                # longer exists to invalidate its old archive, but reconfigure
                # rewrites this list and must force the ZIP to be recreated.
                DEPENDS ${ZIP_FILES_DEP} "${TMP_FILE_DIR}/${ZIP_DIR}-filelist.txt"
                # cmake -E tar updates an existing zip instead of replacing it.
                # Always remove the old archive first, otherwise changed files
                # accumulate duplicate entries and deleted files can survive.
                COMMAND ${CMAKE_COMMAND} -E rm -f ${ZIP_NAME}
                COMMAND ${CMAKE_COMMAND} -E tar c ${ZIP_NAME} --format=zip --files-from="${TMP_FILE_DIR}/${ZIP_DIR}-filelist.txt"
                WORKING_DIRECTORY "${in_dir}/${ZIP_DIR}"
        )
        list(APPEND ALL_ZIPS ${ZIP_NAME})
    endforeach ()

    # GLOB_RECURSE notices file changes inside an existing resource directory,
    # but removing an entire top-level directory removes its build rule too.
    # Prune the corresponding orphan archive during configure.
    file(GLOB EXISTING_ZIPS "${out_dir}/*.zip")
    foreach (EXISTING_ZIP ${EXISTING_ZIPS})
        if (NOT EXISTING_ZIP IN_LIST ALL_ZIPS)
            file(REMOVE "${EXISTING_ZIP}")
        endif ()
    endforeach ()

    add_custom_target(
            zip_folder_${FROM_DIR_NAME} ALL
            DEPENDS ${ALL_ZIPS}
    )
    set_property(TARGET zip_folder_${FROM_DIR_NAME} PROPERTY FOLDER "Scripts")
endfunction(recursive_zip_folder)

function(fast_copy FROM_DIR TO_DIR)
    file(GLOB_RECURSE files "${FROM_DIR}/*")
    get_filename_component(FROM_DIR_NAME ${FROM_DIR} NAME)

    foreach (file IN LISTS files)
        file(RELATIVE_PATH output_file ${FROM_DIR} ${file})
        set(dest "${TO_DIR}/${output_file}")

        add_custom_command(
                COMMENT "Copying ${output_file}"
                OUTPUT ${dest}
                DEPENDS ${file}
                COMMAND ${CMAKE_COMMAND} -E copy ${file} ${dest}
        )
        list(APPEND ALL_FILES ${dest})
    endforeach ()

    add_custom_target(
            fast_copy_${FROM_DIR_NAME} ALL
            DEPENDS ${ALL_FILES}
    )
    set_property(TARGET fast_copy_${FROM_DIR_NAME} PROPERTY FOLDER "Scripts")
endfunction()

# Copy a directory as an exact mirror. Unlike fast_copy(), this deliberately
# removes files that disappeared from the source tree. Use it for runtime trees
# where stale scripts are semantically active (managed materials in particular).
function(mirror_copy FROM_DIR TO_DIR)
    file(GLOB_RECURSE files CONFIGURE_DEPENDS "${FROM_DIR}/*")
    get_filename_component(FROM_DIR_NAME ${FROM_DIR} NAME)
    set(stamp "${CMAKE_BINARY_DIR}/tmp/mirror-${FROM_DIR_NAME}.stamp")

    add_custom_command(
            COMMENT "Mirroring ${FROM_DIR_NAME}"
            OUTPUT ${stamp}
            DEPENDS ${files}
            COMMAND ${CMAKE_COMMAND} -E rm -rf ${TO_DIR}
            COMMAND ${CMAKE_COMMAND} -E make_directory ${TO_DIR}
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${FROM_DIR} ${TO_DIR}
            COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
    )

    add_custom_target(
            mirror_copy_${FROM_DIR_NAME} ALL
            DEPENDS ${stamp}
    )
    set_property(TARGET mirror_copy_${FROM_DIR_NAME} PROPERTY FOLDER "Scripts")
endfunction()

function(extract_pot source_files_list)
    set(FILELIST ${CMAKE_BINARY_DIR}/tmp/xgettext-filelist.txt)
    set(ROR_POT "${CMAKE_SOURCE_DIR}/languages/ror.pot")

    list(JOIN source_files_list "\n" source_files)
    file(WRITE "${FILELIST}" "${source_files}")

    add_custom_target(
            extract_pot
            COMMENT "Extract pot"
            OUTPUT ${ROR_POT}
            COMMAND xgettext -i -F -k_L -k_LC:1c,2 -c -o${ROR_POT} -f ${FILELIST}
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
    set_property(TARGET extract_pot PROPERTY FOLDER "Scripts")
endfunction()

function(compile_mo)
    file(GLOB_RECURSE potfiles ${CMAKE_SOURCE_DIR}/languages/*/*.po CONFIGURE_DEPENDS)

    foreach (file IN LISTS potfiles)
        get_filename_component(dir ${file} DIRECTORY)
        get_filename_component(filename ${file} NAME_WE)
        get_filename_component(name "${dir}" NAME)
        set(out "${dir}/${filename}.mo")
        add_custom_command(
                COMMENT "Compiling ${name}"
                OUTPUT ${out}
                DEPENDS ${file}
                COMMAND msgfmt -o${out} ${file}
                WORKING_DIRECTORY ${dir}
        )
        list(APPEND MO_FILES ${out})
    endforeach ()

    add_custom_target(
            compile_mo
            DEPENDS ${MO_FILES}
    )
    set_property(TARGET compile_mo PROPERTY FOLDER "Scripts")
endfunction()

# Argument parser helper. This may look like magic, but it is pretty simple:
# - Call this at the top of a function
# - It takes three "list" arguments: `.`, `-` and `+`.
# - The `.` arguments specify the "option/boolean" values to parse out.
# - The `-` arguments specify the one-value arguments to parse out.
# - The `+` argumenst specify mult-value arguments to parse out.
# - Specify `-nocheck` to disable warning on unparse arguments.
# - Parse values are prefixed with `ARG`
#
# This macro makes use of some very horrible aspects of CMake macros:
# - Values appear the caller's scope, so no need to set(PARENT_SCOPE)
# - The ${${}ARGV} eldritch horror evaluates to the ARGV *OF THE CALLER*, while
#   ${ARGV} evaluates to the macro's own ARGV value. This is because ${${}ARGV}
#   inhibits macro argument substitution. It is painful, but it makes this magic
#   work.
macro(better_parse_args)
    cmake_parse_arguments(_ "-nocheck;-hardcheck" "" ".;-;+" "${ARGV}")
    set(__arglist "${${}ARGV}")
    better_parse_arglist("${__.}" "${__-}" "${__+}")
endmacro()

macro(better_parse_arglist opt args list_args)
    cmake_parse_arguments(ARG "${opt}" "${args}" "${list_args}" "${__arglist}")
    if (NOT __-nocheck)
        foreach (arg IN LISTS ARG_UNPARSED_ARGUMENTS)
            message(WARNING "Unknown argument: ${arg}")
        endforeach ()
        if (__-hardcheck AND NOT ("${ARG_UNPARSED_ARGUMENTS}" STREQUAL ""))
            message(FATAL_ERROR "Unknown arguments provided.")
        endif ()
    endif ()
endmacro()

macro(lift_var)
    foreach (varname IN ITEMS ${ARGN})
        set("${varname}" "${${varname}}" PARENT_SCOPE)
    endforeach ()
endmacro()

macro(dl_contentpack url name)
    set(cname "CP_${name}")
    FetchContent_Declare(
            ${cname}
            URL ${url}
            DOWNLOAD_EXTRACT_TIMESTAMP TRUE
            SOURCE_DIR "${CMAKE_BINARY_DIR}/ContentPack/${name}"
    )
    FetchContent_MakeAvailable(${cname})
    install(DIRECTORY "${CMAKE_BINARY_DIR}/ContentPack/${name}" DESTINATION "./content/" COMPONENT ${cname})
    
    if(ROR_BUILD_INSTALLER STREQUAL "Bundled")
        cpack_add_component(${cname} DISPLAY_NAME "${name}" GROUP "ContentPack" REQUIRED TRUE)
    else()
        cpack_add_component(${cname} DISPLAY_NAME "${name}" GROUP "ContentPack" DISABLED TRUE DOWNLOADED TRUE)
    endif ()
endmacro()
