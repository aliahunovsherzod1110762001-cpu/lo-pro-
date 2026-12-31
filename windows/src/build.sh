set -e
cd /home/claude/dik2
x86_64-w64-mingw32-gcc -DBZ_NO_STDIO -O2 -municode -mwindows -Wall -Wno-misleading-indentation -Wno-parentheses -o Diktovka.exe main.c text.c online.c giga.c tiny.c untar.c bz2.o miniz.o app.res libtinyasr.a -lwinmm -lwininet -lcomctl32 -lgdi32 -luser32 -lshell32 -ladvapi32 -lcrypt32 -lole32 -lcomdlg32 -lwtsapi32 -lws2_32 -luserenv -lntdll -lbcrypt -static -s 2>&1 | grep -E "error|warning" || true
rm -rf app && mkdir -p app && cp Diktovka.exe app/ && cp ../dik/pkg/Diktovka/*.dll app/ && cp /home/claude/giga/so/*/lib/sherpa-onnx-c-api.dll /home/claude/giga/so/*/lib/onnxruntime.dll /home/claude/giga/so/*/lib/onnxruntime_providers_shared.dll app/ && cp -r ../dik/pkg/Diktovka/model-small app/
cp readme.txt "app/Прочитай меня.txt"
cp licenses-tinyasr.txt "app/Лицензии TinyASR.txt"
