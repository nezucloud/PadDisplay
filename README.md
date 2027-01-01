# PadDisplay by Nezucloud

Use an Android tablet as a **real extended monitor** for your Windows PC, over USB or Wi-Fi. It also supports multi-touch, touch-as-mouse, a stylus with pressure, tilt and hover, and a keyboard, mouse and game controllers connected to the tablet.

> **PadDisplay by Nezucloud** is an independent open-source project. It is **not related** to the iPadOS app "PadDisplay" by treastrain / Ryoga Tanaka, nor affiliated with NVIDIA, Microsoft, Google or Huawei (see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)).

## Features
- **A real second monitor,** not a mirror. Windows extends the desktop onto a virtual display, and the tablet shows it.
- **Low latency.**
  - Capture copies only the parts of the screen that changed, straight into the hardware encoder's input, all on the GPU.
  - Encoding uses NVENC (H.264/HEVC, ultra-low-latency) on NVIDIA GPUs, Intel Quick Sync directly through oneVPL, and AMD through Media Foundation. On a PC with two GPUs it picks the one that suits the moment (see *GPU choice*).
  - The tablet uses its hardware decoder in low-latency mode.
  - Measured on an RTX 4050 Laptop at 2560×1600: about 3.3 ms per frame to encode with H.264 and 3.1 ms with HEVC, and up to 120 fps.
- **USB** (through `adb reverse`, set up automatically for devices on a cable) **or Wi-Fi** (PCs are found automatically).
  - Flow control and adaptive bitrate keep lag bounded on slow networks.
- **Input.**
  - Real Windows multi-touch, or touch-as-mouse gestures.
  - The stylus acts as a Windows pen, with pressure, tilt, hover and the eraser, and palm rejection.
  - A keyboard, mouse and game controllers connected to the tablet (Bluetooth or USB) work on the PC as if they were plugged into it. Controllers appear as Xbox 360 controllers, with rumble.
- **Optional PC audio on the tablet.** It's off by default; when off, nothing is captured or sent.
- **Optional tablet microphone and camera as PC devices.** Two switches in the tablet app, both off by default: the tablet's microphone shows up as a PC microphone (through PadDisplay's own driver where Windows allows it, otherwise through the free VB-CABLE that comes with PadDisplay), and its camera shows up as a webcam (Windows 11). Nothing is captured while they are off, and only the tablet can turn them on.
  - Raw 16-bit PCM (about 1.5 Mbps, no codec delay) on its own connection, so it never holds up the picture.
  - It can mute the PC's speakers while it plays.
- **Stays out of the way.**
  - The virtual monitor exists only while a tablet is connected. It is switched on when a tablet connects (this adds about 2 seconds to the first picture) and off again when the tablet leaves, and your screens go back to exactly how you had them. While PadDisplay runs with no tablet, Windows shows only your real screens.
  - Your monitor arrangement and each tablet's own setup are remembered.
  - Refresh rate (60/120 Hz) follows the tablet.
  - Optionally a lower resolution on the PC, upscaled on the tablet's GPU, for less encode and decode work.

```
Windows host (C++20)                                               Android app (Kotlin)
Virtual Display Driver ─► DXGI Desktop Duplication (changed areas only) ─► cursor (GPU)
  ─► NVENC H.264/HEVC (zero-copy, ultra-low-latency CBR)   ──TCP──►  MediaCodec (low-latency) ─► SurfaceView
  ◄─ InjectSyntheticPointerInput (touch/pen) / SendInput   ◄──────  MotionEvents (touch, pen, mouse gestures)
  ◄─ SendInput (keys, mouse) / ViGEmBus (Xbox 360 pads)    ◄──────  keyboard, mouse, game controllers
USB = adb reverse tcp:27183 (automatic) · Wi-Fi = UDP discovery on 27184, encrypted with TLS · 6-digit PIN on both
```

