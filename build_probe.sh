#!/data/data/com.termux/files/usr/bin/bash
set -e

ROOT="$HOME/ac2port_apk"
BUILD="$ROOT/build"
ANDROID_JAR="$ROOT/android-34.jar"
KEYSTORE="$ROOT/debug.keystore"

rm -rf "$BUILD"
mkdir -p "$BUILD/res" "$BUILD/gen" "$BUILD/obj" "$BUILD/dex" "$BUILD/apk/lib/arm64-v8a"

if [ ! -f "$KEYSTORE" ]; then
  keytool -genkeypair -v -keystore "$KEYSTORE" -storepass android \
    -alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=AC2Port,O=AC2,C=US" >/dev/null 2>&1
fi

echo "[1/6] Compiling resources (aapt2 + android-34.jar)..."
aapt2 compile --dir "$ROOT/app/src/main/res" -o "$BUILD/res/res.zip"
aapt2 link -o "$BUILD/unaligned.apk" -I "$ANDROID_JAR" \
  --manifest "$ROOT/app/src/main/AndroidManifest.xml" \
  "$BUILD/res/res.zip" --java "$BUILD/gen" --auto-add-overlay

echo "[2/6] Compiling Java (javac)..."
javac -Xlint:-options -source 8 -target 8 -bootclasspath "$ANDROID_JAR" -d "$BUILD/obj" \
  "$BUILD/gen/com/ubisoft/ac2native/R.java" \
  "$ROOT/app/src/main/java/com/ubisoft/ac2native/MainActivity.java"

echo "[3/6] Translating to DEX (d8)..."
d8 --min-api 29 --lib "$ANDROID_JAR" --output "$BUILD/dex" \
  $(find "$BUILD/obj" -name "*.class")

echo "[4/6] Compiling libac2native.so (clang++)..."
aarch64-linux-android-clang++ --target=aarch64-linux-android29 -std=c++17 -O2 -fPIC -shared \
  -static-libstdc++ "$ROOT/app/src/main/jni/probe_jni.cpp" -landroid -llog -ldl \
  -o "$BUILD/apk/lib/arm64-v8a/libac2native.so"

echo "[5/6] Packaging & zipalign..."
cp "$BUILD/unaligned.apk" "$BUILD/raw.apk"
(cd "$BUILD/dex" && zip -q -u "$BUILD/raw.apk" classes.dex)
(cd "$BUILD/apk" && zip -q -u -0 "$BUILD/raw.apk" lib/arm64-v8a/libac2native.so)
zipalign -f 4 "$BUILD/raw.apk" "$BUILD/aligned.apk"

echo "[6/6] Signing APK (apksigner)..."
apksigner sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android \
  --out "/sdcard/Download/ac2_probe.apk" "$BUILD/aligned.apk"
apksigner verify "/sdcard/Download/ac2_probe.apk"

echo "=================================================="
echo "[SUCCESS] APK READY: /sdcard/Download/ac2_probe.apk"
ls -lh "/sdcard/Download/ac2_probe.apk"
