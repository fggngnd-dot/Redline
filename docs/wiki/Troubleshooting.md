# Troubleshooting

| Problem | Fix |
| --- | --- |
| **CMake fails while downloading** | The first build needs the internet. Then **Project → Delete Cache and Reconfigure** in Visual Studio |
| **"Texture missing" / "model missing" warnings, flat walls** | An asset download failed. **Delete Cache and Reconfigure** fetches only what is missing |
| **RedlineSandbox.exe isn't in the startup dropdown** | Wait for *CMake generation finished*, or **Project → Configure Cache** |
| **"Direct3D 12 could not start"** | The game falls back to OpenGL by itself. Update the graphics driver |
| **The picture looks wrong on Direct3D 12** | Run `8-opengl-compare.bat` (or `--opengl`) and compare; send both screenshots |
| **"Could not create a window with OpenGL 3.3"** | Update the graphics driver |
| **The game window froze** | You probably started it with F5. Press **Shift+F5** in Visual Studio and start with **Ctrl+F5** |
| **The game seems stuck in full screen** | **Alt+Tab** or **Ctrl+Alt+Del**: the game lets go of the mouse when it loses focus and is never "always on top" |
| **The game seems not to start** | It takes a while to load (about a minute and a half on vvslov's PC). The loading screen shows the REDLINE logo, a needle and what is loading; the log lists each stage as `Loading: <what> (<percent>, <seconds> in)` |
| **Slow first launch** | It is building the shader, pipeline and texture caches in `bin\cache`. Later launches read them back (56 s down to 3 s on the test machine) |
| **Odd results after trying other texture sizes** | Delete `bin\cache`, or run once with `REDLINE_NO_CACHE=1` |
| **DLSS isn't offered** | Streamline wasn't downloaded or the card isn't an RTX. The log line starting `DLSS:` says why. `REDLINE_NO_DLSS=1` never loads NVIDIA's DLLs |
| **Stutters** | Every frame over 50 ms writes a `hitch N ms: ...` line to the log and to `live-stats.csv`, naming what the frame was spent on. `REDLINE_HITCH_MS=30` lowers the bar |
| **A crash** | Send `bin\crashes\crash-*.txt` (and the `.dmp` if asked). It has the call stack, the GPU, where you were and the last 200 log lines. Nothing is sent anywhere by itself |

## Environment variables

| Variable | Effect |
| --- | --- |
| `REDLINE_NO_CACHE=1` | Don't use the shader, pipeline or texture caches |
| `REDLINE_HITCH_MS=N` | Log frames slower than N ms (default 50) |
| `REDLINE_HITCH_SECTIONS=N` | Name N sections per logged hitch (default 6) |
| `REDLINE_LOADING_SCREEN=1` | Show the loading screen in a test run (`--frames`) too, the cover over the first frames included, so a first launch can be timed the way it plays |
| `REDLINE_SHADER_SALT=N` | Test only: build the lit shaders as a program the graphics driver hasn't seen (any N above 0), so a launch is as slow as the first one after a game update. No driver cache is cleared |
| `REDLINE_NO_DLSS=1` | Never load NVIDIA Streamline |
| `REDLINE_SHADER_COMPILER=fxc` | Compile D3D12 shaders as Shader Model 5.0 to compare |
| `REDLINE_D3D12_WARP=1` | Draw Direct3D 12 with Windows' software renderer (what CI does) |
| `REDLINE_CRASH_DEBUG=1` | Print every soft-body crash solve |
