// Настройки, пути и общие данные.
import AppKit
import Carbon
import Combine
import Foundation
import Security

let APPNAME = "Lo Pro Аудиоклавиатура"
let SHORTNAME = "Аудиоклавиатура"
let VERSION = (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String) ?? "1.5"
let GITHUB = "https://github.com/aliahunovsherzod1110762001-cpu/lo-pro-"
let TELEGRAM = "https://t.me/loproprogram"
let STOPS = [3, 5, 10, 0]
let STOP_NAMES = ["через 3 секунды", "через 5 секунд", "через 10 секунд", "никогда"]
let UNLOADS = [5, 10, 30, 0]
let UNLOAD_NAMES = ["через 5 минут простоя", "через 10 минут простоя", "через 30 минут простоя", "никогда"]
let LANGS = ["Русский", "English", "O‘zbekcha", "Қазақша", "Беларуская", "Кыргызча", "Türkmençe", "Тоҷикӣ"]
let QDEF = [0, 0, 0, 0, 3, 3, 3, 3]   // у новых языков сразу «Лучшее»: у белорусского и туркменского быстрой модели нет

enum Paths {
    static let support: URL = {
        let u = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("LoPro Audioklaviatura", isDirectory: true)
        try? FileManager.default.createDirectory(at: u, withIntermediateDirectories: true)
        return u
    }()
    /// Папка для моделей по умолчанию; свою можно выбрать в настройках (Cfg.modelsDir).
    static var defaultModels: URL { support.appendingPathComponent("models", isDirectory: true) }
    static var models: URL {
        let own = UserDefaults.standard.string(forKey: "modelsDir") ?? ""
        let u = own.isEmpty ? defaultModels : URL(fileURLWithPath: own, isDirectory: true)
        try? FileManager.default.createDirectory(at: u, withIntermediateDirectories: true)
        return u
    }
    static var dict: URL { support.appendingPathComponent("slovar.txt") }
    static var log: URL { support.appendingPathComponent("test.log") }
    static var frameworks: URL { Bundle.main.bundleURL.appendingPathComponent("Contents/Frameworks", isDirectory: true) }
}

/// Клавиша слева от 1: на американских клавиатурах это `, на европейских и русских (ISO) — §.
func defaultHotCode() -> Int { Int(KBGetLayoutType(Int16(LMGetKbdType()))) == Int(kKeyboardISO) ? kVK_ISO_Section : kVK_ANSI_Grave }

final class Cfg: ObservableObject {
    static let s = Cfg()
    private let d = UserDefaults.standard
    private var bag: AnyCancellable?

    @Published var hotCode: Int
    @Published var hotMods: Int
    @Published var fixCode: Int
    @Published var fixMods: Int
    @Published var hold: Bool
    @Published var autostop: Int
    @Published var mic: String
    @Published var showTip: Bool
    @Published var beep: Bool
    @Published var lang: Int
    @Published var engine: Int
    @Published var q: [Int]
    @Published var capStart: Bool
    @Published var digits: Bool
    @Published var spaceBefore: Bool
    @Published var voiceCmds: Bool
    @Published var enginePunct: Bool
    @Published var unload: Int
    @Published var welcomed: Bool
    @Published var region: String
    @Published var srvUrl: String
    @Published var models: [String]

