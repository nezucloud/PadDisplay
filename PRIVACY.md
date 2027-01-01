# PadDisplay Privacy Policy

Last updated: January 1, 2027

This policy covers **PadDisplay** by **Nezucloud**: the Android app, from Google Play or from GitHub, and the Windows app it connects to.

## In short
- PadDisplay connects your Android device to your own PC. What you type, touch, say or film goes to that PC and nowhere else.
- Nezucloud runs no servers for PadDisplay and receives none of your data. We cannot see what you do with it.
- There are no accounts, no ads, no analytics and no tracking. We do not sell or share your data.

## What the Android app sends to your PC
The app sends this only to the PC you connect to, and only to make PadDisplay work:

| Data | When |
|---|---|
| Touch, pen, mouse, keyboard and game controller input | While you are connected. Keyboard, mouse and controller input can be switched off |
| A Windows password you type into the app's password box | Only when you send it, to sign in to your PC while it is locked |
| Sound from the microphone | Only if you switch the microphone on, allow it in Android, and an app on your PC is recording. With an older PadDisplay on the PC, it is sent the whole time you are connected |
| Pictures from the camera | Only if you switch the camera on, allow it in Android, and an app on your PC is using the webcam |
| The device's maker and model, its screen size and refresh rate, the video formats it can play, and a few of the app's settings | When it connects |
| The PC's PIN | When it connects |
| Technical messages, such as which pictures arrived and how long they took to show | While you are connected |

The microphone and camera are off until you switch them on, and the app shows a label while either is in use. They can stay in use while another app is in front if *Stay connected in the background* is on. PadDisplay's notification then says so.

Your PC sends its screen, its mouse pointer and, if you switch it on, its sound to the Android device. The app shows and plays them and does not record them.

So that the app can find it, the Windows app announces the PC's name on your local network while it runs. Anyone on the same network can see that name.

## The keyboard shortcuts service (Android accessibility service)
Android keeps shortcuts like Alt+Tab for itself. To send them to your PC, PadDisplay has an optional accessibility service. The app explains it and asks for your agreement before using it, and only you can switch it on, in Android's settings.

- It receives the keys you press on a connected keyboard, including passwords you type, only while the PC's picture is open and connected.
- The keys are used to control your PC. They are not saved and go to nobody else.
- It does not read your screen.

You can switch it off at any time in Android's accessibility settings.

## What is stored
**On the Android device,** in the app's private storage:
- your settings
- the address you last typed
- for each PC you connected to: its address, its PIN and the fingerprint of its security certificate

What you type, your Windows password, sound and pictures are not stored. The app writes technical messages, such as the PC's address and connection errors, to Android's own system log. It does not send that log anywhere.

**On your PC,** in `%LOCALAPPDATA%\PadDisplay`: settings, the PIN, the PC's certificate, screen positions, and a log with technical details such as the model and network address of devices that connected. If PadDisplay crashes, it can also save a crash file there, which may contain something being handled at that moment, such as a key press or the PIN. The optional features for Windows' sign-in screen and administrator prompts also keep logs in `%ProgramData%\PadDisplay`. The one that works before anyone signs in keeps a copy of the PIN, the certificate and some settings there too. None of these files are sent to us.

## How your data is protected
- **Over a network,** the connection between the app and your PC is encrypted (TLS, and AES-GCM for video sent separately). The app remembers your PC's certificate and warns you if it changes.
- **Over USB,** data goes through the cable and Android's USB debugging connection. PadDisplay does not encrypt it again.
- Your PC accepts a connection only with its 6-digit PIN, unless you switch the PIN off for USB.

[SECURITY.md](SECURITY.md) explains this in detail, including its limits.

## When other companies are involved
- **GitHub, update checks.** The Android app from GitHub and the Windows app ask GitHub for the newest version, at most once a day by themselves and whenever you ask them to, and download it if you choose to update. GitHub then sees your IP address and the PadDisplay version. You can switch the checks off. The Google Play version of the Android app does not do this. See [GitHub's privacy statement](https://docs.github.com/en/site-policy/privacy-policies/github-general-privacy-statement).
- **Google Play.** If you install the app from Google Play, Google handles the download and updates, and may collect data such as installs and crash reports under [Google's privacy policy](https://policies.google.com/privacy). Google may show us statistics and crash reports about the app.

## Keeping and deleting your data
Your data stays on your own devices until you delete it. We hold none of it, so there is nothing for us to delete.

- **Android:** clear the app's storage in Android's settings, or uninstall the app.
- **PC:** uninstall PadDisplay and answer *Yes* when it asks whether to delete your settings, or delete the folder `%LOCALAPPDATA%\PadDisplay`. If there is a folder `%ProgramData%\PadDisplay`, delete it too.

If you email us or write on GitHub, we receive what you send and use it only to answer you and fix problems. Ask us and we will delete your emails.

## Changes
If this policy changes, the new version appears on this page with a new date. Earlier versions stay visible in the page's history on GitHub.

## Contact
Questions about privacy: **nezucloud.dev@gmail.com**
