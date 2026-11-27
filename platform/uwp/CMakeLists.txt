set(LSS_ASSETS
    Assets/StoreLogo.png
    Assets/Square44x44Logo.png
    Assets/Square150x150Logo.png
    Assets/Wide310x150Logo.png
    Assets/SplashScreen.png
)

add_executable(LibertySeriesS WIN32
    App.cpp
    guest_memory.cpp
    guest_memory.h
    Package.appxmanifest
    ${LSS_ASSETS}
)

set_source_files_properties(${LSS_ASSETS} PROPERTIES
    VS_DEPLOYMENT_CONTENT 1
    VS_DEPLOYMENT_LOCATION "Assets")

target_compile_definitions(LibertySeriesS PRIVATE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

# C++/WinRT headers ship with the Windows SDK (include/<ver>/cppwinrt).
target_link_libraries(LibertySeriesS PRIVATE WindowsApp.lib d3d12.lib dxgi.lib)

set_target_properties(LibertySeriesS PROPERTIES
    VS_GLOBAL_MinimalCoreWin true
    VS_GLOBAL_AppxPackageSigningEnabled true)
