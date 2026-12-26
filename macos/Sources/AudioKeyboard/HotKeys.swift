// Глобальные горячие клавиши (Carbon): работают в любой программе и не требуют особых разрешений.
import Carbon
import Foundation

final class HotKeys {
    static let s = HotKeys()
    static let toggleID: UInt32 = 1, fixID: UInt32 = 2
    private var refs: [UInt32: EventHotKeyRef] = [:]
    var handler: ((UInt32, Bool) -> Void)?
    private var installed = false

    func install() {
        guard !installed else { return }
        installed = true
        var types = [EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed)),
                     EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyReleased))]
        InstallEventHandler(GetApplicationEventTarget(), { _, ev, _ -> OSStatus in
            var id = EventHotKeyID()
            GetEventParameter(ev, EventParamName(kEventParamDirectObject), EventParamType(typeEventHotKeyID), nil,
                              MemoryLayout<EventHotKeyID>.size, nil, &id)
            let pressed = GetEventKind(ev) == UInt32(kEventHotKeyPressed)
            DispatchQueue.main.async { HotKeys.s.handler?(id.id, pressed) }
            return noErr
        }, 2, &types, nil, nil)
    }
    @discardableResult func register(_ id: UInt32, code: Int, mods: Int) -> Bool {
        unregister(id)
        var ref: EventHotKeyRef?
        let st = RegisterEventHotKey(UInt32(code), UInt32(mods), EventHotKeyID(signature: OSType(0x4C50_414B), id: id),
                                     GetApplicationEventTarget(), 0, &ref)
        if st == noErr, let r = ref { refs[id] = r; return true }
        return false
    }
    func unregister(_ id: UInt32) { if let r = refs.removeValue(forKey: id) { UnregisterEventHotKey(r) } }
    func unregisterAll() { for id in Array(refs.keys) { unregister(id) } }

    /// Зарегистрировать обе клавиши из настроек. Возвращает текст ошибки, если сочетание занято.
    @discardableResult func apply() -> String? {
        let c = Cfg.s
        var bad: [String] = []
        if !register(HotKeys.toggleID, code: c.hotCode, mods: c.hotMods) { bad.append(KeyName.label(c.hotCode, c.hotMods)) }
        if !register(HotKeys.fixID, code: c.fixCode, mods: c.fixMods) { bad.append(KeyName.label(c.fixCode, c.fixMods)) }
        return bad.isEmpty ? nil : "Сочетание \(bad.joined(separator: " и ")) уже занято другой программой. Выбери другое в настройках."
    }
}
