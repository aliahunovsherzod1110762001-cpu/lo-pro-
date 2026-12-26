// Печать текста в любую программу: события клавиатуры (нужно разрешение «Универсальный доступ»).
import AppKit
import ApplicationServices
import Core

enum Typer {
    private static let q = DispatchQueue(label: "typer", qos: .userInitiated)
    static var trusted: Bool { AXIsProcessTrusted() }
    private static let lk = NSLock()
    private static var _pending = 0
    static var pending: Int { lk.lock(); defer { lk.unlock() }; return _pending }
    static func askTrust() {
        let opt = [kAXTrustedCheckOptionPrompt.takeUnretainedValue() as String: true] as CFDictionary
        _ = AXIsProcessTrustedWithOptions(opt)
    }
    static func openAccessibility() {
        NSWorkspace.shared.open(URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Accessibility")!)
    }
    static func openMicPrivacy() {
        NSWorkspace.shared.open(URL(string: "x-apple.systempreferences:com.apple.preference.security?Privacy_Microphone")!)
    }
    private static var modsDown: Bool {
        let f = CGEventSource.flagsState(.combinedSessionState)
        return !f.intersection([.maskCommand, .maskAlternate, .maskControl, .maskShift]).isEmpty
    }
    /// Печатает коды из tx_process: обычные символы и служебные K_ENTER / K_DELWORD / K_BACK.
    static func type(_ codes: [Int32], done: (() -> Void)? = nil) {
        lk.lock(); _pending += 1; lk.unlock()
        q.async {
            let t0 = Date()
            while modsDown && Date().timeIntervalSince(t0) < 15 { usleep(20_000) }   // ждём, пока отпустишь ⌥/⌃/⌘: иначе буквы станут командами
            let src = CGEventSource(stateID: .privateState)
            var buf: [UniChar] = []
            func flush() { if !buf.isEmpty { text(buf, src); buf.removeAll() } }
            for c in codes {
                switch c {
                case Int32(K_ENTER): flush(); key(36, [], src)
                case Int32(K_DELWORD): flush(); key(51, .maskAlternate, src)
                case Int32(K_BACK): flush(); key(51, [], src)
                case 10: flush(); key(36, .maskShift, src)                // новая строка: ⇧Return, чтобы не отправить сообщение
                default:
                    if let u = Unicode.Scalar(UInt32(bitPattern: c)) { buf.append(contentsOf: Array(String(Character(u)).utf16)) }
                }
            }
            flush()
            usleep(30_000)
            lk.lock(); _pending -= 1; lk.unlock()
            if let d = done { DispatchQueue.main.async(execute: d) }
        }
    }
    private static func key(_ code: CGKeyCode, _ flags: CGEventFlags, _ src: CGEventSource?) {
        guard let d = CGEvent(keyboardEventSource: src, virtualKey: code, keyDown: true),
              let u = CGEvent(keyboardEventSource: src, virtualKey: code, keyDown: false) else { return }
        d.flags = flags; u.flags = flags
        d.post(tap: .cghidEventTap); u.post(tap: .cghidEventTap); usleep(4000)
    }
    private static func text(_ u: [UniChar], _ src: CGEventSource?) {
        var i = 0
        while i < u.count {
            var n = 1
            if UTF16.isLeadSurrogate(u[i]) && i + 1 < u.count { n = 2 }                 // эмодзи и редкие символы — парой
            let part = Array(u[i..<(i + n)])
            guard let d = CGEvent(keyboardEventSource: src, virtualKey: 0, keyDown: true),
                  let up = CGEvent(keyboardEventSource: src, virtualKey: 0, keyDown: false) else { return }
            d.flags = []; up.flags = []
            d.keyboardSetUnicodeString(stringLength: n, unicodeString: part)
            up.keyboardSetUnicodeString(stringLength: n, unicodeString: part)
            d.post(tap: .cghidEventTap); up.post(tap: .cghidEventTap)
            usleep(2500); i += n
        }
    }
    static func copy(_ s: String) { NSPasteboard.general.clearContents(); NSPasteboard.general.setString(s, forType: .string) }
}
