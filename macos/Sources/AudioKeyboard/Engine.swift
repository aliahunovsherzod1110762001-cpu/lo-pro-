// Распознавание: Vosk слушает и находит концы фраз, а GigaAM / Parakeet / онлайн-сервис пишут фразы набело.
import AppKit
import Core
import Foundation

enum RecState { case idle, load, listen, error }

/// Мост к разбору текста на C (общий с Windows-версией).
enum TX {
    static func w(_ s: String) -> [wchar_t] { var a = s.unicodeScalars.map { wchar_t(bitPattern: $0.value) }; a.append(0); return a }
    static func s(_ p: UnsafePointer<wchar_t>, _ n: Int) -> String {
        var r = String.UnicodeScalarView()
        for i in 0..<n { if let u = Unicode.Scalar(UInt32(bitPattern: p[i])) { r.append(u) } }
        return String(r)
    }
    static func s(_ a: [wchar_t]) -> String { a.withUnsafeBufferPointer { b in s(b.baseAddress!, a.firstIndex(of: 0) ?? a.count) } }
    static let head = """
    # Личный словарь Аудиоклавиатуры.
    # Каждая строка: что программа слышит = что написать.
    # Например:  лол про = Lo Pro
    # Новые строки сюда добавляются сами, когда ты исправляешь текст (⌃⌥Z).
    # Пустая правая часть: слово будет пропускаться.


    """
    static func loadDict() {
        if !FileManager.default.fileExists(atPath: Paths.dict.path) { try? head.write(to: Paths.dict, atomically: true, encoding: .utf8) }
        let t = (try? String(contentsOf: Paths.dict, encoding: .utf8)) ?? ""
        var a = w(t); tx_rules_load(&a)
    }
    static func saveDict() {
        var b = [wchar_t](repeating: 0, count: 1 << 18)
        let n = Int(tx_rules_save(&b, Int32(b.count)))
        let t = b.withUnsafeBufferPointer { s($0.baseAddress!, n) }
        try? t.write(to: Paths.dict, atomically: true, encoding: .utf8)
    }
    static var rulesCount: Int { Int(tx_rules_count()) }
    static func learn(_ typed: String, _ fixed: String) -> String {
        var a = w(typed), b = w(fixed); var info = [wchar_t](repeating: 0, count: 1200)
        let k = tx_learn(&a, &b, &info, 1200)
        return k > 0 ? s(info) : ""
    }
}

/// Задание для второго этапа: фраза целиком → GigaAM / онлайн-сервис.
private struct Job { let pcm: Data, fallback: String?, engine: Int, model: Int, params: Online.Params }

/// Снимок настроек на время одной диктовки.
struct Snap {
    let lang: Int, engine: Int, q: [Int], autostop: Int, hold: Bool, mic: String
    let key: String, region: String, url: String, model: String
    static func now() -> Snap {
        let c = Cfg.s
        return Snap(lang: c.lang, engine: c.engine, q: c.q, autostop: c.autostop, hold: c.hold, mic: c.mic,
                    key: c.engine > 0 ? Keychain.get("key\(c.engine)") : "", region: c.region, url: c.srvUrl,
                    model: c.engine > 0 && c.engine < c.models.count ? c.models[c.engine] : "")
    }
}

final class Recognizer {
    static let s = Recognizer()
    private let engineQ = DispatchQueue(label: "engine", qos: .userInitiated)
    private let workQ = DispatchQueue(label: "work", qos: .utility)
    private let lockP = NSLock()
    private var _want = false
    var want: Bool { get { lockP.lock(); defer { lockP.unlock() }; return _want } set { lockP.lock(); _want = newValue; lockP.unlock() } }
    private(set) var running = false
    private var pending = 0
    private var vModel: UnsafeMutableRawPointer?, vIdx = -1, vUse = Date()
    private var so: UnsafeMutableRawPointer?, soIdx = -1, soUse = Date()
    private var errShown = false
    var wavTest: URL?

    var onState: (RecState) -> Void = { _ in }
    var onPartial: (String) -> Void = { _ in }
    var onFinal: (String, Bool) -> Void = { _, _ in }
    var onError: (String) -> Void = { _ in }

    lazy var voskOK: Bool = vk_load(Paths.frameworks.appendingPathComponent("libvosk.dylib").path) != 0
    lazy var sherpaOK: Bool = so_load(Paths.frameworks.appendingPathComponent("libsherpa-onnx-c-api.dylib").path) != 0

