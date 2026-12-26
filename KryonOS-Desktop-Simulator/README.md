# KryonOS Desktop Simulator — Foundation 0.1

Windows-first native prototype: SDL2 window + embedded Duktape + a deliberately small KryonOS-style API bridge.

## Important scope
This is the first runnable foundation, **not yet a complete KryonOS port**. It currently implements a small smoke-test subset:
- `System.print`, `System.screenWidth`, `System.screenHeight`, `System.width`, `System.height`, `System.delay`, `System.exit`
- `Graphics.COLOR_*`, `Graphics.fillScreen`, `Graphics.setTextColor`, `Graphics.drawString`

The next integration step is to reuse the exact native API registration and graphics implementation from the current KryonOS source tree. Do not treat missing APIs as implemented.

## Requirements
- Windows 10/11 64-bit
- CMake 3.20+
- MinGW-w64 GCC or Visual Studio 2022 C++ workload
- Git
- Internet on first configure/build (CMake FetchContent downloads SDL2 and Duktape)

## Build (MinGW)
Open Command Prompt in this folder:
```bat
scripts\build_windows.bat
scripts\run_sample.bat
```

Or manually:
```bat
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
build\KryonOS-Simulator.exe samples\HelloKryonOS\main.js
```

For Visual Studio:
```bat
cmake -S . -B build-vs -A x64
cmake --build build-vs --config Release --parallel 2
```

## Controls
- Resize the host window: logical device content scales to fit.
- F5: reload the JS file supplied on the command line.
- Escape: close the simulator.

## License
KryonOS is GPL-3.0. This starter includes no copied KryonOS implementation files yet. When integrating upstream source, retain its copyright and GPL-3.0 notices and distribute corresponding source as required.
