// Микрофон: AVAudioEngine → 16 кГц, моно, 16 бит (как ждут модели).
import AVFoundation
import CoreAudio
import Foundation

final class Mic {
    private var engine: AVAudioEngine?
    private let lock = NSLock()
    private var chunks: [Data] = []
    private var sem = DispatchSemaphore(value: 0)

    /// nil — всё хорошо, иначе текст ошибки.
    func start(uid: String) -> String? {
        lock.lock(); chunks.removeAll(); lock.unlock(); sem = DispatchSemaphore(value: 0)
        let e = AVAudioEngine(); engine = e
        let input = e.inputNode
        if !uid.isEmpty, let dev = Mic.deviceID(uid), let au = input.audioUnit {
            var d = dev
            AudioUnitSetProperty(au, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &d, UInt32(MemoryLayout<AudioDeviceID>.size))
        }
        let inFmt = input.outputFormat(forBus: 0)
        guard inFmt.sampleRate > 0, inFmt.channelCount > 0 else { engine = nil; return "Микрофон не найден. Проверь, что он подключён." }
        guard let outFmt = AVAudioFormat(commonFormat: .pcmFormatInt16, sampleRate: 16000, channels: 1, interleaved: true),
              let conv = AVAudioConverter(from: inFmt, to: outFmt) else { engine = nil; return "Не получилось настроить микрофон." }
        let sem = self.sem
        input.installTap(onBus: 0, bufferSize: 2048, format: inFmt) { [weak self] buf, _ in
            guard let self = self else { return }
            let cap = AVAudioFrameCount(Double(buf.frameLength) * 16000 / inFmt.sampleRate) + 64
            guard let out = AVAudioPCMBuffer(pcmFormat: outFmt, frameCapacity: cap) else { return }
            var fed = false
            var err: NSError?
            conv.convert(to: out, error: &err) { _, st in
                if fed { st.pointee = .noDataNow; return nil }
                fed = true; st.pointee = .haveData; return buf
            }
            guard out.frameLength > 0, let p = out.int16ChannelData else { return }
            let d = Data(bytes: p[0], count: Int(out.frameLength) * 2)
            self.lock.lock(); self.chunks.append(d); self.lock.unlock(); sem.signal()
        }
        e.prepare()
        do { try e.start() } catch {
            input.removeTap(onBus: 0); engine = nil
            return "Микрофон не запустился. Разреши доступ: Системные настройки → Конфиденциальность и безопасность → Микрофон."
        }
        return nil
    }
    func read(timeout: Double) -> Data? {
        if sem.wait(timeout: .now() + timeout) == .timedOut { return nil }
        lock.lock(); defer { lock.unlock() }
        return chunks.isEmpty ? nil : chunks.removeFirst()
    }
    /// Остановить и отдать то, что ещё не прочитано.
    func stop() -> [Data] {
        if let e = engine { e.inputNode.removeTap(onBus: 0); e.stop() }
        engine = nil
        lock.lock(); let r = chunks; chunks.removeAll(); lock.unlock()
        return r
    }

    // MARK: список микрофонов
    struct Device: Hashable { let uid: String, name: String }
    static func devices() -> [Device] {
        var addr = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain)
        var size: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject), &addr, 0, nil, &size) == noErr, size > 0 else { return [] }
        var ids = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
        guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &addr, 0, nil, &size, &ids) == noErr else { return [] }
        return ids.compactMap { id in
            var a = AudioObjectPropertyAddress(mSelector: kAudioDevicePropertyStreamConfiguration, mScope: kAudioDevicePropertyScopeInput, mElement: kAudioObjectPropertyElementMain)
            var sz: UInt32 = 0
            guard AudioObjectGetPropertyDataSize(id, &a, 0, nil, &sz) == noErr, sz > 0 else { return nil }
            let raw = UnsafeMutableRawPointer.allocate(byteCount: Int(sz), alignment: 16)
            defer { raw.deallocate() }
            guard AudioObjectGetPropertyData(id, &a, 0, nil, &sz, raw) == noErr else { return nil }
            let list = UnsafeMutableAudioBufferListPointer(raw.assumingMemoryBound(to: AudioBufferList.self))
            var channels = 0
            for b in list { channels += Int(b.mNumberChannels) }
            if channels == 0 { return nil }
            let uid = str(id, kAudioDevicePropertyDeviceUID), name = str(id, kAudioObjectPropertyName)
            return uid.isEmpty ? nil : Device(uid: uid, name: name.isEmpty ? uid : name)
        }
    }
    static func deviceID(_ uid: String) -> AudioDeviceID? {
        var addr = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDevices, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain)
        var size: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject), &addr, 0, nil, &size) == noErr else { return nil }
        var ids = [AudioDeviceID](repeating: 0, count: Int(size) / MemoryLayout<AudioDeviceID>.size)
        guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &addr, 0, nil, &size, &ids) == noErr else { return nil }
        return ids.first { str($0, kAudioDevicePropertyDeviceUID) == uid }
    }
    private static func str(_ id: AudioObjectID, _ sel: AudioObjectPropertySelector) -> String {
        var a = AudioObjectPropertyAddress(mSelector: sel, mScope: kAudioObjectPropertyScopeGlobal, mElement: kAudioObjectPropertyElementMain)
        var v: Unmanaged<CFString>?
        var sz = UInt32(MemoryLayout<Unmanaged<CFString>?>.size)
        guard AudioObjectGetPropertyData(id, &a, 0, nil, &sz, &v) == noErr, let s = v?.takeRetainedValue() else { return "" }
        return s as String
    }
}
