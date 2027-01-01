# Google Play: form answers

For *Policy and programs → App content*. Google changes these forms now and then: if a question is worded differently, answer what it asks and not what is written here. Update this page when a permission or the data the app sends changes.

## Short answers

| Form | Answer |
|---|---|
| Privacy policy | https://github.com/nezucloud/PadDisplay/blob/main/PRIVACY.md |
| Ads | No |
| Advertising ID | No |
| Target audience | 18 and over |
| Could the listing appeal to children without meaning to? | No |
| News app | No |
| Government app | No |
| Financial features | None |
| Health features | None |

**Content rating:** contact `nezucloud.dev@gmail.com`, category *Utility, productivity, communication or other*. Answer **No** to everything: no violence, sexual content, language, drugs or gambling, no content from other users, no chat with other users, no location sharing, no purchases, and it is not a web browser or search engine.

## App access
Choose: **All or some functionality is restricted.** Google's reviewers have no PC connected, so tell them how to test.

Name:
```
Needs the free PadDisplay app on a Windows PC
```
Instructions:
```
There is no account or login. PadDisplay shows the screen of a Windows PC, so the free Windows app is needed to use it fully.

1. On a PC with Windows 11, install PadDisplay-Setup from https://github.com/nezucloud/PadDisplay/releases/latest and start it. Windows SmartScreen may warn because the installer is not code-signed.
2. Put the Android device on the same Wi-Fi as the PC and open PadDisplay.
3. Tap the PC under "On Wi-Fi". If it is not listed, type the PC's IP address and tap Connect.
4. Enter the 6-digit PIN. It is shown on the PC: click the PadDisplay icon next to the clock.

Without a PC you can still open the app, see all settings, the privacy policy link, and the explanation and consent for the accessibility service (Input > Open accessibility settings).

This video shows the app working with a PC: <VIDEO 1 LINK>
```

## Data safety
**This is your declaration, so please decide it yourself.**

Suggested answer to *Does your app collect or share any of the required user data types?*: **No**

Reasons:
- Google calls it "collecting" when data leaves the device, but not when it is end-to-end encrypted so that only the sender and the receiver can read it. Over Wi-Fi that is the case: only the app and the user's own PC have the keys.
- Nothing goes to Nezucloud or to any other company.
- Moonlight and spacedesk, which also connect to the user's own PC, both declare that they collect no data (checked on 2027-01-01).

The weak point is USB: PadDisplay does not encrypt there. The data stays on the cable between the user's two devices, but Google's page does not mention this case.

If Google disagrees, or if you prefer the careful answer, use this instead:

| Question | Answer |
|---|---|
| Collects or shares data | Yes, collects. Shares nothing |
| All data encrypted in transit | No (because of USB) |
| Account creation | The app has no accounts |
| Way to ask for deletion | No: we hold no data |
| Audio → Voice or sound recordings | Collected, processed ephemerally, optional, app functionality |
| Photos and videos → Videos (the camera) | Collected, processed ephemerally, optional, app functionality |
| App activity → Other user-generated content (what is typed) | Collected, processed ephemerally, app functionality |

## Accessibility service

| Question | Answer |
|---|---|
| Is it an accessibility tool? | No |
| Why does the app use the API? | App functionality |
| Does it collect or share personal data through it? | The same answer as in *Data safety*. The text below says what it does either way |
| Video | <VIDEO 2 LINK> |

Description:
```
PadDisplay uses an Android tablet as a second monitor for a Windows PC. A keyboard connected to the tablet types on the PC. Android keeps system shortcuts such as Alt+Tab, the Windows key and Ctrl+Esc for itself, and an accessibility service with key filtering is how the app can receive them and send them to the PC.

The service is optional and off by default. It only receives key presses from a connected keyboard, including typed passwords, and only while the PC's picture is open and connected. The keys go to the user's own PC and nowhere else, and are not saved. The service cannot read the screen (canRetrieveWindowContent is false), listens to no accessibility events and performs no actions.

Before it is used, the app explains this in its own dialog and asks the user to agree. If the user chooses "Not now", the service is not used, even when it is switched on in Android's settings, and everything else in the app keeps working.
```

## Foreground services
The service starts when the user connects to a PC. It shows a notification with a *Disconnect* button.

### Connected device
Use case: **Continuous data transfer to an external device**. Video: <VIDEO 1 LINK>
```
The user connects the tablet to their own PC over USB or Wi-Fi and uses it as a second monitor. The service keeps that connection open while the user briefly opens another app or turns the screen off. It starts only when the user connects. The user can end it at any time with Disconnect in the notification, or turn it off with "Stay connected in the background".
```
If it is deferred or interrupted:
```
The connection to the PC breaks. The PC then removes the second monitor and moves the user's open windows to another screen, and any sound, microphone or webcam in use on the PC stops, for example in the middle of a call.
```

### Microphone
Use case: **Background audio access**. Video: <VIDEO 3 LINK>
```
The user can use the tablet's microphone as a microphone for their PC, for example for a call. It is off until the user switches it on and grants the permission. The microphone runs only while an app on the PC is recording. A "Microphone on" label and the notification show when it runs. The service keeps it running if the user opens another app during the call. The sound goes only to the user's own PC and the app does not record it.
```
If it is deferred or interrupted:
```
The user goes silent in the middle of a call or recording on the PC.
```

### Camera
Use case: **Background camera streaming**. Video: <VIDEO 3 LINK>
```
The user can use the tablet's camera as a webcam for their PC, for example for a video call. It is off until the user switches it on and grants the permission. The camera runs only while an app on the PC uses the webcam. A "Camera on" label and the notification show when it runs. The service keeps it running if the user opens another app during the call. The picture goes only to the user's own PC and the app does not record it.
```
If it is deferred or interrupted:
```
The user's picture freezes or goes dark in the middle of a video call on the PC.
```
