// Окна: настройки (4 вкладки), словарь, исправление фразы.
import AppKit
import AVFoundation
import Carbon
import SwiftUI

final class SettingsModel: ObservableObject {
    @Published var tab = 0
    @Published var check = ""
    @Published var tick = 0          // обновить статус моделей и разрешений
}

struct SettingsView: View {
    @ObservedObject var model: SettingsModel
    var body: some View {
        TabView(selection: $model.tab) {
            GeneralTab(model: model).tabItem { Text("Основное") }.tag(0)
            RecTab(model: model).tabItem { Text("Распознавание") }.tag(1)
            TextTab().tabItem { Text("Текст") }.tag(2)
            AboutTab().tabItem { Text("О программе") }.tag(3)
        }
        .padding(16)
        .frame(width: 640, height: 560)
    }
}

private struct Row<C: View>: View {
    let title: String
    let content: C
    init(_ title: String, @ViewBuilder content: () -> C) { self.title = title; self.content = content() }
    var body: some View {
        HStack(alignment: .firstTextBaseline) { Text(title).frame(width: 210, alignment: .leading); content; Spacer(minLength: 0) }
    }
}

struct HotkeyField: View {
    @Binding var code: Int
    @Binding var mods: Int
    @State private var recording = false
    @State private var monitor: Any?
    var body: some View {
        Button(action: toggle) { Text(recording ? "Нажми сочетание…" : KeyName.label(code, mods)).frame(width: 200) }
    }
    private func toggle() {
        if recording { end(); return }
        recording = true; HotKeys.s.unregisterAll()
        monitor = NSEvent.addLocalMonitorForEvents(matching: .keyDown) { e in
            if e.keyCode == UInt16(kVK_Escape) { end(); return nil }
            var m = 0; let f = e.modifierFlags
            if f.contains(.command) { m |= cmdKey }
            if f.contains(.option) { m |= optionKey }
            if f.contains(.control) { m |= controlKey }
            if f.contains(.shift) { m |= shiftKey }
            let c = Int(e.keyCode)
            if m & (cmdKey | optionKey | controlKey) == 0 && !KeyName.isFKey(c) { NSSound.beep(); return nil }   // одна буква без ⌥/⌃/⌘ мешала бы печатать
            code = c; mods = m; end(); return nil
        }
    }
    private func end() {
        if let m = monitor { NSEvent.removeMonitor(m) }
        monitor = nil; recording = false
        DispatchQueue.main.async { if let e = HotKeys.s.apply() { Tip.s.show(e, 5000) } }
    }
}

