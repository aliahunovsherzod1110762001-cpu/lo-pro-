#!/bin/sh
# Сборка под Windows из Linux (mingw-w64). Готовый установщик: Diktovka-Setup.exe
set -e
cd "$(dirname "$0")"
CC=x86_64-w64-mingw32-gcc
mkdir -p build/app build/bz2
# Библиотеки распознавания (кладутся рядом с программой)
[ -f build/vosk.zip ] || curl -L -o build/vosk.zip https://github.com/alphacep/vosk-api/releases/download/v0.3.45/vosk-win64-0.3.45.zip
[ -f build/sherpa.tar.bz2 ] || curl -L -o build/sherpa.tar.bz2 https://github.com/k2-fsa/sherpa-onnx/releases/download/v2.0.4/sherpa-onnx-v2.0.4-win-x64-shared-MT-Release-no-tts.tar.bz2
[ -f build/model.zip ] || curl -L -o build/model.zip https://alphacephei.com/vosk/models/vosk-model-small-ru-0.22.zip
(cd build && unzip -oq vosk.zip && tar -xjf sherpa.tar.bz2 && unzip -oq model.zip)
for f in libvosk.dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll; do x86_64-w64-mingw32-strip --strip-debug -o build/app/$f build/vosk-win64-0.3.45/$f; done
cp build/sherpa-onnx-*/lib/sherpa-onnx-c-api.dll build/sherpa-onnx-*/lib/onnxruntime.dll build/sherpa-onnx-*/lib/onnxruntime_providers_shared.dll build/app/
rm -rf build/app/model-small && cp -r build/vosk-model-small-ru-0.22 build/app/model-small
for f in blocksort huffman crctable randtable compress decompress bzlib; do $CC -c -O2 -DBZ_NO_STDIO -w -o build/bz2/$f.o third_party/bz2/$f.c; done
$CC -c -O2 -o build/miniz.o third_party/miniz/miniz.c
x86_64-w64-mingw32-windres -c 65001 -I src src/app.rc -O coff -o build/app.res
$CC -O2 -municode -mwindows -DBZ_NO_STDIO -Isrc -Ithird_party -Ithird_party/sherpa -o build/app/Diktovka.exe \
  src/main.c src/text.c src/online.c src/giga.c src/untar.c build/bz2/*.o build/miniz.o build/app.res \
  -lwinmm -lwininet -lcomctl32 -lgdi32 -luser32 -lshell32 -ladvapi32 -lcrypt32 -lole32 -lcomdlg32 -lwtsapi32 -static -s
cp src/readme.txt "build/app/Прочитай меня.txt"
rm -f build/payload.zip && (cd build/app && zip -qr -9 ../payload.zip .)
(cd build && cp ../src/app.ico ../src/app.manifest . && sed 's#"payload.zip"#"payload.zip"#' ../src/setup.rc > setup.rc && x86_64-w64-mingw32-windres -c 65001 setup.rc -O coff -o setup.res)
$CC -O2 -municode -mwindows -Ithird_party -o Diktovka-Setup.exe src/setup.c build/miniz.o build/setup.res -lcomctl32 -lole32 -luuid -lshell32 -luser32 -lgdi32 -lmsimg32 -ladvapi32 -static -s
echo "Готово: Diktovka-Setup.exe"
