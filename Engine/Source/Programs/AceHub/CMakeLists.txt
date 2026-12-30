# Windows desktop host only. The project graph and shipping executables
# never link Hub, its UI dependencies or the build host.
set(ZLIB_USE_STATIC_LIBS ON)
if(MINGW AND NOT ZLIB_ROOT)
    get_filename_component(compiler_dir "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(ZLIB_ROOT "${compiler_dir}/..")
endif()
find_package(ZLIB REQUIRED)

add_executable(AceHub WIN32
    Private/Canvas.cpp
    Private/Canvas.h
    Private/Library.cpp
    Private/Library.h
    Private/Releases.cpp
    Private/Releases.h
    Private/Downloads.cpp
    Private/GitHub.cpp
    Private/SdkArchive.cpp
    Private/Tasks.cpp
    Private/Tasks.h
    Private/Views.cpp
    Private/Window.h
    Private/Actions.cpp
    Private/Window.cpp
    Private/Main.cpp
    Tests/Checks.cpp
    Tests/Downloads.cpp
    ../AceBuild/Private/Process.cpp
    ../AceBuild/Private/Layout.cpp
    ../AceBuild/Private/Digest.cpp
    ../AceBuild/Private/Installation.cpp
    ../../Developer/AssetTools/Private/Json.cpp
    ../../Runtime/Core/Private/Path.cpp
    ../../Runtime/Projects/Private/Descriptor.cpp
)
target_include_directories(AceHub PRIVATE Private ../AceBuild/Private ../../Developer/AssetTools/Private ../../Runtime/Core/Public
    ../../Runtime/Projects/Public "${CMAKE_BINARY_DIR}/Generated")
target_compile_definitions(AceHub PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN
    WINVER=0x0A00 _WIN32_WINNT=0x0A00)
target_link_libraries(AceHub PRIVATE gdiplus dwmapi shell32 ole32 comdlg32 uuid winhttp bcrypt ZLIB::ZLIB)
ace_target_defaults(AceHub)
if(TARGET AceRuntimeFiles)
    add_dependencies(AceHub AceRuntimeFiles)
endif()
