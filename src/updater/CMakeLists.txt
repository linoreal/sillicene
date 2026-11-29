# The installer is copied outside the application before it runs. Keep it free of
# Qt and application DLL dependencies so it can replace those files on Windows.
if(MSVC)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
add_executable(sillicene_updater main.cpp UpdateInstaller.cpp)
# The launcher, the release job and the updater's own tests expect this name.
set_target_properties(sillicene_updater PROPERTIES OUTPUT_NAME kyty_updater)

if(MSVC)
	target_compile_options(sillicene_updater PRIVATE /EHsc)
else()
	target_compile_options(sillicene_updater PRIVATE -fexceptions)
endif()
if(MINGW)
	target_link_options(sillicene_updater PRIVATE -static -municode)
endif()