    private init() {
        let ud = UserDefaults.standard
        func i(_ k: String, _ v: Int) -> Int { ud.object(forKey: k) == nil ? v : ud.integer(forKey: k) }
        func b(_ k: String, _ v: Bool) -> Bool { ud.object(forKey: k) == nil ? v : ud.bool(forKey: k) }
        func s(_ k: String) -> String { ud.string(forKey: k) ?? "" }
        hotCode = i("hotCode", defaultHotCode()); hotMods = i("hotMods", optionKey)
        fixCode = i("fixCode", kVK_ANSI_Z); fixMods = i("fixMods", controlKey | optionKey)
        hold = b("hold", false); autostop = i("autostop", 1); mic = s("mic")
        showTip = b("showTip", true); beep = b("beep", true)
        lang = i("lang", 0); engine = i("engine", 0)
        q = (ud.array(forKey: "q") as? [Int]) ?? QDEF
        capStart = b("capStart", true); digits = b("digits", true); spaceBefore = b("spaceBefore", false)
        voiceCmds = b("voiceCmds", true); enginePunct = b("enginePunct", true)
        unload = i("unload", 1); welcomed = b("welcomed", false)
        region = s("region"); srvUrl = s("srvUrl")
        models = (ud.array(forKey: "models") as? [String]) ?? Array(repeating: "", count: Online.list.count)
        fixRanges()
        bag = objectWillChange.debounce(for: .milliseconds(250), scheduler: RunLoop.main).sink { [weak self] in self?.save() }
    }
    private func fixRanges() {
        if !(0..<LANGS.count).contains(lang) { lang = 0 }
        if !(0..<Online.list.count).contains(engine) { engine = 0 }
        while q.count < LANGS.count { q.append(QDEF[q.count]) }
        for k in 0..<LANGS.count where !(0...3).contains(q[k]) { q[k] = 0 }
        if !(0..<4).contains(autostop) { autostop = 1 }
        if !(0..<4).contains(unload) { unload = 1 }
        while models.count < Online.list.count { models.append("") }
    }
    func save() {
        d.set(hotCode, forKey: "hotCode"); d.set(hotMods, forKey: "hotMods"); d.set(fixCode, forKey: "fixCode"); d.set(fixMods, forKey: "fixMods")
        d.set(hold, forKey: "hold"); d.set(autostop, forKey: "autostop"); d.set(mic, forKey: "mic"); d.set(showTip, forKey: "showTip"); d.set(beep, forKey: "beep")
        d.set(lang, forKey: "lang"); d.set(engine, forKey: "engine"); d.set(q, forKey: "q")
        d.set(capStart, forKey: "capStart"); d.set(digits, forKey: "digits"); d.set(spaceBefore, forKey: "spaceBefore")
        d.set(voiceCmds, forKey: "voiceCmds"); d.set(enginePunct, forKey: "enginePunct"); d.set(unload, forKey: "unload")
        d.set(welcomed, forKey: "welcomed"); d.set(region, forKey: "region"); d.set(srvUrl, forKey: "srvUrl"); d.set(models, forKey: "models")
    }
    func reset() {
        let md = d.string(forKey: "modelsDir")   // папку для моделей не сбрасываем: там лежат скачанные модели
        if let id = Bundle.main.bundleIdentifier { d.removePersistentDomain(forName: id) }
        if let md = md { d.set(md, forKey: "modelsDir") }
        hotCode = defaultHotCode(); hotMods = optionKey; fixCode = kVK_ANSI_Z; fixMods = controlKey | optionKey
        hold = false; autostop = 1; mic = ""; showTip = true; beep = true; lang = 0; engine = 0; q = QDEF
        capStart = true; digits = true; spaceBefore = false; voiceCmds = true; enginePunct = true; unload = 1; welcomed = true
        region = ""; srvUrl = ""; models = Array(repeating: "", count: Online.list.count)
        save()
    }
}

