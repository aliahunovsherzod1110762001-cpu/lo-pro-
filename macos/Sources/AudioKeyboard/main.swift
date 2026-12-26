// Lo Pro Аудиоклавиатура для macOS: значок в строке меню, горячая клавиша, диктовка в любую программу.
import AppKit
import AVFoundation
import Core
import SwiftUI

final class AppCtl: NSObject, NSApplicationDelegate, NSMenuDelegate {
    static var testMode = false
    static var typeInTest = false     // проверка: печатать в настоящее окно (TextEdit)
    static let shared = AppCtl()

    private var status: NSStatusItem?
    private(set) var state: RecState = .idle
    private var tst = TxState(needSpace: 0, capNext: 1)
    private var lastTargetPid: pid_t = 0
    private var lastTypeTime = Date.distantPast
    private var lastTyped: [Int32] = []
    private var lastShown = ""
    private var lastApp: NSRunningApplication?
    private var finalTipUntil = Date.distantPast
    private var settingsWin: NSWindow?, dictWin: NSWindow?
    private(set) var fixWin: NSWindow?
    private let model = SettingsModel()
    private let fixModel = FixModel()
    private var unloadTimer: Timer?

    // MARK: запуск
    func applicationDidFinishLaunching(_ n: Notification) {
        let args = CommandLine.arguments
        func arg(_ k: String) -> String? { args.firstIndex(of: k).flatMap { $0 + 1 < args.count ? args[$0 + 1] : nil } }
        let c = Cfg.s
        if let l = arg("--lang"), let v = Int(l) { c.lang = v }
        if let q = arg("--q"), let v = Int(q) { c.q[c.lang] = v }
        if let w = arg("--wav") { AppCtl.testMode = true; try? FileManager.default.removeItem(at: Paths.log); Recognizer.s.wavTest = URL(fileURLWithPath: w) }
        if args.contains("--type") { AppCtl.typeInTest = true }
        let snap = arg("--snapshot")
        if snap != nil { AppCtl.testMode = true }
        if let p = arg("--receiver") { receiver(URL(fileURLWithPath: p)); return }
        if let m = arg("--download"), let i = Int(m) {   // проверка: скачать и распаковать модель
            AppCtl.testMode = true; logLine("download \(MODELS[i].dir)")
            Downloader.s.start(i)
            Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { t in
                if Downloader.s.active == nil { t.invalidate(); logLine("download result: ok=\(modelOK(i)) \(Downloader.s.error)"); exit(modelOK(i) ? 0 : 3) }
            }
            return
        }
        if let t = arg("--typetest") {   // проверка: напечатать строку в активное окно другой программы
            AppCtl.testMode = true
            DispatchQueue.main.asyncAfter(deadline: .now() + 1) {
                var codes = TX.w(t.replacingOccurrences(of: "\\n", with: "\n")).dropLast().map { Int32($0) }
                codes.append(Int32(K_ENTER))
                Typer.type(codes) { logLine("typed \(codes.count)"); DispatchQueue.main.asyncAfter(deadline: .now() + 1) { exit(0) } }
            }
            return
        }

        if !AppCtl.testMode {
            let others = NSRunningApplication.runningApplications(withBundleIdentifier: Bundle.main.bundleIdentifier ?? "").filter { $0 != NSRunningApplication.current }
            if !others.isEmpty {   // уже работает: просим её показать настройки
                DistributedNotificationCenter.default().postNotificationName(.init("com.lopro.audioklaviatura.show"), object: nil, userInfo: nil, deliverImmediately: true)
                NSApp.terminate(nil); return
            }
            DistributedNotificationCenter.default().addObserver(self, selector: #selector(showSettingsN), name: .init("com.lopro.audioklaviatura.show"), object: nil)
        }
        TX.loadDict()
        setupStatus()
        let r = Recognizer.s
        r.onState = { [weak self] in self?.setState($0) }
        r.onPartial = { [weak self] t in guard let self = self, Cfg.s.showTip, !t.isEmpty else { return }; Tip.s.show(t, 0); _ = self }
        r.onFinal = { [weak self] t, rich in self?.handleFinal(t, rich: rich) }
        r.onError = { [weak self] e in self?.setState(.error); Tip.s.show(e, 6000); logLine("error: \(e)") }
        HotKeys.s.handler = { [weak self] id, pressed in self?.hotkey(id, pressed) }
        HotKeys.s.install()
        let hkErr = AppCtl.testMode ? nil : HotKeys.s.apply()
        unloadTimer = Timer.scheduledTimer(withTimeInterval: 60, repeats: true) { _ in Recognizer.s.unloadIdle() }
        if !AppCtl.testMode { Login.refresh() }

        if Recognizer.s.wavTest != nil { startListening(); watchTest(); return }
        if args.contains("--listen") {   // проверка: настоящий микрофон (на сервере — виртуальный BlackHole)
            AppCtl.testMode = true; try? FileManager.default.removeItem(at: Paths.log)
            logLine("mic devices: \(Mic.devices().map { $0.name })")
            startListening(); watchTest(); return
        }
        if let d = snap { snapshots(URL(fileURLWithPath: d)); return }
        if args.contains("--hotkeytest") {   // проверка: глобальные клавиши срабатывают
            AppCtl.testMode = true; logLine("hotkeys: \(HotKeys.s.apply() ?? "ok") \(KeyName.label(c.hotCode, c.hotMods)) / \(KeyName.label(c.fixCode, c.fixMods))")
            HotKeys.s.handler = { id, pressed in logLine("hotkey \(id) \(pressed ? "down" : "up")") }
            DispatchQueue.main.asyncAfter(deadline: .now() + 15) { exit(0) }; return
        }

        if !c.welcomed {
            c.welcomed = true; Login.set(true)
            showSettings(0)
            Tip.s.show("\(SHORTNAME) работает. Встань в любое поле, нажми \(KeyName.label(c.hotCode, c.hotMods)) и говори. Значок микрофона — в строке меню вверху.", 9000)
            AVCaptureDevice.requestAccess(for: .audio) { _ in DispatchQueue.main.async { self.model.tick += 1 } }
            if !Typer.trusted { Typer.askTrust() }
        } else if !args.contains("--tray") { showSettings(0) }
        if let e = hkErr { Tip.s.show(e, 6000) }
    }
    func applicationShouldTerminateAfterLastWindowClosed(_ s: NSApplication) -> Bool { false }
    @objc private func showSettingsN() { showSettings(0) }

    // MARK: значок в строке меню
    private func setupStatus() {
        let s = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        let m = NSMenu(); m.delegate = self; s.menu = m
        status = s; setIcon(.idle)
    }
    private func setIcon(_ st: RecState) {
        let name: String; var col: NSColor?
        switch st {
        case .listen: name = "mic.fill"; col = .systemRed
        case .load: name = "hourglass"; col = .systemOrange
        case .error: name = "mic.slash"
        case .idle: name = "mic"
        }
        var img = NSImage(systemSymbolName: name, accessibilityDescription: SHORTNAME)
        if let c = col { img = img?.withSymbolConfiguration(.init(paletteColors: [c])); img?.isTemplate = false } else { img?.isTemplate = true }
        status?.button?.image = img
        status?.button?.toolTip = st == .listen ? "\(SHORTNAME): слушаю" : SHORTNAME
    }
    func menuNeedsUpdate(_ m: NSMenu) {
        m.removeAllItems()
        let c = Cfg.s
        func add(_ t: String, _ sel: Selector) { let i = NSMenuItem(title: t, action: sel, keyEquivalent: ""); i.target = self; m.addItem(i) }
        add(Recognizer.s.want ? "Остановить диктовку" : "Начать диктовку   \(KeyName.label(c.hotCode, c.hotMods))", #selector(menuToggle))
        add("Исправить последнюю фразу…   \(KeyName.label(c.fixCode, c.fixMods))", #selector(menuFix))
        add("Словарь и обучение…", #selector(menuDict))
        m.addItem(.separator())
        if c.engine == 0, let b = bestModel(c.lang), c.q[c.lang] < MODELS[b].tier { add("Распознавать лучше…", #selector(menuBetter)) }
        add("Настройки…", #selector(menuSettings))
        add("О программе", #selector(menuAbout))
        m.addItem(.separator())
        add("Выйти", #selector(menuQuit))
    }
    @objc private func menuToggle() { toggle() }
    @objc private func menuFix() { openFix() }
    @objc private func menuDict() { showDict() }
    @objc private func menuBetter() { showSettings(1) }
    @objc private func menuSettings() { showSettings(0) }
    @objc private func menuAbout() { showSettings(3) }
    @objc private func menuQuit() { Recognizer.s.stop(); NSApp.terminate(nil) }

    // MARK: состояние
    private func setState(_ st: RecState) {
        state = st; setIcon(st)
        let c = Cfg.s
        switch st {
        case .load: if c.showTip { Tip.s.show("Готовлюсь…", 0) }
        case .listen: if c.showTip { Tip.s.show("Говори…", 0) }
        case .idle:
            if Recognizer.s.busy { if c.showTip { Tip.s.show("Распознаю…", 0) } }
            else if Date() > finalTipUntil { Tip.s.hide() }
        case .error: break
        }
    }

    // MARK: диктовка
    private func hotkey(_ id: UInt32, _ pressed: Bool) {
        if id == HotKeys.fixID { if pressed { openFix() }; return }
        if Cfg.s.hold { if pressed { startListening() } else { stopListening() } }
        else if pressed { toggle() }
    }
    func toggle() { if Recognizer.s.want { stopListening() } else { startListening() } }
    func startListening() {
        let r = Recognizer.s
        guard !r.want else { return }
        if r.wavTest == nil {
            switch AVCaptureDevice.authorizationStatus(for: .audio) {
            case .denied, .restricted:
                Tip.s.show("Разреши доступ к микрофону: Системные настройки → Конфиденциальность и безопасность → Микрофон.", 7000); Typer.openMicPrivacy(); return
            case .notDetermined:
                AVCaptureDevice.requestAccess(for: .audio) { ok in DispatchQueue.main.async { if ok { self.startListening() } } }; return
            default: break
            }
        }
        let front = NSWorkspace.shared.frontmostApplication
        let c = Cfg.s
        if front?.processIdentifier != lastTargetPid || Date().timeIntervalSince(lastTypeTime) > 120 {
            tst.needSpace = c.spaceBefore ? 1 : 0; tst.capNext = c.capStart ? 1 : 0
        }
        if c.beep && r.wavTest == nil { NSSound(named: "Tink")?.play() }
        r.start(Snap.now())
    }
    func stopListening() {
        guard Recognizer.s.want else { return }
        Recognizer.s.stop()
        if Cfg.s.beep { NSSound(named: "Pop")?.play() }
    }

    private func handleFinal(_ raw: String, rich: Bool) {
        if raw.trimmingCharacters(in: .whitespaces).isEmpty { return }
        let c = Cfg.s
        let front = NSWorkspace.shared.frontmostApplication
        let ours = front?.processIdentifier == getpid() && !AppCtl.testMode
        var opt = TxOpt(lang: Int32(c.lang), rich: rich ? 1 : 0, digits: c.digits ? 1 : 0, voiceCmds: c.voiceCmds ? 1 : 0, enginePunct: c.enginePunct ? 1 : 0)
        var out = [wchar_t](repeating: 0, count: 8192); var cmd: Int32 = 0
        var rw = TX.w(raw)
        let n = Int(tx_process(&rw, &out, 8192, &tst, &opt, &cmd))
        logLine("final(\(rich ? 1 : 0)): \(raw)")
        if Int(cmd) == Int(CMD_STOP) { stopListening(); Tip.s.show("Остановил", 1200); return }
        if AppCtl.testMode { logLine("type: [\(TX.s(Array(out[0..<n]) + [0]))] cmd=\(cmd)"); if !AppCtl.typeInTest { return } }
        if ours { Tip.s.show("Переключись в окно, куда писать, и диктуй там", 3000); return }
        var codes = Array(out[0..<n]).map { Int32($0) }
        if Int(cmd) == Int(CMD_ENTER) { codes = [Int32(K_ENTER)]; Tip.s.show("Отправил (Return)", 1500) }
        else if Int(cmd) == Int(CMD_DELWORD) { codes = [Int32(K_DELWORD)]; Tip.s.show("Стёр слово", 1500) }
        else if Int(cmd) == Int(CMD_UNDO) {
            guard front?.processIdentifier == lastTargetPid, !lastTyped.isEmpty else { Tip.s.show("Нечего отменять", 1500); return }
            codes = Array(repeating: Int32(K_BACK), count: lastTyped.count); Tip.s.show("Стёр последнюю фразу", 1500)
            tst.needSpace = lastTyped.first == 32 ? 1 : 0; lastTyped = []
        }
        if codes.isEmpty { return }
        if !Typer.trusted {
            let s = TX.s(codes.filter { $0 < 0xE000 } + [0]).trimmingCharacters(in: .whitespaces)
            Typer.copy(s); Typer.askTrust()
            Tip.s.show("Чтобы печатать в другие программы, разреши «Универсальный доступ»: Системные настройки → Конфиденциальность и безопасность → Универсальный доступ. Пока текст в буфере: нажми ⌘V.", 8000)
            return
        }
        Typer.type(codes)
        if Int(cmd) == Int(CMD_NONE) {
            lastTyped = codes
            lastShown = TX.s(codes + [0]).trimmingCharacters(in: .whitespaces)
            if c.showTip && !Recognizer.s.want { Tip.s.show(lastShown, 1800); finalTipUntil = Date().addingTimeInterval(1.8) }
        }
        lastTargetPid = front?.processIdentifier ?? 0; lastApp = front; lastTypeTime = Date()
    }

    // MARK: исправление последней фразы
    func openFix() {
        guard !lastShown.isEmpty, lastApp != nil else { Tip.s.show("Сначала продиктуй что-нибудь — потом здесь можно будет исправить последнюю фразу.", 3500); return }
        fixModel.text = lastShown
        if fixWin == nil {
            let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 520, height: 200), styleMask: [.titled, .closable], backing: .buffered, defer: false)
            w.title = "\(SHORTNAME) — исправить"; w.isReleasedWhenClosed = false
            w.contentView = NSHostingView(rootView: FixView(m: fixModel)); fixWin = w
        }
        fixWin?.center(); NSApp.activate(ignoringOtherApps: true); fixWin?.makeKeyAndOrderFront(nil)
    }
    func applyFix(_ text: String) {
        let fixed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        fixWin?.close()
        guard let app = lastApp, !lastTyped.isEmpty, !fixed.isEmpty, fixed != lastShown else { return }
        let info = TX.learn(lastShown, fixed); if !info.isEmpty { TX.saveDict() }
        let lead = lastTyped.first == 32
        let fw = TX.w(fixed).dropLast().map { Int32($0) }
        var codes = Array(repeating: Int32(K_BACK), count: lastTyped.count)
        if lead { codes.append(32) }
        codes += fw
        app.activate(options: [])
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.35) { Typer.type(codes) }
        lastTyped = (lead ? [32] : []) + fw; lastShown = fixed
        tst.needSpace = 1; tst.capNext = [".", "!", "?"].contains(fixed.last.map(String.init) ?? "") ? 1 : 0
        Tip.s.show(info.isEmpty ? "Исправил. Новых слов для словаря тут нет: знаки и заглавные я ставлю по командам." : "Запомнил: \(info)", 4000)
    }

    // MARK: окна
    func showSettings(_ tab: Int) {
        model.tab = tab; model.tick += 1
        if settingsWin == nil {
            let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 640, height: 560), styleMask: [.titled, .closable, .miniaturizable], backing: .buffered, defer: false)
            w.title = "\(SHORTNAME) — настройки"; w.isReleasedWhenClosed = false
            w.contentView = NSHostingView(rootView: SettingsView(model: model)); w.center(); settingsWin = w
        }
        NSApp.activate(ignoringOtherApps: true); settingsWin?.makeKeyAndOrderFront(nil)
    }
    func showDict() {
        let w = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 560, height: 460), styleMask: [.titled, .closable, .resizable], backing: .buffered, defer: false)
        w.title = "\(SHORTNAME) — словарь и обучение"; w.isReleasedWhenClosed = false
        w.contentView = NSHostingView(rootView: DictView()); w.center(); dictWin = w
        NSApp.activate(ignoringOtherApps: true); w.makeKeyAndOrderFront(nil)
    }
    func resetSettings() {
        let a = NSAlert(); a.messageText = "Сбросить все настройки?"; a.informativeText = "Словарь и скачанные модели останутся."
        a.addButton(withTitle: "Сбросить"); a.addButton(withTitle: "Отмена")
        guard a.runModal() == .alertFirstButtonReturn else { return }
        Cfg.s.reset(); Keychain.clear(); HotKeys.s.apply(); model.tick += 1
    }
    func uninstall() {
        let a = NSAlert(); a.messageText = "Удалить Аудиоклавиатуру с этого Mac?"
        a.informativeText = "Удалятся программа, скачанные модели, настройки и ключи. Словарь можно оставить: тогда при новой установке Аудиоклавиатура всё вспомнит."
        a.addButton(withTitle: "Удалить"); a.addButton(withTitle: "Отмена")
        a.showsSuppressionButton = true; a.suppressionButton?.title = "Оставить словарь"; a.suppressionButton?.state = .on
        guard a.runModal() == .alertFirstButtonReturn else { return }
        let keepDict = a.suppressionButton?.state == .on
        Recognizer.s.stop(); HotKeys.s.unregisterAll(); Login.set(false); Keychain.clear()
        if let id = Bundle.main.bundleIdentifier { UserDefaults.standard.removePersistentDomain(forName: id) }
        let fm = FileManager.default
        if let items = try? fm.contentsOfDirectory(at: Paths.support, includingPropertiesForKeys: nil) {
            for u in items where !(keepDict && u.lastPathComponent == "slovar.txt") { try? fm.removeItem(at: u) }
        }
        if !keepDict { try? fm.removeItem(at: Paths.support) }
        NSWorkspace.shared.recycle([Bundle.main.bundleURL]) { _, _ in
            DispatchQueue.main.async { Tip.s.show("\(SHORTNAME) удалена.", 2000); DispatchQueue.main.asyncAfter(deadline: .now() + 2) { NSApp.terminate(nil) } }
        }
    }

    // MARK: проверка на сервере сборки
    private var recvWin: NSWindow?
    /// Окно-приёмник для проверки печати: другой процесс печатает сюда, текст сохраняется в файл.
    private func receiver(_ out: URL) {
        NSApp.setActivationPolicy(.regular)
        let w = NSWindow(contentRect: NSRect(x: 200, y: 300, width: 520, height: 220), styleMask: [.titled], backing: .buffered, defer: false)
        w.title = "Проверка печати"
        let sv = NSScrollView(frame: w.contentView!.bounds); sv.autoresizingMask = [.width, .height]
        let tv = NSTextView(frame: sv.bounds); tv.isRichText = false; tv.font = .systemFont(ofSize: 15)
        tv.isAutomaticQuoteSubstitutionEnabled = false; tv.isAutomaticDashSubstitutionEnabled = false; tv.isAutomaticTextReplacementEnabled = false
        sv.documentView = tv; w.contentView?.addSubview(sv); recvWin = w
        w.makeKeyAndOrderFront(nil); w.makeFirstResponder(tv); NSApp.activate(ignoringOtherApps: true)
        Timer.scheduledTimer(withTimeInterval: 0.3, repeats: true) { _ in
            if !NSApp.isActive { NSApp.activate(ignoringOtherApps: true); w.makeKeyAndOrderFront(nil); w.makeFirstResponder(tv) }
            try? tv.string.write(to: out, atomically: true, encoding: .utf8)
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 60) { exit(0) }
    }
    private func watchTest() {
        var seen = false
        Timer.scheduledTimer(withTimeInterval: 0.5, repeats: true) { t in
            let r = Recognizer.s
            if r.running || r.want { seen = true }
            if seen && !r.running && !r.want && !r.busy && Typer.pending == 0 { t.invalidate(); logLine("done"); DispatchQueue.main.asyncAfter(deadline: .now() + (AppCtl.typeInTest ? 1.5 : 0.3)) { exit(0) } }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + 600) { logLine("timeout"); exit(2) }
    }
    private func snapshots(_ dir: URL) {
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        showSettings(0)
        var steps: [() -> Void] = []
        for t in 0..<4 { steps.append { self.model.tab = t }; steps.append { self.capture(self.settingsWin, dir.appendingPathComponent("settings-\(t).png")) } }
        steps.append { self.model.tab = 1; Cfg.s.q[0] = 3; self.model.tick += 1 }
        steps.append { self.capture(self.settingsWin, dir.appendingPathComponent("settings-1-gigaam.png")) }
        steps.append { Cfg.s.q[0] = 1; self.model.tick += 1 }
        steps.append { self.capture(self.settingsWin, dir.appendingPathComponent("settings-1-download.png")) }
        steps.append { Tip.s.show("Привет, это проверка диктовки.", 0) }
        steps.append { self.capture(Tip.s.window, dir.appendingPathComponent("tip.png")) }
        steps.append { self.lastShown = "привет это проверка"; self.lastApp = NSRunningApplication.current; self.openFix() }
        steps.append { self.capture(self.fixWin, dir.appendingPathComponent("fix.png")) }
        steps.append { exit(0) }
        func run(_ k: Int) { guard k < steps.count else { return }; steps[k](); DispatchQueue.main.asyncAfter(deadline: .now() + 1.2) { run(k + 1) } }
        DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { run(0) }
    }
    private func capture(_ w: NSWindow?, _ url: URL) {
        guard let w = w else { return }
        typealias F = @convention(c) (CGRect, UInt32, UInt32, UInt32) -> Unmanaged<CGImage>?
        if let sym = dlsym(dlopen(nil, RTLD_NOW), "CGWindowListCreateImage") {
            let f = unsafeBitCast(sym, to: F.self)
            if let img = f(.null, 1 << 3 /* includingWindow */, UInt32(w.windowNumber), 1 << 0 | 1 << 3 /* ignoreFraming|bestResolution */)?.takeRetainedValue() {
                let rep = NSBitmapImageRep(cgImage: img)
                try? rep.representation(using: .png, properties: [:])?.write(to: url); logLine("snapshot \(url.lastPathComponent) \(img.width)x\(img.height)"); return
            }
        }
        if let v = w.contentView, let rep = v.bitmapImageRepForCachingDisplay(in: v.bounds) {
            v.cacheDisplay(in: v.bounds, to: rep); try? rep.representation(using: .png, properties: [:])?.write(to: url); logLine("snapshot (cache) \(url.lastPathComponent)")
        }
    }
}

let app = NSApplication.shared
app.setActivationPolicy(.accessory)
app.delegate = AppCtl.shared
app.run()
