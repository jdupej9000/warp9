# warp9
This is a toolkit primarily intended for dense geometric morphometry.

![Screenshot.](/doc/screenshot.png)

> [!WARNING]
> Warp9 is very much work in progress. Proceed with caution. There might also be dragons.

The toolkit can be broken down to these parts:
- **WarpCore** is a native library that concentrates all the performance-intensive code. 
It is always built as two DLLs, `WarpCore-avx2.dll` and `WarpCore-avx512.dll`. WarpProcessing loads the AVX-512 one if the CPU supports it, and the AVX2 one otherwise. For ARM64, there is a single `WarpCore-arm64.dll`.
Its features include registration algorithms, spatial searching structures, data conversion etc.
- **WarpViewer** is a .NET library that provides 3D rendering capabilities over Direct3D 11, as well as data structures for holding meshes and similar data.
- **WarpProcessing** has native imports from WarpCore and uses them to perform mesh processing, DCA, Procrustes transform etc.
- **Warp9** is finally the application that users can interact with. Written over WPF with a customizable theme.
- **Warp9Cli** is a command-line tool that has a subset of Warp9 capabilities

## Build instructions
Ensure you have the following dependencies installed:
- Visual Studio 2026
- CUDA Toolkit 13.5 with VS integration

**1. Install dependencies**<br>
Use the script `tools\Install-Deps.ps1` to download and install Eigen and Spectra. You should see them appear in the `thirdparty` directory.

**2. Build warp9**<br>
Open `Warp9.slnx` in Visual Studio and build it for the x64 platform.

The ARM64 platform builds WarpCore, the .NET libraries, Warp9, Warp9Cli and the tests into `bin\ARM64`. It targets Armv8.2 with RCpc.
The Warp9 application is only built for ARM64 in the `Release` configuration. It uses a custom build of `TqkLibrary.Wpf.Interop.DirectX` with ARM64 support, which NuGet restores from the `thirdparty` directory.
You need the *MSVC Build Tools for ARM64/ARM64EC* component of Visual Studio.
To have GPU acceleration, install the cross-compilation components of the CUDA Toolkit too. WarpCore is built without CUDA if they are missing.

**3. Run unit tests (optional)**<br>
Use Visual Studio's Test explorer to find and execute unit tests. 
Certain tests will not run and will report as inconclusive because they depend on data files that are not public.
If replacement data become available in public domain, we are open to using those instead.
Some unit tests generate bitmaps, these can be found in `bin\testresults`.

Note that there are also native unit tests. 
These can be run by switching to `Test` configuration.
