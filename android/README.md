# OpenRoad for Android

Touch controls, OpenGL ES 3.0, ARM (arm64-v8a and armeabi-v7a).

## Build the APK on GitHub

1. Put the `android` folder and the `.github` folder in the root of the repository and push.
2. Open the **Actions** tab, choose **Build Android APK** and press **Run workflow**.
3. When it finishes (about 10 to 20 minutes), open the run and download `OpenRoad-APK` at the bottom. The zip contains `OpenRoad.apk`.

Pushing a tag that starts with `v` also builds the APK and attaches it to that release.

The APK is signed with the debug key, so it installs directly (allow "install unknown apps" on the phone).

## Build locally

Needs JDK 17, Android SDK 34 and NDK 26.1.10909125.

```
sh android/fetch-deps.sh
cd android
./gradlew assembleDebug
```

The APK is in `android/app/build/outputs/apk/debug/`.

## Controls

Left thumb: left and right arrows. Right thumb: gas (big green), brake (square), handbrake (!). Top right: headlights, reset truck, camera. Drag anywhere else to look around. Back button quits.
