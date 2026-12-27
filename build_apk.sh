#!/data/data/com.termux/files/usr/bin/bash
set -e

ROOT="$HOME/ac2port_apk"
BUILD="$ROOT/build_release"
CORE="$ROOT/app/src/main/jni/core"
JNI="$ROOT/app/src/main/jni"
ANDROID_JAR="$ROOT/android-34.jar"
KEYSTORE="$ROOT/debug.keystore"

rm -rf "$BUILD"
mkdir -p "$BUILD/res" "$BUILD/gen" "$BUILD/obj" "$BUILD/dex" "$BUILD/native" "$BUILD/apk/lib/arm64-v8a"

if [ ! -f "$KEYSTORE" ]; then
  keytool -genkeypair -v -keystore "$KEYSTORE" -storepass android \
    -alias androiddebugkey -keypass android -keyalg RSA -keysize 2048 -validity 10000 \
    -dname "CN=AC2Port,O=AC2,C=US" >/dev/null 2>&1
fi

echo "[1/6] Compiling resources (aapt2)..."
aapt2 compile --dir "$ROOT/app/src/main/res" -o "$BUILD/res/res.zip"
aapt2 link -o "$BUILD/unaligned.apk" -I "$ANDROID_JAR" \
  --manifest "$ROOT/app/src/main/AndroidManifest.xml" \
  "$BUILD/res/res.zip" --java "$BUILD/gen" --auto-add-overlay

echo "[2/6] Compiling Java (javac)..."
javac -Xlint:-options -source 8 -target 8 -bootclasspath "$ANDROID_JAR" -d "$BUILD/obj" \
  "$BUILD/gen/com/ubisoft/ac2native/R.java" \
  "$ROOT/app/src/main/java/com/ubisoft/ac2native/GameOverlayView.java" \
  "$ROOT/app/src/main/java/com/ubisoft/ac2native/MainActivity.java"

echo "[3/6] Translating to DEX (d8)..."
mapfile -t CLASSES < <(find "$BUILD/obj" -name "*.class")
d8 --min-api 29 --lib "$ANDROID_JAR" --output "$BUILD/dex" "${CLASSES[@]}"

echo "[4/6] Compiling & linking libac2native.so (arm64-v8a)..."
FLAGS="--target=aarch64-linux-android29 -std=c++17 -O2 -g -fPIC -fno-omit-frame-pointer -I$CORE/include"
for src in ac2_log.cpp elf_loader.cpp hle.cpp hle_log_call.cpp hle_nn_os.cpp main.cpp maxwell_spv.cpp nvn_vk.cpp; do
  echo "  -> $src"
  aarch64-linux-android-clang++ $FLAGS -c "$CORE/src/$src" -o "$BUILD/native/$src.o"
done
echo "  -> ac2_jni_bridge.cpp"
aarch64-linux-android-clang++ $FLAGS -c "$JNI/ac2_jni_bridge.cpp" -o "$BUILD/native/ac2_jni_bridge.o"
echo "  -> hle_stub.S"
aarch64-linux-android-clang --target=aarch64-linux-android29 -march=armv8-a -fPIC -c "$CORE/src/hle_stub.S" -o "$BUILD/native/hle_stub.S.o"

aarch64-linux-android-clang++ --target=aarch64-linux-android29 -shared -static-libstdc++ \
  "$BUILD/native/"*.o -landroid -llog -ldl -o "$BUILD/apk/lib/arm64-v8a/libac2native.so"

echo "[5/6] Packaging & zipalign..."
cp "$BUILD/unaligned.apk" "$BUILD/raw.apk"
(cd "$BUILD/dex" && zip -q -u "$BUILD/raw.apk" classes.dex)
(cd "$BUILD/apk" && zip -q -u -0 "$BUILD/raw.apk" lib/arm64-v8a/libac2native.so)
zipalign -f 4 "$BUILD/raw.apk" "$BUILD/aligned.apk"

echo "[6/6] Signing APK..."
apksigner sign --ks "$KEYSTORE" --ks-pass pass:android --key-pass pass:android \
  --out "/sdcard/Download/AC2_Native.apk" "$BUILD/aligned.apk"
apksigner verify "/sdcard/Download/AC2_Native.apk"

echo "=================================================="
echo "[SUCCESS] FINAL APK: /sdcard/Download/AC2_Native.apk"
ls -lh "/sdcard/Download/AC2_Native.apk"
echo "=== STORAGE CHECK (/sdcard & /sdcard/ac2) ==="
df -h /sdcard
ls -lh /sdcard/ac2 2>/dev/null || echo "NOTE: /sdcard/ac2 not populated yet!"