    private func main(_ f: @escaping () -> Void) { DispatchQueue.main.async(execute: f) }
    private func post(_ st: RecState) { main { self.onState(st) } }
    private func err(_ s: String) { main { self.onError(s) } }

    func start(_ snap: Snap) {
        guard !want else { return }
        want = true; errShown = false
        engineQ.async { self.running = true; self.session(snap); self.running = false }
    }
    func stop() { want = false }
    var busy: Bool { lockP.lock(); defer { lockP.unlock() }; return pending > 0 }

    private func session(_ c: Snap) {
        if voskOK { vk_set_log(-1) }
        var online = c.engine > 0, jobEngine = c.engine, jobModel = -1
        let fast = modelFind(c.lang, 0) ?? -1   // у белорусского и туркменского быстрой модели нет
        var want = curModel(lang: c.lang, q: c.q)
        if !modelOK(want) { want = (want == M_GIGA3 && modelOK(M_GIGA2)) ? M_GIGA2 : (want == M_GIGA4 && modelOK(M_GIGA3P)) ? M_GIGA3P : (want == M_ML2UZ && modelOK(M_UZ600)) ? M_UZ600 : fast }   // выбранная ещё не скачана
        if want < 0 || !modelOK(want) {   // нет ни выбранной, ни быстрой модели
            if !online { err("Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать». Или выбери онлайн-сервис."); self.want = false; post(.idle); return }
            want = 0
        }
        if online { want = modelOK(fast) ? fast : 0 }                                       // онлайн: Vosk только слушает паузы
        else if MODELS[want].kind != .vosk {
            if sherpaOK { online = true; jobEngine = -1; jobModel = want }
            else { logLine("sherpa не загрузилась") }
            want = modelOK(fast) ? fast : 0
        }
        if !modelOK(want) {
            if !online { err("Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать». Или выбери онлайн-сервис."); self.want = false; post(.idle); return }
            want = 0
        }
        guard voskOK else { err("Не загрузилась библиотека распознавания. Переустанови Аудиоклавиатуру."); self.want = false; post(.idle); return }
        let sameLang = MODELS[want].lang == c.lang
        if !online && !sameLang { err("Для этого языка нужно скачать модель: Настройки → Распознавание → «Скачать»."); self.want = false; post(.idle); return }
        let PHMAX = 16000 * 58
        let limit = c.engine == 4 ? 16000 * 29 : c.engine == 3 ? 16000 * 55 : PHMAX

        // звук
        let mic = Mic()
        var wav: FileHandle?
        if let w = wavTest { wav = try? FileHandle(forReadingFrom: w); wav?.seek(toFileOffset: 44) }
        else if let e = mic.start(uid: c.mic) { err(e); self.want = false; post(.idle); return }

        // модель Vosk
        if vModel == nil || vIdx != want {
            post(.load)
            if let m = vModel { vk_model_free(m); vModel = nil }
            let t0 = Date()
            vModel = vk_model_new(modelDir(want).path); vIdx = vModel != nil ? want : -1
            logLine("model \(want) \(vModel != nil) in \(Int(Date().timeIntervalSince(t0) * 1000)) ms")
            if vModel == nil { err("Не получилось загрузить модель речи. Переустанови Аудиоклавиатуру.") }
        }
        let rec = vModel.flatMap { vk_rec_new($0, 16000) }
        if rec != nil { post(.listen) } else { self.want = false }

        let params = Online.Params(key: c.key, region: c.region, url: c.url, model: c.model, lang: c.lang)
        var ph = Data(); ph.reserveCapacity(PHMAX * 2)
        let start = Date(); var lastSpeech = start; var lastP = ""
        func phrase(_ t: String?) {
            if online {
                if let t = t, !t.isEmpty, ph.count > 9600 { addJob(Job(pcm: ph, fallback: sameLang ? t : nil, engine: jobEngine, model: jobModel, params: params)) }
                ph = Data()
            } else if let t = t { main { self.onFinal(t, false) } }
        }
        func feed(_ d: Data) {
            guard let r = rec else { return }
            if online && ph.count + d.count <= PHMAX * 2 { ph.append(d) }
            let accepted = d.withUnsafeBytes { vk_accept(r, $0.baseAddress!.assumingMemoryBound(to: CChar.self), Int32(d.count)) }
            if accepted != 0 {
                let t = Recognizer.field(vk_result(r), "text"); if !t.isEmpty { lastSpeech = Date() }
                phrase(t); lastP = ""
            } else {
                let p = String(cString: vk_partial(r))
                if p != lastP {
                    lastP = p; let t = Recognizer.field(p, "partial"); if !t.isEmpty { lastSpeech = Date() }
                    main { self.onPartial(sameLang ? t : (t.isEmpty ? "" : "Слушаю…")) }
                }
                if online && ph.count >= limit * 2 { phrase(Recognizer.field(vk_final(r), "text")); lastP = "" }   // длинная фраза: отправляем кусок
            }
        }
        while self.want {
            if let w = wav {
                let d = w.readData(ofLength: 3200); usleep(100_000)
                if d.isEmpty { if Date().timeIntervalSince(lastSpeech) > 1.5 { self.want = false; break }; continue }
                feed(d)
            } else if let d = mic.read(timeout: 0.2) { feed(d) }
            let stopAfter = STOPS[c.autostop]
            if stopAfter > 0 && !c.hold && Date().timeIntervalSince(lastSpeech) > Double(stopAfter) + (lastSpeech == start ? 4 : 0) { self.want = false }
        }
        if wav == nil { for d in mic.stop() { feed(d) } }
        try? wav?.close()
        if let r = rec { phrase(Recognizer.field(vk_final(r), "text")); vk_rec_free(r) }
        vUse = Date()
        post(.idle)
    }

