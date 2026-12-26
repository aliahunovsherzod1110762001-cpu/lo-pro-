#!/bin/bash
# Сборка «Lo Pro Аудиоклавиатура.app» и .dmg на Mac (Xcode Command Line Tools). Без подписи разработчика: подпись ad-hoc.
set -euo pipefail
cd "$(dirname "$0")"
VER=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" Resources/Info.plist)
NAME="Lo Pro Аудиоклавиатура"
OUT=build; APP="$OUT/$NAME.app"; DEPS="$OUT/deps"
mkdir -p "$OUT" "$DEPS"

# общий разбор текста — из Windows-версии
cp ../windows/src/text.c Sources/Core/text.c
cp ../windows/src/text.h Sources/Core/include/text.h

swift build -c release --arch arm64 --arch x86_64
BIN=$(swift build -c release --arch arm64 --arch x86_64 --show-bin-path)/AudioKeyboard

# библиотеки распознавания
if [ ! -f "$DEPS/libvosk.dylib" ]; then
  python3 -m pip download vosk==0.3.45 --no-deps --only-binary=:all: --platform macosx_10_6_universal2 -d "$DEPS/whl" -q || \
  python3 -m pip download vosk --no-deps --only-binary=:all: --platform macosx_10_6_universal2 -d "$DEPS/whl" -q
  (cd "$DEPS" && unzip -oq whl/vosk-*.whl 'vosk/libvosk.dylib' && mv vosk/libvosk.dylib . && rmdir vosk)
fi
SO=sherpa-onnx-v2.0.4-osx-universal2-shared-no-tts
if [ ! -d "$DEPS/$SO" ]; then
  curl -sSfL -o "$DEPS/so.tar.bz2" "https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/$SO.tar.bz2"
  tar -xjf "$DEPS/so.tar.bz2" -C "$DEPS"
fi
if [ ! -d "$DEPS/vosk-model-small-ru-0.22" ]; then
  curl -sSfL -o "$DEPS/model.zip" https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip
  (cd "$DEPS" && unzip -oq model.zip)
fi

rm -rf "$APP"; mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Resources"
cp "$BIN" "$APP/Contents/MacOS/AudioKeyboard"
cp Resources/Info.plist "$APP/Contents/Info.plist"
cp Resources/lopro.png "$APP/Contents/Resources/"
iconutil -c icns Resources/AppIcon.iconset -o "$APP/Contents/Resources/AppIcon.icns"
cp "$DEPS/libvosk.dylib" "$APP/Contents/Frameworks/"
cp -a "$DEPS/$SO"/lib/libsherpa-onnx-c-api.dylib "$DEPS/$SO"/lib/libonnxruntime*.dylib "$APP/Contents/Frameworks/"
cp -R "$DEPS/vosk-model-small-ru-0.22" "$APP/Contents/Resources/model-small"
rm -rf "$APP/Contents/Resources/model-small/README" 2>/dev/null || true
cp ../windows/src/readme.txt "$APP/Contents/Resources/readme.txt" 2>/dev/null || true

echo "--- архитектуры"; for f in "$APP/Contents/MacOS/AudioKeyboard" "$APP"/Contents/Frameworks/*.dylib; do lipo -info "$f"; done
echo "--- зависимости sherpa"; otool -L "$APP/Contents/Frameworks/libsherpa-onnx-c-api.dylib" | head -8; otool -l "$APP/Contents/Frameworks/libsherpa-onnx-c-api.dylib" | grep -A2 LC_RPATH | grep path || true

codesign --force --deep --sign - "$APP"
codesign --verify --deep "$APP" && echo "подпись ad-hoc: ok"

# .dmg: программа + ярлык «Программы»
STAGE="$OUT/dmg"; rm -rf "$STAGE"; mkdir -p "$STAGE"; cp -R "$APP" "$STAGE/"; ln -s /Applications "$STAGE/Программы"
cp Resources/first-launch.txt "$STAGE/Как открыть в первый раз.txt"
DMG="$OUT/LoPro-Audioklaviatura-$VER-mac.dmg"; rm -f "$DMG"
hdiutil create -volname "$NAME" -srcfolder "$STAGE" -ov -format UDZO "$DMG" >/dev/null
ls -la "$DMG"
