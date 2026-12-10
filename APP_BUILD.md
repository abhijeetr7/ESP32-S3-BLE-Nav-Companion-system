# App build (Flutter companion)

## One-time scaffolding

The repo ships the **hand-written** parts of the app (Dart code, Android
manifest, Kotlin bridges, gradle config). Run once to generate the
boilerplate Flutter scaffolding (wrapper, platform icons, iOS folder) —
existing files are never overwritten by `flutter create`:

```bash
cd app
flutter create . --platforms=android,ios
flutter pub get
```

## Android

```bash
flutter run                     # or: flutter build apk --release
```

Requirements: Android SDK 34, a device on Android 7.0+ (minSdk 24), JDK 17
(the Flutter default). The release build is debug-signed out of the box;
add a `key.properties` for store signing (see `android/app/build.gradle`).

### First-run permissions (in this order)

1. **Bluetooth**: scan + connect prompts appear when you tap Connect
   (Android 12+; on 8–11 location permission doubles as BLE permission).
2. **Location**: needed by the Mapbox/Google sources (GPS follow).
3. **Notification access** (Settings → grant, or in-app on the Settings
   screen): powers the Google Maps / Waze sniffer AND media control AND the
   media metadata mirror (MediaSessionManager is authorized through the
   enabled listener).
4. **Phone** (Settings → request): READ_PHONE_STATE + ANSWER_PHONE_CALLS
   for caller ID and the answer/decline buttons on the device.

> Battery optimization: some vendors kill notification listeners. If the
> sniffer stops, exclude the app from battery optimization (or enable the
> per-vendor autostart). See [TROUBLESHOOTING.md](TROUBLESHOOTING.md).

### API keys (only for the API-based sources)

- **Mapbox**: free-tier access token from your Mapbox account → app
  Settings → *Mapbox access token*. Used for Directions v5 + Geocoding v6.
- **Google**: a Directions-API-enabled key from Google Cloud Console
  (billing applies) → Settings → *Google Directions API key*.

Keys live in `shared_preferences` on the device only — never in the repo.

## iOS

```bash
cd app
flutter create . --platforms=ios      # generates ios/ (if not done above)
open ios/Runner.xcworkspace            # set your team + bundle id in Xcode
flutter run
```

Add to `ios/Runner/Info.plist`:

```xml
<key>NSBluetoothAlwaysUsageDescription</key>
<string>Connects to the Nav Companion BLE device</string>
<key>NSLocationWhenInUseUsageDescription</key>
<string>Follows your position to send turn instructions to the device</string>
```

iOS platform limits (by Apple design, not a bug here):

- the **notification sniffer** and **media control** are Android-only —
  those screens show idle state on iOS;
- BLE + Mapbox/Google + Simulator work identically.

## Tests

```bash
flutter test              # golden vectors of docs/BLE_PROTOCOL.md §9
```

The Dart test asserts the same wire bytes as the Python conformance test
(`tools/protocol_test.py`), so a protocol change breaks both unless the spec
is updated too.

## Repo layout

See [ARCHITECTURE.md](ARCHITECTURE.md) for the module map and the
controller's throttling rules.