## Requirements
- **PC:**
  - Windows 10 1809+ or Windows 11, x64. The virtual monitor needs Windows 11, or Windows 10 22H2 with its updates: Windows 10 2004 refuses its driver (error code 31), even with its last update, and PadDisplay then says so.
  - An NVIDIA GPU is recommended (NVENC). Intel Quick Sync is used directly, and through Media Foundation where that does not work (that path was measured at about 115 fps at 2560x1600 on an Intel UHD). AMD uses Media Foundation and is less tested.
  - For USB mode, [Android platform-tools](https://developer.android.com/tools/releases/platform-tools) (`adb`), in `C:\android-platform-tools` or on PATH.
  - For game controllers, the [ViGEmBus](https://github.com/nefarius/ViGEmBus) driver. It ships with PadDisplay and is installed by the admin setup step; the keyboard and mouse work without it.
  - For the tablet's microphone: Windows 10 or later. PadDisplay's own microphone driver (Windows 10 2004 or later) and VB-CABLE both ship with PadDisplay and are installed on request (tray menu, one administrator prompt). For the tablet's camera: Windows 11.
- **Tablet:** Android 10+ (API 29) with hardware H.264/HEVC decoding. Tested on a Huawei MatePad 11 (Snapdragon 865, 120 Hz).

## Install
1. **PC.** Run `PadDisplay-Setup-<version>.exe`. It asks for administrator rights once, installs PadDisplay into Program Files and sets up what you leave ticked:
   - **Virtual monitor:** the bundled [Virtual Display Driver](https://github.com/VirtualDrivers/Virtual-Display-Driver), which makes the tablet a second screen. This also writes `C:\VirtualDisplayDriver\vdd_settings.xml` (common tablet modes at 60/90/120/144 Hz), registers two hidden scheduled tasks (`\PadDisplay\VirtualMonitorOn` / `Off`, which run `pnputil` to switch the virtual monitor on or off without further prompts) and sets the NVIDIA driver profile of `PadDisplay.exe` to "prefer maximum performance" (that only takes effect while a tablet is connected).
   - **Game controllers:** the ViGEmBus driver.
   - **The tablet's camera as a webcam** (Windows 11).
   - **The tablet's microphone:** VB-CABLE, a virtual audio cable by VB-Audio (donationware, [vb-cable.com](https://vb-cable.com)). It adds a recording device, *CABLE Output*, and a playback device, *CABLE Input* (see *Microphone* below).
   - **Start PadDisplay with administrator rights when I sign in, without a prompt:** the tablet can then use Task Manager and other administrator windows (see *Known limits*). Untick it and PadDisplay runs with your normal rights; *Start with Windows* and *Run as administrator* stay in the tray menu. The start is registered for the Windows account that runs the installer.
   - **Trust SignPath Foundation:** the virtual monitor driver is signed by SignPath Foundation, and Windows asks before it installs a driver from a publisher it has not been told to trust. With this ticked the installer adds that publisher to Windows' Trusted Publishers, so nothing asks. The price: Windows then installs any driver signed by SignPath Foundation without asking (see [SECURITY.md](SECURITY.md)). Untick it and Windows asks once; answer **Install**. The other bundled drivers are signed by Microsoft, and Windows never asks about those.
   - Whatever you untick can be set up later from the tray menu (**Finish PadDisplay setup**, and the microphone and camera items).
   - The installer is not code-signed, so Windows SmartScreen may warn about an unknown publisher when you start it.
   - **Uninstall** in *Windows Settings → Apps*. It removes PadDisplay, its scheduled tasks, the virtual camera and the drivers the installer added, and takes SignPath Foundation out of the Trusted Publishers again if the installer put it there. A driver that was on the PC before PadDisplay (your own ViGEmBus or VB-CABLE, say) stays. It asks whether to delete your settings too. Two things outlast it until the next restart or longer: the virtual camera's file in `Program Files\PadDisplay\Camera` if Windows' camera service still has it loaded (Windows deletes it at the restart), and VB-CABLE's package in Windows' driver store, which VB-Audio's uninstaller leaves.
   - **Updates** come through the same installer: PadDisplay checks GitHub once a day and offers a new version in a balloon and at the top of the tray menu. **Update now** downloads it, checks it and installs it after one administrator prompt (none when PadDisplay already runs as administrator), then PadDisplay starts again. Releases no longer include a portable zip.
   - **Your own build** (`host\dist\PadDisplay\`, see *Build from source*) runs from any folder. The first time, click the notification, or **tray → Install virtual monitor driver (admin)**: one administrator prompt, and Windows asks whether to trust the driver publisher "SignPath Foundation". Such a copy cannot start with administrator rights at sign-in without a prompt: that needs a folder only administrators can change, which is what the installer provides. Its *Update now* installs the new version into Program Files with the installer.
2. **Tablet.** Install `PadDisplay.apk` (it is in the PadDisplay folder: *Start menu → PadDisplay → Tablet app (APK) and documents*): copy it over and open it, or run `adb install -r PadDisplay.apk`.
   - For USB, enable *Developer options → USB debugging*. On HarmonyOS, also enable *Allow ADB debugging in charge only mode*.
   - **Updates:** when the app opens it checks GitHub, at most once a day, and offers a new version. **Update** downloads and checks it, and Android shows its own install screen. The first time, Android asks you to allow PadDisplay to install apps (*Allow from this source*). An app from v0.4.1 is signed with a different key and cannot be updated this way: uninstall it, then install the new APK.
   - Both apps can stop checking: tray → *Check for updates automatically*, and *Updates → Check for updates* in the tablet app. What a check sends and how a download is checked is in [SECURITY.md](SECURITY.md).

## Use
- **USB (lowest latency):** plug in the tablet, open PadDisplay and tap **Connect over USB**.
- **Wi-Fi:** tap your PC under *Wi-Fi*, or type its IP address.
- **PIN:** the first time, the app asks for the PIN shown in the PC's tray menu, then remembers it for that PC.
- **Encryption:** over Wi-Fi the stream is encrypted with TLS. The first time, the app also remembers the PC's identity (its fingerprint is in the tray menu), and warns you if it ever changes. USB is not encrypted: it never touches the network.
- **Input:**
  - The stylus is always a Windows pen. Fingers are ignored while the pen is near the screen.
  - With *Touch acts as mouse* on: tap = click, drag = drag, long-press or two-finger tap = right-click, two-finger drag = scroll.
  - With it off, a finger on Windows' classic On-Screen Keyboard (osk.exe) presses the mouse button, because that keyboard types on a mouse press but only on a touch release: keys come as the finger touches. The mouse pointer moves to the key.
- **Keyboard, mouse and game controllers:** connect them to the tablet (Bluetooth or USB) and they work on the PC. Turn this off with *Send keyboard, mouse and game controllers to the PC*.
  - **Keyboard:** the PC's keyboard layout applies, not the tablet's.
  - **System shortcuts (Alt+Tab, the Windows key, Ctrl+Esc, Alt+F4 and so on):** Android normally takes these for itself. To send them to the PC instead, switch on the **PadDisplay keyboard shortcuts** service once in Android's accessibility settings (the tablet app has a button for it, under *Input*, and first explains what the service sees and asks you to agree). While PadDisplay is open and connected, every key goes to the PC and none of them acts on the tablet; leave PadDisplay (or pull down the notification shade) and Android has its keys back. Turn it off with *Send the keyboard's system shortcuts too*. The service reads no screen content and is only asked for keys during a session. On Android 13 and later, a sideloaded app may first need *Allow restricted settings* in its App info page.
  - **Mouse:** the PC pointer follows the mouse over the picture. For games, turn on *Capture the mouse for games*, or press **Ctrl+Alt+Shift+M** while connected: the mouse then sends its raw movement, and the pointer can leave the tablet's screen.
  - **Game controllers:** up to four, each shown to Windows as an Xbox 360 controller. They need ViGEmBus on the PC:
    - If it's missing, the tablet and the PC's tray tell you as soon as a controller is used. **Tray → Install game controller driver (admin)** installs the copy that ships with PadDisplay (one administrator prompt); the same step is part of **Finish PadDisplay setup**.
    - If it's installed but switched off, PadDisplay switches it on by itself. That works once the admin setup step has run with ViGEmBus installed; until then, use **tray → Enable game controller driver (admin)**.
- **Audio:** in the tablet app, turn on *Audio → Play PC audio on this tablet*.
- **Microphone:** in the tablet app, turn on *Microphone and camera → Use this tablet's microphone as a PC microphone* (Android asks for the permission).
  - **It only runs while the PC uses it.** The tablet's microphone opens when an app on the PC starts recording from the virtual microphone (a call, a recorder, the level meter in Windows' sound settings) and closes 2 seconds after the last one stops. Android's microphone indicator and the tablet's "Microphone on" label show exactly that. The first fraction of a second after an app starts recording is silence, while the tablet's microphone starts.
  - **Which virtual microphone it uses.** PadDisplay's own driver (about 15 ms of delay) loads only where Windows accepts it: a PC with Secure Boot loads kernel drivers only when Microsoft has signed them, and PadDisplay's driver is not signed yet. So on a normal PC PadDisplay uses **VB-CABLE** instead, a free virtual audio cable by VB-Audio (donationware, [vb-cable.com](https://vb-cable.com)) that comes with PadDisplay. The installer sets it up if you leave *The tablet's microphone* ticked. Otherwise nothing is installed without asking: when you tick **Accept the tablet's microphone** in the tray menu, or the tablet asks for its microphone, PadDisplay offers to install VB-CABLE and you say yes (its driver is signed by Microsoft, so Windows does not ask again). Then, in Zoom, Teams, a browser or any recording app, choose **CABLE Output** as the microphone. VB-CABLE also adds a playback device called *CABLE Input* that you can ignore. A cable adds delay: in a test VM about 90-110 ms in all (93-106 ms of it is the cable and Windows' audio engine alone), against about 15 ms with PadDisplay's own driver. VB-CABLE is donationware: please support it at [vb-cable.com](https://vb-cable.com). Uninstalling PadDisplay removes it if PadDisplay installed it; to remove it on its own, use VB-Audio's uninstaller (VBCABLE_Setup_x64.exe -u, in driver\vbcable). VB-Audio recommends a restart after installing or removing it: installing it again right after removing it, without a restart in between, can leave its device not working until the restart (seen in tests).
  - **PadDisplay's own driver** is used automatically on a PC where Windows loads it (test-signing on, or once a build signed by Microsoft exists). Install it with **tray → Install microphone driver (admin)**, then choose **Microphone (PadDisplay Virtual Microphone)** as the microphone. It carries the tablet's microphone while a tablet is connected with the switch on, and silence otherwise. The driver is only loaded while PadDisplay is running with **Accept the tablet's microphone** ticked in the tray menu: unticking it, or exiting PadDisplay, switches the driver off (and the microphone disappears from your apps) until you tick it again. If an app is recording from the microphone at that moment, the driver stays loaded until that app stops (Windows would otherwise leave the device stuck until a restart); after Exit it is switched off the next time PadDisplay starts. **Tray → Remove microphone driver (admin)** takes it out again. It is a kernel driver, and PadDisplay will not turn off Secure Boot or enable test-signing for it (see [acxmic's signing notes](https://github.com/NezucloudResearch/acxmic/blob/main/docs/SIGNING.md); the driver is its own project, [acxmic](https://github.com/NezucloudResearch/acxmic)).
  - With echo cancellation on the tablet, PC audio playing from the tablet's speaker isn't sent back to the PC.
- **Camera (Windows 11):** in the tablet app, turn on *Microphone and camera → Use this tablet's camera as a PC webcam*, and choose front or back and 720p or 1080p.
  - The first time, run **tray → Set up the tablet's camera as a webcam (admin)** (also part of **Finish PadDisplay setup**): one administrator prompt registers the virtual camera, which then appears as **PadDisplay Camera (Windows Virtual Camera)** in every camera app.
  - The tablet's camera only turns on while an app on the PC has the webcam open, and a "Camera on" label shows on the tablet. When no tablet is connected, apps see a dark picture with a moving bar.
  - *Mute the PC's speakers while playing here* (on by default) silences the PC and restores it when you disconnect.
  - Windows can only capture everything the PC plays, not just the apps on the tablet's screen.
- **Arrangement:** place the virtual monitor, and set its resolution, in *Windows Settings → Display* as usual. PadDisplay remembers it per tablet.
- **Extra screen or only screen:** in the tablet app, *Display → Use this tablet as the PC's only screen*.
  - Off: the tablet is an extra monitor next to the PC's own.
  - On: the PC's own screens are switched off while the tablet is connected, and everything moves to the tablet. They come back, arranged as they were, when it disconnects, when PadDisplay exits, and after a restart. A monitor that was dark for a while needs a second or two to wake up.
- **Switching apps on the tablet:** PadDisplay stays connected while another app is in front or the tablet's screen is off (*Display → Stay connected in the background*, on by default). PC audio, the microphone and the camera keep running, the PC keeps the virtual monitor, and the picture is back as soon as you return. A notification shows meanwhile: tap it to go back, or tap *Disconnect*. While nothing is shown the tablet still receives the picture and throws it away, so disconnect when you are done to save battery. Turn the switch off to disconnect whenever you leave PadDisplay, as before.
- **Lower resolution, upscaled on the tablet:** in the tablet app, *Display → PC renders at* (Native, 75% or 50%). The PC's virtual monitor switches to that share of the tablet's resolution, so the PC captures and encodes, and the tablet decodes, fewer pixels; the tablet then fills its screen with the picture. Windows draws text sharply at the lower size, just larger. The bitrate cap, not the resolution, decides how much data is sent: a lower resolution spends the same bits on fewer pixels.
  - *Display → Sharp upscaling* (on by default) upscales on the tablet's GPU with [Snapdragon GSR](https://github.com/SnapdragonStudios/snapdragon-gsr), a one-pass edge-aware filter with sharpening (not a neural network). It runs on Snapdragon (Adreno) and MediaTek (Mali) GPUs. Off = the display hardware's plain stretch. If the GPU can't run it, the plain stretch is used.
  - Measured with an RTX 4050 Laptop and a Snapdragon 865 tablet (2560x1600, 120 Hz): encoding took 5.9 ms a frame at Native, 3.6 ms at 75% and 2.0 ms at 50%, and decoding 6.9, 6.5 and 5.6 ms. GSR took 2-4 ms of the tablet's time per frame (about 1.3 ms on a Dimensity 8300 phone). From decoded frame to screen, GSR was about 8 ms quicker than the plain stretch at 75% and about 2 ms slower at 50%, where the PC sends more frames than the 120 Hz panel shows.
- **Instant display (experimental, off by default):** in the tablet app, *Display → Instant display*. The app draws straight onto the panel instead of handing each picture to Android, and the PC sends typed text and scrolling ahead of the video.
  - The price is tearing: on fast movement the upper and lower part of the picture can be from different moments. Turn it off if you notice it. If the device can't do it, the normal way is used.
  - Measured with an RTX 4050 Laptop and a Dimensity 8300 phone (60 Hz, 75%, both on Wi-Fi), from Windows drawing something until it was in the memory the panel reads (medians of three rounds): typing 4 ms, scrolling 9 ms and a 1000x600 window full of motion 23 ms, against 19, 20 and 25 ms when all of it goes through the video. The panel then needs up to one refresh to show it. While you scroll, the PC uses more CPU (20% of one core instead of 6%). Not tried on a Snapdragon tablet yet.
  - *Stay ready for the next picture* (experimental, off by default) asks Android for faster processor cores while pictures arrive and, with *Instant display*, keeps the graphics chip awake for them. On the same phone a picture was drawn in 3.9 ms instead of 6.6 ms after decoding. It should cost battery and warmth; how much was not measured.
  - A real game with all of this on, F1 22's own benchmark race (about 58 fps, graphics chip 96% busy, phone and app at 120 Hz, 75%): 15 ms over USB and 16-17 ms over Wi-Fi from the game's picture to the phone's screen memory, one to three runs of under a minute each. The slowest 5% took 28 ms or more, because the PC's graphics chip was busy with the game. With *Encode on* set to the Intel chip it was 20 ms, but steadier: the slowest 5% took 22-26 ms or more.
- **Bad Wi-Fi:** PadDisplay measures what the connection carries and makes the picture simpler instead of late: first fewer bits per picture, then fewer pictures a second. If that lasts, the tablet shows a note. What helps most: USB, 5 or 6 GHz Wi-Fi, the PC on a network cable, and being close to the router.
  - Measured with the PC limited to 5 Mbps in the middle of a 50 Mbps stream: the round trip was back to about 3 ms within 2 seconds, where the method before it took about 12 seconds.
  - If the connection keeps losing packets, the video changes to UDP by itself, encrypted as before (`udpVideo`). Measured on a simulated link that lost 1 packet in 100: 95% of the pictures arrived within 6 ms, against 92 ms over TCP.
  - While streaming over the PC's own Wi-Fi, PadDisplay asks Windows not to look for other networks (`quietWifi`), because each search can hold up the picture. It ends with the connection.
- **Gaming mode:** in the tablet app, *Display → Gaming mode*. Turn it on if the picture stutters while a game uses the whole GPU. With little free video memory it can freeze the NVIDIA encoder, so it's off by default.
  - On a PC with two GPUs it uses the integrated one, where Windows sometimes refuses to let PadDisplay capture the screen (seen while Explorer hangs). After a few seconds of that, PadDisplay moves the picture to the other GPU for that connection and the tablet says so.
  - Without Gaming mode, PadDisplay asks for the same high GPU priority by itself once a game makes its frames wait, and gives it back when video memory runs low (`autoGpuPriority`). Measured on an RTX 4050 Laptop filled by a test program (2032x912, 25 Mbps): encoding took 5-7 ms a frame instead of 12-17 ms. With video memory full too, it took 13 ms instead of 25 ms.
- **Less delay in the game itself.** A game that uses the whole GPU keeps finished work waiting in a queue, and that can cost more than everything PadDisplay does.
  - **In the game,** turn on NVIDIA Reflex, AMD Anti-Lag 2 or Intel XeLL if it has one of them. Otherwise limit its frame rate to a little less than it reaches.
  - **Tray → Shorter wait in games** (NVIDIA only, one administrator prompt) turns on the driver's low latency mode for all games. It does little in DirectX 12 and Vulkan games. Choosing it again, or uninstalling PadDisplay, puts the setting back as it was.
  - Measured with a Direct3D 11 test program that filled an RTX 4050 Laptop, from the start of a frame until it was finished: 46-52 ms with the usual queue of three frames, 15-17 ms with one. The frame rate was less steady with one. A frame limit gave 15-19 ms.
  - AMD and Intel have similar settings in their own driver programs. PadDisplay does not change those.
- **GPU choice** (tray menu *Encode on*, shown when the PC has more than one GPU, and listing only the GPUs this PC has): the encoder runs on the GPU that draws the virtual monitor, so this picks both. Choose any GPU you like: it is used in every mode, including when the tablet is the PC's only screen. PadDisplay sets its Windows GPU preference to match your choice (that is what keeps the fast capture below available), which takes one restart of PadDisplay: it happens when you choose, or after the tablet disconnects if one is connected, never in the middle of a connection. *Auto* (the default) is only a suggestion: the integrated GPU when the tablet's *Gaming mode* is on or the PC is on battery, and NVIDIA's NVENC otherwise.
  - Measured on a laptop with an Intel UHD and an RTX 4050, 2560x1440 at 120 Hz: with no game, NVENC took 5.4 ms a frame and Quick Sync 7.8 ms, and NVENC used about a quarter of the CPU (Quick Sync through Media Foundation then, as in the next numbers). With a game using the RTX 4050, NVENC fell to 42-49 fps and slowed the game by about 8%, while Quick Sync held 114-118 fps and the game lost under 2%. If you start a game without Gaming mode, the stream can slow down: connect again with Gaming mode on.
  - **How the picture is captured:** with DXGI Desktop Duplication (changed areas only) when Windows lets PadDisplay see the monitor from the GPU it runs on, which is the case for the GPU you chose. Otherwise, for example when *Auto* moves to the other GPU for gaming or battery, with Windows.Graphics.Capture (whole frames; Windows 10 2004 or later; a little slower on Intel in my tests: about 10 ms against 9 ms to encode a 2560x1600 frame). PadDisplay switches by itself, with no restart. If capture still fails, it stops after about 8 seconds and tells the tablet, instead of leaving it blank.
  - Quick Sync directly instead of through Media Foundation, on the same Intel UHD (2032x912, 60 fps, 25 Mbps): 3.8-4.2 ms a frame instead of 7.1 ms with HEVC, and 4.7-5.0 ms instead of 8.1 ms with H.264.
  - Other GPU combinations (AMD, Intel Arc) were not measured: Auto uses the integrated GPU there.
- **If the connection drops** (Wi-Fi gone for a moment, the USB cable pulled and plugged back in, PadDisplay restarting on the PC), the tablet keeps the last picture and connects again by itself for up to a minute. Meanwhile the PC keeps the virtual monitor for 30 seconds (`reconnectGraceSeconds`), so the windows on it stay where they were. When you disconnect on purpose, the monitor goes away at once. In only-screen mode the PC's own screens come back at once in either case.
- **Exit** from the tray removes the virtual monitor, leaving only your real screens. A connected tablet shows that PadDisplay was closed on the PC, and does not try to reconnect.

## Build from source
- **Host:** run `host\build.cmd`.
  - Needs Visual Studio 2022 Build Tools with the C++ workload, CMake and the Windows 11 SDK.
  - Clone with `git clone --recurse-submodules` (or run `git submodule update --init` afterwards): the microphone driver is its own repository, [acxmic](https://github.com/NezucloudResearch/acxmic), included as `host/third_party/padmic`. The host build only needs its header, not the Windows Driver Kit. Building the driver itself is described in the acxmic repository.
  - The output is `host\build\PadDisplay.exe`, plus a ready-to-copy package in `host\dist\PadDisplay\`.
  - `host\installer\build-installer.cmd` does the same and then builds `host\dist\PadDisplay-Setup-<version>.exe`. It needs [Inno Setup 6](https://jrsoftware.org/isinfo.php) (`winget install JRSoftware.InnoSetup`).
- **Android:** run `cd android` then `gradlew assembleGithubRelease`. The APK is in `android/app/build/outputs/apk/github/release`.
  - The same code also builds a version for Google Play (`assemblePlayRelease`), without the app's own updates: Play does not allow those.
  - Needs JDK 17 and the Android SDK (platform 36, build-tools 35.0.0, NDK 27.2.12479018, CMake 3.22.1), with `sdk.dir` set in `android/local.properties`.
  - The GitHub version is signed with the debug key, for sideloading.
  - For Google Play, `bundlePlayRelease` makes `android/app/build/outputs/bundle/playRelease/app-play-release.aab`. It is signed with your upload key if `android/keystore.properties` names it (`storeFile`, `storePassword`, `keyAlias`), and is unsigned otherwise. Never commit that file or the key.
- **CI:** `.github/workflows/build.yml` builds both on every push.

Code layout:
- `host/src` is the Windows tray app.
- `android/app/src/main/java/com/nezucloud/paddisplay` is the tablet app, and `android/app/src/main/cpp` its native part (*Instant display*).
- `android/app/src/github` and `android/app/src/play` are what differs between the two versions of the tablet app.
- `docs/PROTOCOL.md` is the wire protocol.

## Tuning (`%LOCALAPPDATA%\PadDisplay\settings.ini`)
| key | default | notes |
|---|---|---|
| `codec` | `auto` | `auto` means H.264 over USB (fastest encode) and HEVC over Wi-Fi (better quality per bit) |
| `usbBitrateMbps` / `wifiBitrateMbps` | 40 / 25 | caps; also in the tray menu |
| `adaptive` | 1 | adaptive bitrate. Wi-Fi starts at 60% of the cap and follows the link |
| `minBitrateMbps` | 4 | the lowest bitrate the encoder gets. On a slower link the PC sends fewer pictures a second instead, down to a third |
| `quietWifi` | 1 | while a tablet is connected over the PC's own Wi-Fi, ask Windows not to search for other networks. Some Wi-Fi drivers ignore it |
| `udpVideo` | `auto` | over Wi-Fi, send the video by UDP once the connection keeps losing packets, so one lost packet no longer holds up every picture behind it. `1` = from the start, `0` = never |
| `instantPatches` | 1 | send typed text and scrolling ahead of the video to a tablet with *Instant display* on |
| `autoFramesInFlight` | 1 | how many frames may be on their way to the tablet follows the link's delay (see `docs/PROTOCOL.md`). 0 = always `maxFramesInFlight` |
| `maxFramesInFlight` | 3 | with `autoFramesInFlight=0`: frames not yet acknowledged by the tablet. This bounds lag on slow links |
| `drawCursor` | 1 | show the PC's mouse pointer on the tablet |
| `localPointer` | 1 | the tablet draws the mouse pointer itself, ahead of the video. 0 = the PC draws it into the picture, as for older tablet apps |
| `fastMonitor` | `auto` | let the virtual monitor refresh twice as fast as the tablet (up to 240 Hz), so programs draw sooner after a click or a key; the stream stays at the tablet's rate. `auto` = for tablets up to 90 Hz, not on battery and not in Gaming mode. `1` = always, `0` = never. It costs GPU time |
| `fastMotion` | 0 | while the whole picture moves, make it softer and so smaller, so that it arrives sooner; sharp again when it stops. For Wi-Fi: with a full-screen game picture on the phone above (60 fps, HEVC, *Stay ready* on) a picture took 17 ms from the PC to the phone's screen memory instead of 20-22 ms. Over USB it gained only 0.6 ms |
| `maxFps` | 240 | ceiling. The tablet picks its refresh rate (app → *Display → Refresh rate*) |
| `matchClientResolution` | 1 | on a tablet's first connection, use its native resolution. After that PadDisplay restores the setup you last used for that tablet (`virtual-monitor.txt`) |
| `monitorOnlyWhileConnected` | 1 | keep the virtual monitor switched off while no tablet is connected (needs the admin setup step, which registers the on/off tasks). Set to 0 to keep it on whenever PadDisplay runs |
| `removeMonitorOnExit` | 1 | switch the virtual monitor off when PadDisplay exits |
| `reconnectGraceSeconds` | 30 | how long the virtual monitor (and the windows on it) waits for a tablet that lost its connection to come back, 0-600. 0 = switch it off at once, as when you disconnect on purpose |
| `requireUsbPin` | 1 | ask for the PIN over USB too (see [SECURITY.md](SECURITY.md)) |
| `acceptTabletMic` | 1 | let the tablet's microphone become a PC microphone (the tablet still has to switch it on) |
| `micBackend` | auto | `auto` (PadDisplay's driver where Windows loads it, otherwise VB-CABLE), `driver` or `cable` to force one |
| `micDevice` | (empty) | VB-CABLE backend: part of the playback device's name; empty = `CABLE Input` |
| `cableMinPeriod` | 0 | VB-CABLE backend: use the audio engine's smallest period (about 35 ms less delay; measured to starve other threads on a 2-core VM) |
| `acceptTabletCamera` | 1 | let the tablet's camera be the PC webcam (Windows 11, after the one-time setup) |
| `requireEncryption` | 0 | refuse Wi-Fi connections that are not encrypted. Off so tablet apps from before TLS (v0.3.0 and older) can still connect; turn it on once all your tablets are updated |
| `gpuMaxPerformance` | 1 | NVIDIA "prefer maximum performance" profile, applied by the admin setup step. Without it, the GPU idles between light updates and encoding slows from about 3 ms to 13–15 ms |
| `nvencPreset` | `0` (auto) | auto = H.264 P2 / HEVC P1. Higher is slower and looks a little better only when the bitrate is tight |
| `encoder` | `auto` | `auto` = the GPU maker's own (NVENC, Intel oneVPL), with Media Foundation for the others and if that fails. `nvenc`, `mf` (Media Foundation), or `amd` (AMD's own AMF, **never tested**: there was no AMD GPU to try it on) |
| `autoGpuPriority` | 1 | ask Windows for the highest GPU priority once frames wait for a busy GPU, and give it back when video memory runs low |
| `gpu` | `auto` | `auto`, or the name of one GPU as the tray menu *Encode on* shows it. The virtual monitor, and so the encoder, is on that GPU from the next connection |
| `wifiQos` | 0 | tag the Wi-Fi stream as video (qWAVE). Off by default, because some routers drop the tagged packets |
| `display` | empty | force a specific `\\.\DISPLAYn` |
| `profile` | 0 | diagnostics: GPU copy time and the share of the screen copied per frame, in the stats line |
| `checkForUpdates` | 1 | ask GitHub once a day whether a newer PadDisplay is out (also in the tray menu). PadDisplay keeps `skippedVersion` and `lastUpdateCheck` next to it |

Diagnostics:
- `PadDisplay.exe --list` shows the displays, the adapters and the virtual display's modes.
- `PadDisplay.exe --dump out.h264 --seconds 10 [--fps 120] [--codec hevc]` captures and encodes without a tablet.
- `PadDisplay.exe --update-test [feed-url] [--download | --install]` runs the update check against GitHub (or a test feed on `http://127.0.0.1`), and with `--download` also downloads and checks the Setup; `--install` runs it too. The steps go to `host.log`.
- The PC log is `%LOCALAPPDATA%\PadDisplay\host.log`, with a stats line every 10 s. It keeps the runs before (each starts with a `----` line and the date) and moves to `host.old.log` at 2 MB. If PadDisplay crashes, it also writes `crash.dmp` there (see [SECURITY.md](SECURITY.md) before sharing it).
- On the tablet: `adb logcat -s PadStats PadConn`. Huawei ROMs hide app logs until you run `adb shell setprop log.tag.PadStats V`.

## Known limits
- Desktop Duplication can't capture the UAC secure desktop or DRM-protected video; those show as black or frozen.
  - **When the PC is locked** (or sitting at the Windows sign-in screen), that protected desktop can't be captured either. By default the tablet gets a notice saying the PC is locked, stays connected, and the picture continues once you sign in on the PC. To **sign in from the tablet instead**, run as administrator and turn on **tray → Let the tablet see and sign in to the lock screen** (or `lockScreenControl=1`): while the PC is locked the tablet then asks for your Windows password and signs in with it, through a hidden System-level helper. When the tablet shows the lock screen's clock, swipe it up as on the PC, or tap the button at the bottom to type the password straight away. With a keyboard connected to the tablet, press a key and type the password, as on the PC. Whoever has the PIN can then sign in to Windows, so treat the PIN like your password; it is off by default and a separate switch from the UAC option below. See [SECURITY.md](SECURITY.md).
  - That covers locking **after** you have signed in. To reach the sign-in screen **straight from a cold boot** (before anyone signs in), also turn on **tray → Reach the sign-in screen before anyone signs in** (or `--install-service`): it installs an always-on SYSTEM service that serves the tablet over Wi-Fi only while no one is signed in, and steps aside the moment you sign in. It is the largest-surface feature, off until you install it. See [SECURITY.md](SECURITY.md).
  - **UAC prompts** (for example when you start an app as administrator) are shown on that secure desktop, so the tablet can't show them or answer them. The tablet gets a notice, stays connected, and the picture continues once the prompt is answered on the PC.
  - With the tablet as the PC's only screen, the PC's own screens are off, so answer the prompt with the PC's keyboard. If the tablet disconnects meanwhile, PadDisplay keeps trying to switch the PC's screens back on, and does as soon as the prompt is answered.
  - To **click UAC prompts from the tablet** in only-screen mode, run as administrator and turn on **tray → Let the tablet answer UAC prompts in only-screen mode**. While a tablet is the only screen, prompts then move to the normal (capturable) desktop so the tablet shows them, and a hidden System-level helper (a scheduled task PadDisplay registers) injects the tap, because the prompt runs above administrator level and an ordinary elevated program cannot click it. The helper only acts while the UAC prompt is in front and only forwards a click or Enter/Esc/Tab/arrows. This is the most powerful thing the tablet can do — whoever has the PIN can approve elevation — so it is off by default and weakens UAC while active; the secure-desktop change is put back on disconnect/exit. See [SECURITY.md](SECURITY.md).
- **Apps running as administrator** (Task Manager, anything started with *Run as administrator*) ignore input from a normal program, a Windows rule (UIPI) — only game controllers still reach them, because they go in through a driver (ViGEmBus). When the tablet's mouse, keyboard, touch or pen is blocked this way, the tablet shows a message saying so. The installer's *Start PadDisplay with administrator rights when I sign in* takes care of it; otherwise choose **tray → Run as administrator** to let the tablet's touch, pen, keyboard and mouse reach them too. That's one UAC prompt. If *Start with Windows* is on and PadDisplay was installed with its installer, it then starts elevated at sign-in without a prompt; a copy you built yourself asks at every sign-in, because a program that normal software can replace must not get administrator rights by itself. Choose the item again to go back to normal.
- Without the *PadDisplay keyboard shortcuts* service (see *Keyboard* above), Android keeps some shortcuts for itself and they never reach the PC: Alt+Tab, the Windows/Meta key shortcuts and, on some tablets, Print Screen. With it, they go to the PC. Ctrl+Alt+Del can't be sent either way (Windows doesn't allow injecting it).
- A controller's sticks and triggers follow Android's standard layout. A controller that Android itself maps wrongly is wrong on the PC too.
- The picture is landscape only.
- If PadDisplay is killed while the tablet is the PC's only screen, the PC's own screens stay dark until you start PadDisplay again or restart Windows.
- A PadDisplay started with administrator rights can't be closed or scripted by a normal program (`WM_CLOSE`, `taskkill`): use its tray menu.
- **Encryption has limits:** over Wi-Fi the stream is TLS-encrypted, but USB and tablet apps from before TLS are plain, and the very first connection from a tablet trusts the PC it finds. See [SECURITY.md](SECURITY.md).
- On HarmonyOS, exclude PadDisplay from battery optimisation for long Wi-Fi sessions, and to stay connected in the background (some ROMs close background apps even with a notification showing).
- **Audio delay:**
  - Measured parts: about 10 ms of Windows capture period, 1–5 ms on the network, and a tablet jitter buffer that targets 30 ms. The target grows up to 80 ms by itself on a jittery Wi-Fi link.
  - The tablet's own output delay adds to that, and the total wasn't measured end to end.
  - The PC and tablet audio clocks drift slightly apart. That is corrected by playing up to 1–2% faster or slower, which you can't hear, instead of dropping audio.
  - Audio is only dropped if the tablet falls more than 200 ms behind, for example when its audio system stalls.
  - If PadDisplay crashes while "mute PC" is on, unmute the PC by hand.

## Privacy
PadDisplay has no accounts, ads or analytics, and sends nothing to its developer. The details are in the [privacy policy](PRIVACY.md).

## License
[MIT](LICENSE) © 2026 Nezucloud. Bundled third-party components keep their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Contributions are welcome; see [CONTRIBUTING.md](CONTRIBUTING.md).