struct GeneralTab: View {
    @ObservedObject var model: SettingsModel
    @ObservedObject var c = Cfg.s
    @State private var login = Login.enabled
    @State private var mics: [Mic.Device] = Mic.devices()
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            Row("Включить и выключить диктовку") { HotkeyField(code: $c.hotCode, mods: $c.hotMods) }
            Row("Исправить последнюю фразу") { HotkeyField(code: $c.fixCode, mods: $c.fixMods) }
            Text("Нажми на кнопку и затем нужное сочетание. Нужна ⌥, ⌃ или ⌘, кроме F-клавиш. Esc — отмена.").font(.caption).foregroundColor(.secondary)
            Divider()
            Row("Как слушать") {
                Picker("", selection: $c.hold) { Text("Нажал — говоришь, нажал ещё раз — стоп").tag(false); Text("Держишь — говоришь").tag(true) }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            Row("Остановиться, если молчу") {
                Picker("", selection: $c.autostop) { ForEach(0..<STOP_NAMES.count, id: \.self) { Text(STOP_NAMES[$0]).tag($0) } }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            Row("Микрофон") {
                Picker("", selection: $c.mic) {
                    Text("Как в системе (по умолчанию)").tag("")
                    ForEach(mics, id: \.uid) { Text($0.name).tag($0.uid) }
                }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            Divider()
            Toggle("Запускать вместе с macOS", isOn: $login).onChange(of: login) { Login.set($0) }
            Toggle("Показывать, что слышу (подсказка внизу экрана)", isOn: $c.showTip)
            Toggle("Звуковой сигнал при включении и выключении", isOn: $c.beep)
            Divider()
            PermissionsView(model: model)
            Spacer()
        }
        .padding(12)
        .onAppear { mics = Mic.devices(); login = Login.enabled }
    }
}

struct PermissionsView: View {
    @ObservedObject var model: SettingsModel
    var body: some View {
        let ax = Typer.trusted
        let mic = AVCaptureDevice.authorizationStatus(for: .audio)
        VStack(alignment: .leading, spacing: 8) {
            Text("Разрешения macOS").font(.headline)
            HStack {
                Text(ax ? "✓ Печать в другие программы разрешена" : "✗ Нужен «Универсальный доступ», чтобы печатать в другие программы")
                    .foregroundColor(ax ? .green : .orange)
                Spacer()
                if !ax { Button("Разрешить…") { Typer.askTrust(); Typer.openAccessibility() } }
            }
            HStack {
                Text(mic == .authorized ? "✓ Микрофон разрешён" : mic == .notDetermined ? "Микрофон: спрошу при первой диктовке" : "✗ Доступ к микрофону запрещён")
                    .foregroundColor(mic == .authorized ? .green : mic == .notDetermined ? .secondary : .orange)
                Spacer()
                if mic == .denied || mic == .restricted { Button("Открыть настройки…") { Typer.openMicPrivacy() } }
                if mic == .notDetermined { Button("Разрешить") { AVCaptureDevice.requestAccess(for: .audio) { _ in DispatchQueue.main.async { model.tick += 1 } } } }
            }
        }
        .id(model.tick)
    }
}

struct RecTab: View {
    @ObservedObject var model: SettingsModel
    @ObservedObject var c = Cfg.s
    @ObservedObject var dl = Downloader.s
    @State private var key = ""
    var body: some View {
        let info = Online.list[c.engine]
        VStack(alignment: .leading, spacing: 12) {
            Row("Язык") {
                Picker("", selection: $c.lang) { ForEach(0..<LANGS.count, id: \.self) { Text(LANGS[$0]).tag($0) } }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            Row("Как распознавать") {
                Picker("", selection: $c.engine) { ForEach(0..<Online.list.count, id: \.self) { Text(Online.list[$0].name).tag($0) } }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            if c.engine == 0 { offline } else { onlineFields(info) }
            Spacer()
            Divider()
            HStack(alignment: .center, spacing: 10) {
                VStack(alignment: .leading, spacing: 2) {
                    Text("Папка для моделей")
                    Text(Paths.models.path).font(.caption).foregroundColor(.secondary).lineLimit(1).truncationMode(.middle)
                }
                Spacer()
                Button("Изменить…") { ModelsFolder.choose(); model.tick += 1 }
            }.id(model.tick)
        }
        .padding(12)
        .onAppear { key = c.engine > 0 ? Keychain.get("key\(c.engine)") : "" }
        .onChange(of: c.engine) { e in key = e > 0 ? Keychain.get("key\(e)") : ""; model.check = "" }
        .onReceive(NotificationCenter.default.publisher(for: .modelsChanged)) { _ in model.tick += 1 }
    }

    private var offline: some View {
        let list = modelsFor(c.lang)
        let sel = Binding<Int>(get: { c.q[c.lang] }, set: { c.q[c.lang] = $0 })
        let i = modelFind(c.lang, c.q[c.lang]) ?? list.first ?? 0
        let ok = modelOK(i)
        return VStack(alignment: .leading, spacing: 10) {
            Row("Качество") {
                Picker("", selection: sel) { ForEach(list, id: \.self) { Text(MODELS[$0].name).tag(MODELS[$0].tier) } }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            Text(statusText(i, ok)).fixedSize(horizontal: false, vertical: true).foregroundColor(dl.errorFor == i ? .orange : .primary)
            if dl.active != nil {
                ProgressView(value: dl.progress)
                HStack { Text(dl.line).font(.caption); Spacer(); Button("Отмена") { dl.cancel() } }
            } else if !ok {
                HStack(spacing: 10) {
                    Button(dl.errorFor == i ? "Ещё раз" : "Скачать") { dl.start(i) }
                    Button("Из файла…") { fromFile(i) }
                    Button("Ссылка") { if let u = URL(string: MODELS[i].page ?? MODELS[i].url) { NSWorkspace.shared.open(u) } }
                }
            }
        }
        .id(model.tick)
    }
    private func statusText(_ i: Int, _ ok: Bool) -> String {
        if dl.errorFor == i && !dl.error.isEmpty { return dl.error }
        if ok { return MODELS[i].about }
        var s = "Эту модель (\(MODELS[i].size)) нужно скачать один раз."
        if i == M_GIGA3 && modelOK(M_GIGA2) { s += " Пока работает GigaAM v2, она уже скачана." }
        else if i == M_GIGA4 && modelOK(M_GIGA3P) { s += " Пока работает GigaAM v3, она уже скачана." }
        else if i == M_ML2UZ && modelOK(M_UZ600) { s += " Пока работает GigaAM Uzbek, она уже скачана." }
        else if MODELS[i].tier > 0 && modelOK(modelFind(c.lang, 0)) { s += " Пока будет работать быстрая." }
        return s + " Если не скачивается: «Ссылка» откроет её в браузере, потом нажми «Из файла…».\n\n" + MODELS[i].about
    }
    private func fromFile(_ i: Int) {
        let p = NSOpenPanel(); p.canChooseFiles = true; p.canChooseDirectories = false; p.allowsMultipleSelection = false
        p.message = "Выбери скачанный архив модели (.zip или .tar.bz2) или файл модели"
        if p.runModal() == .OK, let u = p.url { dl.install(i, from: u) }
    }
    @ViewBuilder private func onlineFields(_ info: Online.Info) -> some View {
        if info.needKey {
            Row("Ключ") { SecureField("вставь ключ", text: $key).frame(width: 320).onChange(of: key) { Keychain.set("key\(c.engine)", $0) } }
        }
        if info.extra == 1 { Row("Регион") { TextField("например westeurope", text: $c.region).frame(width: 320) } }
        if info.extra == 2 { Row("Адрес сервера") { TextField("http://192.168.1.10:8000/v1", text: $c.srvUrl).frame(width: 320) } }
        if info.hasModel {
            Row("Модель") {
                TextField(info.model, text: Binding(get: { c.models[c.engine] }, set: { c.models[c.engine] = $0 })).frame(width: 320)
            }
        }
        Text(info.help).font(.callout).fixedSize(horizontal: false, vertical: true)
        Text("Звук фраз будет отправляться в \(info.name). Если связи нет, программа напишет текст офлайн.").font(.caption).foregroundColor(.secondary)
        HStack {
            Button("Проверить") {
                model.check = "Проверяю…"
                Online.check(engine: c.engine, p: Online.Params(key: key, region: c.region, url: c.srvUrl, model: c.models[c.engine], lang: c.lang)) { model.check = $0 }
            }
            Text(model.check)
        }
    }
}

struct TextTab: View {
    @ObservedObject var c = Cfg.s
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Toggle("Начинать с заглавной буквы", isOn: $c.capStart)
            Toggle("Писать числа цифрами («двадцать пять» → 25)", isOn: $c.digits)
            Toggle("Ставить пробел перед новой диктовкой", isOn: $c.spaceBefore)
            Toggle("Понимать знаки и команды голосом", isOn: $c.voiceCmds)
            Toggle("Оставлять знаки, которые ставит модель или сервис", isOn: $c.enginePunct)
            Divider()
            Text("Команды голосом").font(.headline)
            Text("""
            Русский: «запятая», «точка», «вопросительный знак», «восклицательный знак», «двоеточие», «тире», «новая строка», «новый абзац», «открыть скобку». Отдельной фразой: «отправить» (Return), «удали» (стереть фразу), «удали слово», «стоп».

            English: comma, period, question mark, new line, send, delete, stop.
            O‘zbekcha: vergul, nuqta, so'roq belgisi, yangi qator, yubor, o'chir.
            Қазақша: үтір, нүкте, сұрақ белгісі, жаңа жол, жібер, өшір, тоқта.
            Беларуская: коска, кропка, пытальнік, новы радок, адправіць, выдалі, стоп.
            Кыргызча: үтүр, чекит, суроо белгиси, жаңы сап, жөнөт, өчүр, токто.
            Türkmençe: otur, nokat, sorag belgisi, täze setir, iber, poz, dur.
            Тоҷикӣ: вергул, нуқта, аломати савол, сатри нав, фирист, нест кун, ист.
            """).font(.callout).fixedSize(horizontal: false, vertical: true)
            Button("Словарь и обучение…") { AppCtl.shared.showDict() }
            Spacer()
        }
        .padding(12)
    }
}

struct AboutTab: View {
    @ObservedObject var c = Cfg.s
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(spacing: 14) {
                if let img = Bundle.main.url(forResource: "lopro", withExtension: "png").flatMap({ NSImage(contentsOf: $0) }) {
                    Image(nsImage: img).resizable().frame(width: 60, height: 60).cornerRadius(13)
                }
                VStack(alignment: .leading, spacing: 2) {
                    Text(SHORTNAME).font(.system(size: 24, weight: .semibold))
                    Text("Lo Pro Program · версия \(VERSION)").foregroundColor(.secondary)
                }
            }
            Text("Мне всегда было неудобно печатать на компьютере. На телефоне я пользуюсь голосовым вводом Google-клавиатуры, а нормального аналога для компьютера не нашёл, поэтому сделал свой. Нажимаешь горячую клавишу, говоришь, и текст печатается в любой программе. Работает без интернета и почти не нагружает компьютер. Программа бесплатная, пользуйтесь. Код открыт: можно посмотреть, что внутри нет ничего лишнего.")
                .fixedSize(horizontal: false, vertical: true)
            Text("По умолчанию включается сочетанием \(KeyName.label(c.hotCode, c.hotMods)) (⌥ и клавиша слева от 1). Если неудобно, смените его на вкладке «Основное».")
                .fixedSize(horizontal: false, vertical: true)
            HStack(spacing: 10) {
                Button("GitHub") { NSWorkspace.shared.open(URL(string: GITHUB)!) }
                Button("Telegram") { NSWorkspace.shared.open(URL(string: TELEGRAM)!) }
                Text("t.me/loproprogram").foregroundColor(.secondary)
            }
            Row("Выгружать модель из памяти") {
                Picker("", selection: $c.unload) { ForEach(0..<UNLOAD_NAMES.count, id: \.self) { Text(UNLOAD_NAMES[$0]).tag($0) } }.labelsHidden().frame(width: 360, alignment: .leading)
            }
            HStack(spacing: 10) {
                Button("Открыть папку с настройками и словарём") { NSWorkspace.shared.open(Paths.support) }
                Button("Сбросить настройки") { AppCtl.shared.resetSettings() }
            }
            Button("Удалить Аудиоклавиатуру с этого Mac…") { AppCtl.shared.uninstall() }
            Spacer()
        }
        .padding(12)
    }
}

