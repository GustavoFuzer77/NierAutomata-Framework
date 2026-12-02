# Post-build deploy, run with: cmake -DDLL=<dll> -DSRC=<data/nierframework> -DDST=<game dir> [-DMODS=<mods dir>] -P Deploy.cmake
# - dinput8.dll and autorun/ scripts are always refreshed
# - MODS: local, untracked folder of mods under development, one folder per mod laid out like the game
#   folder (<mod>/nierframework/autorun/*.lua); their nierframework/ contents are copied too
# - config.ini is only copied if the game folder doesn't have one yet (keeps user edits)

file(COPY_FILE "${DLL}" "${DST}/dinput8.dll" ONLY_IF_DIFFERENT)

file(MAKE_DIRECTORY "${DST}/nierframework/autorun")
file(GLOB _scripts "${SRC}/autorun/*")
foreach(_f IN LISTS _scripts)
    get_filename_component(_name "${_f}" NAME)
    file(COPY_FILE "${_f}" "${DST}/nierframework/autorun/${_name}" ONLY_IF_DIFFERENT)
endforeach()

# Mods under development (mods/<mod>/nierframework/** -> <game>/nierframework/**). Files are only added or
# refreshed, never deleted; .git and other dot-folders are skipped.
if(MODS AND EXISTS "${MODS}")
    file(GLOB _mods LIST_DIRECTORIES true "${MODS}/*")
    foreach(_mod IN LISTS _mods)
        if(IS_DIRECTORY "${_mod}/nierframework")
            file(GLOB_RECURSE _files RELATIVE "${_mod}/nierframework" "${_mod}/nierframework/*")
            foreach(_rel IN LISTS _files)
                get_filename_component(_dir "${DST}/nierframework/${_rel}" DIRECTORY)
                file(MAKE_DIRECTORY "${_dir}")
                file(COPY_FILE "${_mod}/nierframework/${_rel}" "${DST}/nierframework/${_rel}" ONLY_IF_DIFFERENT)
            endforeach()
        endif()
    endforeach()
endif()

if(NOT EXISTS "${DST}/nierframework/config.ini")
    file(COPY_FILE "${SRC}/config.ini" "${DST}/nierframework/config.ini")
endif()

# Plugins (semicolon-separated list of DLLs) -> nierframework/plugins/
if(PLUGINS)
    file(MAKE_DIRECTORY "${DST}/nierframework/plugins")
    foreach(_p IN LISTS PLUGINS)
        get_filename_component(_name "${_p}" NAME)
        file(COPY_FILE "${_p}" "${DST}/nierframework/plugins/${_name}" ONLY_IF_DIFFERENT)
    endforeach()
endif()