    static func field(_ p: UnsafePointer<CChar>?, _ key: String) -> String { p.map { field(String(cString: $0), key) } ?? "" }
    static func field(_ js: String, _ key: String) -> String {
        guard let d = js.data(using: .utf8), let o = try? JSONSerialization.jsonObject(with: d) as? [String: Any] else { return "" }
        return (o[key] as? String) ?? ""
    }

    private func addJob(_ j: Job) {
        lockP.lock(); pending += 1; lockP.unlock()
        workQ.async { self.run(j) }
    }
    private func run(_ j: Job) {
        var text: String?, e = ""
        if j.engine < 0 {
            if so != nil && soIdx != j.model { so_close(so); so = nil }
            if so == nil {
                let nc = ProcessInfo.processInfo.activeProcessorCount
                let th = max(1, min(4, nc <= 4 ? nc / 2 : nc - 2))
                let t0 = Date()
                so = so_open(modelDir(j.model).path, Int32(th), MODELS[j.model].kind == .tdt ? 1 : 0); soIdx = j.model
                logLine("local open \(j.model) \(so != nil) \(Int(Date().timeIntervalSince(t0) * 1000)) ms")
            }
            if let r = so {
                let t0 = Date()
                let out: UnsafeMutablePointer<CChar>? = j.pcm.withUnsafeBytes { so_run(r, $0.baseAddress!.assumingMemoryBound(to: Int16.self), Int32(j.pcm.count / 2)) }
                if let o = out { text = String(cString: o); so_free(o) }
                logLine("giga \(j.pcm.count / 2) samples in \(Int(Date().timeIntervalSince(t0) * 1000)) ms")
                soUse = Date()
            } else { e = "Модель не запустилась" }
            if let t = text { let rich = MODELS[j.model].rich; main { self.onFinal(t, rich) } }
            else { if !errShown { errShown = true; err(e.isEmpty ? "Модель не запустилась" : e) }; if let f = j.fallback { main { self.onFinal(f, false) } } }
        } else {
            let r = Online.recognize(engine: j.engine, pcm: j.pcm, p: j.params)
            if let t = r.text { main { self.onFinal(t, true) } }
            else {
                if !errShown { errShown = true; err("\(Online.list[j.engine].name): \(r.err). Пишу офлайн.") }
                if let f = j.fallback { main { self.onFinal(f, false) } }   // нет связи: пишем то, что услышали на Mac
            }
        }
        lockP.lock(); pending -= 1; let left = pending; lockP.unlock()
        if left == 0 { post(.idle) }
    }

    /// Выгрузить модели, если долго не нужны.
    /// Выгрузить модели из памяти сейчас: их папку переносят.
    func dropModels() {
        engineQ.sync { if !self.want, let m = self.vModel { vk_model_free(m); self.vModel = nil; self.vIdx = -1 } }
        workQ.sync { if let r = self.so { so_close(r); self.so = nil; self.soIdx = -1 } }
    }
    func unloadIdle() {
        let mins = UNLOADS[Cfg.s.unload]; guard mins > 0 else { return }
        let lim = Double(mins * 60)
        engineQ.async { if !self.want, let m = self.vModel, Date().timeIntervalSince(self.vUse) > lim { vk_model_free(m); self.vModel = nil; self.vIdx = -1 } }
        workQ.async { if let r = self.so, Date().timeIntervalSince(self.soUse) > lim { so_close(r); self.so = nil; self.soIdx = -1 } }
    }
}