struct DictView: View {
    @State private var text: String = (try? String(contentsOf: Paths.dict, encoding: .utf8)) ?? ""
    @State private var saved = ""
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Здесь то, чему Аудиоклавиатура научилась. Каждая строка: что программа слышит = что написать. Можно дописывать свои слова.")
                .fixedSize(horizontal: false, vertical: true)
            TextEditor(text: $text).font(.system(size: 13, design: .monospaced)).border(Color.secondary.opacity(0.3))
            HStack {
                Text(saved).foregroundColor(.secondary)
                Spacer()
                Button("Сохранить") {
                    try? text.write(to: Paths.dict, atomically: true, encoding: .utf8); TX.loadDict()
                    saved = "Сохранено. Правил: \(TX.rulesCount)"
                }.keyboardShortcut("s")
            }
        }
        .padding(16).frame(width: 560, height: 460)
    }
}

final class FixModel: ObservableObject { @Published var text = "" }

struct FixView: View {
    @ObservedObject var m: FixModel
    var body: some View {
        VStack(alignment: .leading, spacing: 10) {
            Text("Исправь последнюю фразу. Аудиоклавиатура заменит текст и запомнит ошибку, чтобы в следующий раз писать правильно.")
                .fixedSize(horizontal: false, vertical: true)
            TextEditor(text: $m.text).font(.system(size: 15)).frame(height: 90).border(Color.secondary.opacity(0.3))
            HStack {
                Spacer()
                Button("Отмена") { AppCtl.shared.fixWin?.close() }.keyboardShortcut(.cancelAction)
                Button("Исправить") { AppCtl.shared.applyFix(m.text) }.keyboardShortcut(.defaultAction)
            }
        }
        .padding(16).frame(width: 520)
    }
}
