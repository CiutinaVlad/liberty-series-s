# Deploying to the Series S in Dev Mode

1. On the console, open **Dev Home**. Note the IP address and turn on **Remote Access** (Device Portal). Set a username and password.
2. Set the default app type for this package to **Game** in Dev Home (select the app, *View details*, *App type: Game*). The manifest also declares `expandedResources`. Without Game mode you get App limits (1 GB RAM, shared GPU).

## Signing

The package needs a test certificate whose subject matches `Publisher` in `platform/uwp/Package.appxmanifest` (`CN=LibertySeriesS-Dev`). If the build complains about signing, open the manifest in Visual Studio, go to *Packaging > Choose Certificate > Create test certificate*, and use that publisher name. The `.pfx` is git-ignored.

## Option A: from Visual Studio (best while developing)

1. Open `build\uwp-x64\LibertySeriesS.sln`.
2. Set the platform to **x64**, the target to **Remote Machine**, and enter the console's IP under *Debugging > Machine Name* with *Authentication: Universal (Unencrypted Protocol)*.
3. Press F5. The first time, the console shows a PIN; enter it in VS.

Note: memory limits are **not enforced while the debugger is attached**. Do real memory tests by launching from the console's dashboard.

## Option B: install the package through Device Portal

1. Run `scripts\package.ps1`. It prints the path of the built `.appx` and its dependency folder.
2. Browse to `https://<console-ip>:11443`, log in, open **Add**, pick the `.appx`, and also add the `Microsoft.VCLibs` dependency package from the `Dependencies\x64` folder next to it.
3. Launch **Liberty Series S** from *My games & apps* or Dev Home.

## Getting game data onto the console (later milestones)

The game will read a pre-installed folder from either the package's `LocalState` (copy via Device Portal's File Explorer) or a USB drive (needs the `removableStorage` capability, already declared). Build that folder on your PC first; the console never touches your ISO.
