#!/bin/bash
# Проверка на сервере сборки: распознавание из wav (Vosk и GigaAM v3) и снимки окон.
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
run giga3-punct-nat 3 nat16.wav
run giga3-cmd 2 cmd16.wav
# печать в настоящее окно: TextEdit
osascript -e 'tell application "TextEdit" to activate' -e 'tell application "TextEdit" to make new document' >/dev/null; sleep 2
"$EXE" --wav "$PWD/tests/cmd16.wav" --q 2 --type > "$T/type.log" 2>&1; sleep 1
osascript -e 'tell application "TextEdit" to get text of document 1' > "$T/textedit.txt" 2>&1
echo "== печать в TextEdit:"; cat "$T/textedit.txt"
grep -q "Привет, это проверка" "$T/textedit.txt" || { echo "!! печать не дошла"; fail=1; }
osascript -e 'tell application "TextEdit" to quit saving no' >/dev/null 2>&1 || true
# горячие клавиши
"$EXE" --hotkeytest > "$T/hotkey.log" 2>&1 & HK=$!; sleep 4
osascript -e 'tell application "System Events" to key code 50 using option down'; sleep 1
osascript -e 'tell application "System Events" to key code 6 using {control down, option down}'; sleep 2
kill $HK 2>/dev/null; echo "== горячие клавиши:"; cat "$T/hotkey.log"
grep -q "hotkey 1 down" "$T/hotkey.log" || { echo "!! горячая клавиша не сработала"; fail=1; }
"$EXE" --snapshot "$PWD/$T/shots" > "$T/snapshot.log" 2>&1; echo "== снимки (код $?)"; cat "$T/snapshot.log"; ls -la "$T/shots" || true
exit $fail
