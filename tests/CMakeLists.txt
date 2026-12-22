add_executable(madf_tests test_madf.cpp)
target_link_libraries(madf_tests PRIVATE Madf Catch2::Catch2WithMain)

include(Catch)
if(MSVC)
    # Sanitized builds need the compiler's runtime DLLs during test discovery and execution.
    get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    catch_discover_tests(madf_tests DISCOVERY_MODE PRE_TEST DL_PATHS "${compiler_dir}")
else()
    catch_discover_tests(madf_tests DISCOVERY_MODE PRE_TEST)
endif()
