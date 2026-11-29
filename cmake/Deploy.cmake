# Post-build deploy, run with: cmake -DDLL=<dll> -DSRC=<data/nierframework> -DDST=<game dir> -P Deploy.cmake
# - dinput8.dll and autorun/ scripts are always refreshed
# - config.ini is only copied if the game folder doesn't have one yet (keeps user edits)

file(COPY_FILE "${DLL}" "${DST}/dinput8.dll" ONLY_IF_DIFFERENT)

file(MAKE_DIRECTORY "${DST}/nierframework/autorun")
file(GLOB _scripts "${SRC}/autorun/*")
foreach(_f IN LISTS _scripts)
    get_filename_component(_name "${_f}" NAME)
    file(COPY_FILE "${_f}" "${DST}/nierframework/autorun/${_name}" ONLY_IF_DIFFERENT)
endforeach()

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
