![XROverlay](assets/branding/banner.png)

A SteamVR overlay that puts a dashboard on your wrist and lets you use your desktop, media controls and a keyboard without taking the headset off. It's one exe, under 800 KB.

XSOverlay charges you for what is basically a Unity render texture strapped to your wrist that can click things. This does the same stuff for free, and you can read all of it. Not affiliated with XSOverlay or its devs.

## Running it

Start SteamVR, then run `XROverlay.exe`. That's it. You can put the exe anywhere, everything it needs is inside it.

The dashboard shows up on your left wrist when you turn it towards you. Point at it with your right hand and pull the trigger to click.

If you just want to look at it without a headset:

```
XROverlay --preview
```

Other options:

- `--world` puts the dashboard in front of you instead of on your wrist
- `--theme cyber_hud` starts with a different theme (there's also `glass_dark`, `imgui_dev`, `kawaii_pastel`, `cozy_latte` and `retro_amber`)
- `--help` lists everything

## Controls

| Do this | What happens |
| --- | --- |
| Trigger | Click, hold to drag |
| Hold the trigger still for a bit | Right-click on the desktop |
| B / Y | Right-click |
| Stick click | Middle-click |
| Grip on a panel | Grab it |
| Stick while grabbing | Push it away, pull it closer, or resize with left/right |
| Grip with your other hand too | Resize by moving your hands apart |
| B / Y while grabbing | Close the panel |

You can rebind all of these in SteamVR's controller settings.

If you don't want your clicks going through to the game behind the overlay, there's a setting for that. You'll also need to turn on "Experimental overlay input overrides" in SteamVR's developer settings for it to work.

## What's in it

- A desktop mirror you can click, right-click and scroll
- A keyboard that uses your Windows layout and types into whatever window has focus (with click sounds, which you can swap for your own)
- Play, pause and skip for whatever's playing in Windows
- Panels you can grab, move, resize, and drop onto either wrist to pin them there
- Saved window positions, plus two layout slots you can save and load
- Six themes, each with its own accent colours, corner rounding and borders
- English, German and Spanish

## Notifications

Other apps can send notifications to your headset over UDP. From PowerShell:

```powershell
.\scripts\send_notification.ps1 -Title "Hello" -Content "From PowerShell"
```

That sends `{"title": "Hello", "content": "From PowerShell"}` to `udp://127.0.0.1:47830`. It also listens on port 42069, so apps that already send to XSOverlay work too.

## Building

You need Windows 10 or 11, Visual Studio 2022 or newer with the C++ workload, and CMake 3.20+. Open an "x64 Native Tools Command Prompt" and run:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

You'll get `build\XROverlay.exe`. Warnings count as errors, so if the build complains, that's on purpose.
