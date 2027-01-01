# Publishing on Google Play

| File | What it is for |
|---|---|
| [listing.md](listing.md) | Name, descriptions and the other store fields |
| [forms.md](forms.md) | Answers for Google's forms |
| [media.md](media.md) | Which screenshots and videos to make |
| [testers.md](testers.md) | Invitation and plan for the 14-day test |
| `icon-512.png`, `feature-graphic.png` | Store pictures, drawn from the app's icon |

## Order
1. Merge this branch, so that the privacy policy link works.
2. Pick the new version name and build the bundle: `gradlew bundlePlayRelease`. Every upload needs a higher `versionCode`.
3. Make the screenshots and videos.
4. Create the app in Play Console. The package name `com.nezucloud.paddisplay` is permanent.
5. Before the first testers install it, provide the existing app signing key under *Play app signing → Change key*. Then people with the GitHub app can change to Google Play without uninstalling. If Google refuses that key, let Google make one: those people then have to uninstall first.
6. Fill in the listing and the forms, and replace each `<... LINK>`.
7. Start the closed test. After 14 days with at least 12 testers, apply for production access.
