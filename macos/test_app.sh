#!/bin/bash
# Проверка на сервере сборки: распознавание из wav (Vosk, GigaAM v3 и v4), своя папка моделей и снимки окон.
set -uo pipefail
cd "$(dirname "$0")"
APP="build/Lo Pro Аудиоклавиатура.app"; EXE="$APP/Contents/MacOS/AudioKeyboard"
T=build/test; mkdir -p "$T"; fail=0
SUP="$HOME/Library/Application Support/LoPro Audioklaviatura"
run() { # имя, качество, wav
  "$EXE" --wav "$PWD/tests/$3" --q "$2" > "$T/$1.log" 2>&1; echo "== $1 (код $?)"; grep -E "type:|error|local open|giga |model " "$T/$1.log"
  grep -q "type: \[.\+\]" "$T/$1.log" || { echo "!! $1: текста нет"; fail=1; }
}
run vosk-cmd 0 cmd16.wav
run vosk-nat 0 nat16.wav
mkdir -p "$SUP/models"
for m in sherpa-onnx-nemo-ctc-punct-giga-am-v3-russian-2025-12-16 sherpa-onnx-nemo-ctc-giga-am-v3-russian-2025-12-16; do
  [ -d "$SUP/models/$m" ] || curl -sSfL "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/$m.tar.bz2" | tar -xj -C "$SUP/models"
done
run giga3-punct-fallback 3 nat16.wav   # «Лучшее» = v4 ещё не скачана → работает v3 со знаками
run giga3-cmd 2 cmd16.wav
# своя папка для моделей: v4 скачивается туда, а v3 из прежней папки по-прежнему находится
defaults write com.lopro.audioklaviatura modelsDir "$HOME/OtherModels"
"$EXE" --download 12 > "$T/download-12.log" 2>&1; echo "== загрузка GigaAM v4 в свою папку (код $?)"; cat "$T/download-12.log"; ls "$HOME/OtherModels"
run giga4-nat 3 nat16.wav
run giga4-cmd 3 cmd16.wav
run giga3-cmd-olddir 2 cmd16.wav
grep -q "local open 12" "$T/giga4-nat.log" || { echo "!! GigaAM v4 не открылась"; fail=1; }
# печать в другую программу: окно-приёмник в отдельном процессе
"$EXE" --receiver "$PWD/$T/typed.txt" > "$T/receiver.log" 2>&1 & RCV=$!; sleep 4
"$EXE" --wav "$PWD/tests/cmd16.wav" --q 2 --type > "$T/type.log" 2>&1
"$EXE" --wav "$PWD/tests/nat16.wav" --q 3 --type >> "$T/type.log" 2>&1
"$EXE" --typetest " Ёлка, йод, щука — «кавычки» 50% №5 🙂 конец" >> "$T/type.log" 2>&1; sleep 2
kill $RCV 2>/dev/null; echo "== напечатано в другом окне:"; cat "$T/typed.txt"; echo
grep -q "Привет, это проверка диктовки" "$T/typed.txt" && grep -qi "не опаздывай" "$T/typed.txt" && grep -q "🙂 конец" "$T/typed.txt" || { echo "!! печать не дошла"; cat "$T/type.log"; fail=1; }
# горячие клавиши
"$EXE" --hotkeytest > "$T/hotkey.log" 2>&1 & HK=$!; sleep 4
osascript -e 'tell application "System Events" to key code 50 using option down'; sleep 1
osascript -e 'tell application "System Events" to key code 6 using {control down, option down}'; sleep 2
kill $HK 2>/dev/null; echo "== горячие клавиши:"; cat "$T/hotkey.log"
grep -q "hotkey 1 down" "$T/hotkey.log" || { echo "!! горячая клавиша не сработала"; fail=1; }
# настоящий путь микрофона: звук через виртуальное устройство BlackHole
if brew install --cask blackhole-2ch >/dev/null 2>&1 && brew install switchaudio-osx >/dev/null 2>&1; then
  sudo killall coreaudiod 2>/dev/null; sleep 5
  SwitchAudioSource -a; SwitchAudioSource -t output -s "BlackHole 2ch"; SwitchAudioSource -t input -s "BlackHole 2ch"
  "$EXE" --listen --q 3 > "$T/mic.log" 2>&1 & L=$!; sleep 5
  afplay tests/nat16.wav; wait $L; echo "== микрофон:"; cat "$T/mic.log"
  grep -q "type: \[.\+\]" "$T/mic.log" || echo "!! микрофон: текста нет (не считаю ошибкой сборки)"
else echo "== микрофон: BlackHole не установился, пропускаю"; fi
# загрузка моделей из программы: zip (Vosk) и tar.bz2 (Parakeet)
for m in 2 6; do "$EXE" --download $m > "$T/download-$m.log" 2>&1; echo "== загрузка модели $m (код $?)"; cat "$T/download-$m.log"; done
"$EXE" --snapshot "$PWD/$T/shots" > "$T/snapshot.log" 2>&1; echo "== снимки (код $?)"; cat "$T/snapshot.log"; ls -la "$T/shots" || true
exit $fail