/// Названия клавиш для показа: ⌥ §, ⌃⌥ Z и т. п.
enum KeyName {
    static let special: [Int: String] = [
        kVK_Space: "Пробел", kVK_Return: "Return", kVK_Tab: "Tab", kVK_Escape: "Esc", kVK_Delete: "Delete",
        kVK_F1: "F1", kVK_F2: "F2", kVK_F3: "F3", kVK_F4: "F4", kVK_F5: "F5", kVK_F6: "F6", kVK_F7: "F7", kVK_F8: "F8",
        kVK_F9: "F9", kVK_F10: "F10", kVK_F11: "F11", kVK_F12: "F12", kVK_F13: "F13", kVK_F14: "F14", kVK_F15: "F15",
        kVK_LeftArrow: "←", kVK_RightArrow: "→", kVK_UpArrow: "↑", kVK_DownArrow: "↓", kVK_Home: "Home", kVK_End: "End",
    ]
    static func isFKey(_ c: Int) -> Bool { [kVK_F1, kVK_F2, kVK_F3, kVK_F4, kVK_F5, kVK_F6, kVK_F7, kVK_F8, kVK_F9, kVK_F10, kVK_F11, kVK_F12, kVK_F13, kVK_F14, kVK_F15].contains(c) }
    static func name(_ code: Int) -> String {
        if let s = special[code] { return s }
        guard let src = TISCopyCurrentKeyboardLayoutInputSource()?.takeRetainedValue(),
              let ptr = TISGetInputSourceProperty(src, kTISPropertyUnicodeKeyLayoutData) else { return "#\(code)" }
        let data = Unmanaged<CFData>.fromOpaque(ptr).takeUnretainedValue() as Data
        var dead: UInt32 = 0; var chars = [UniChar](repeating: 0, count: 4); var len = 0
        let st = data.withUnsafeBytes { raw -> OSStatus in
            guard let base = raw.baseAddress else { return -1 }
            return UCKeyTranslate(base.assumingMemoryBound(to: UCKeyboardLayout.self), UInt16(code), UInt16(kUCKeyActionDisplay), 0,
                                  UInt32(LMGetKbdType()), OptionBits(kUCKeyTranslateNoDeadKeysMask), &dead, 4, &len, &chars)
        }
        if st != noErr || len == 0 { return "#\(code)" }
        return String(utf16CodeUnits: chars, count: len).uppercased()
    }
    static func mods(_ m: Int) -> String {
        var s = ""
        if m & controlKey != 0 { s += "⌃" }
        if m & optionKey != 0 { s += "⌥" }
        if m & shiftKey != 0 { s += "⇧" }
        if m & cmdKey != 0 { s += "⌘" }
        return s
    }
    static func label(_ code: Int, _ m: Int) -> String { mods(m) + " " + name(code) }
}

/// Ключи онлайн-сервисов храним в Связке ключей macOS.
enum Keychain {
    static let service = "LoPro Audioklaviatura"
    static func get(_ acc: String) -> String {
        let q: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service, kSecAttrAccount as String: acc,
                                kSecReturnData as String: true, kSecMatchLimit as String: kSecMatchLimitOne]
        var out: AnyObject?
        guard SecItemCopyMatching(q as CFDictionary, &out) == errSecSuccess, let d = out as? Data else { return "" }
        return String(data: d, encoding: .utf8) ?? ""
    }
    static func set(_ acc: String, _ v: String) {
        let base: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service, kSecAttrAccount as String: acc]
        SecItemDelete(base as CFDictionary)
        if v.isEmpty { return }
        var add = base; add[kSecValueData as String] = Data(v.utf8)
        SecItemAdd(add as CFDictionary, nil)
    }
    static func clear() { SecItemDelete([kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: service] as CFDictionary) }
}

/// Запуск вместе с macOS: агент в ~/Library/LaunchAgents (работает и без подписи разработчика).
enum Login {
    static var plist: URL { FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/LaunchAgents/com.lopro.audioklaviatura.plist") }
    static var enabled: Bool { FileManager.default.fileExists(atPath: plist.path) }
    static func set(_ on: Bool) {
        if !on { try? FileManager.default.removeItem(at: plist); return }
        guard let exe = Bundle.main.executableURL?.path else { return }
        let dict: [String: Any] = ["Label": "com.lopro.audioklaviatura", "ProgramArguments": [exe, "--tray"], "RunAtLoad": true, "ProcessType": "Interactive"]
        try? FileManager.default.createDirectory(at: plist.deletingLastPathComponent(), withIntermediateDirectories: true)
        if let data = try? PropertyListSerialization.data(fromPropertyList: dict, format: .xml, options: 0) { try? data.write(to: plist) }
    }
    /// Если программу перенесли в другую папку, обновить путь в агенте.
    static func refresh() { if enabled { set(true) } }
}

func logLine(_ s: String) {
    guard AppCtl.testMode else { return }
    let line = s + "\n"; print(s); fflush(stdout)
    if let h = try? FileHandle(forWritingTo: Paths.log) { h.seekToEndOfFile(); h.write(Data(line.utf8)); try? h.close() }
    else { try? Data(line.utf8).write(to: Paths.log) }
}
