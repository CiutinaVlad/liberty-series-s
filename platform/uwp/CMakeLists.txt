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
    # Produce a sideloadable .appx on every build (no bundle, x64 only).
    VS_GLOBAL_GenerateAppxPackageOnBuild true
    VS_GLOBAL_AppxBundle Never
    VS_GLOBAL_AppxPackageSigningEnabled true)

# Test certificate for Dev Mode (subject CN=LibertySeriesS-Dev, matching the manifest).
# scripts/package.ps1 creates one in Cert:\CurrentUser\My if needed and passes its thumbprint.
set(LSS_CERT_THUMBPRINT "" CACHE STRING "Thumbprint of the package signing certificate (CurrentUser\\My)")
if(LSS_CERT_THUMBPRINT)
    set_target_properties(LibertySeriesS PROPERTIES
        VS_GLOBAL_PackageCertificateThumbprint "${LSS_CERT_THUMBPRINT}")
endif()
