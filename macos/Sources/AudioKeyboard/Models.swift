// Модели распознавания без интернета и их загрузка.
import AppKit
import Foundation

enum ModelKind { case vosk, ctc, tdt }

struct ModelInfo {
    let lang: Int, tier: Int, kind: ModelKind, dir: String, url: String, size: String, name: String
    var rich = false
    var files: [String] = []          // скачивать по одному файлу, без архива
    var page: String? = nil
    var about = ""
}

private let AC = "https://alphacephei.com/vosk/models/"
private let SO = "https://github.com/k2-fsa/sherpa-onnx/releases/download/asr-models/"

// GigaAM Multilingual v2 (Сбер, MIT, 21 язык): одна модель на узбекский и казахский
private let ML2DIR = "sherpa-onnx-gigaam-multilingual-v2-e2e"
private let ML2URL = "https://huggingface.co/Gramjr/GigaAM-Multilingual-v2-sherpa-onnx/resolve/6e65549410d0638bb58e03bdb19a282a0f5de644/"
private let ML2FILES = ["encoder.int8.onnx", "decoder.onnx", "joiner.onnx", "tokens.txt"]
private let ML2PAGE = "https://huggingface.co/Gramjr/GigaAM-Multilingual-v2-sherpa-onnx/tree/main"

let MODELS: [ModelInfo] = [
    ModelInfo(lang: 0, tier: 0, kind: .vosk, dir: "vosk-model-small-ru-0.22", url: AC + "vosk-model-small-ru-0.22.zip", size: "45 МБ", name: "Быстрое (встроено)",
              about: "Быстрая модель встроена: работает без интернета и почти не нагружает Mac."),
    ModelInfo(lang: 0, tier: 1, kind: .vosk, dir: "vosk-model-ru-0.42", url: AC + "vosk-model-ru-0.42.zip", size: "1,8 ГБ", name: "Точное: Vosk (1,8 ГБ)",
              about: "Точная модель Vosk: пишет лучше быстрой, но занимает 3–4 ГБ памяти, пока ты диктуешь. Лучше выбери GigaAM v3."),
    ModelInfo(lang: 1, tier: 0, kind: .vosk, dir: "vosk-model-small-en-us-0.15", url: AC + "vosk-model-small-en-us-0.15.zip", size: "40 МБ", name: "Быстрое: Vosk (40 МБ)",
              about: "Быстрая модель для английского. Без интернета."),
    ModelInfo(lang: 2, tier: 0, kind: .vosk, dir: "vosk-model-small-uz-0.22", url: AC + "vosk-model-small-uz-0.22.zip", size: "49 МБ", name: "Быстрое: Vosk (49 МБ)",
              about: "Быстрая модель для узбекского, без интернета. Пишет слабо: лучше скачай GigaAM."),
    ModelInfo(lang: 0, tier: 9, kind: .ctc, dir: "sherpa-onnx-nemo-ctc-giga-am-v2-russian-2025-04-19", url: SO + "sherpa-onnx-nemo-ctc-giga-am-v2-russian-2025-04-19.tar.bz2",
              size: "170 МБ", name: "Очень хорошее: GigaAM v2 (170 МБ)",
              about: "GigaAM v2 от Сбера: очень хорошо распознаёт русский без интернета. Знаки ставь голосом. Ещё лучше — GigaAM v4."),
    ModelInfo(lang: 1, tier: 1, kind: .vosk, dir: "vosk-model-en-us-0.22-lgraph", url: AC + "vosk-model-en-us-0.22-lgraph.zip", size: "128 МБ", name: "Точное: Vosk (128 МБ)",
              about: "Точная модель Vosk для английского. Без интернета."),
    ModelInfo(lang: 1, tier: 2, kind: .ctc, dir: "sherpa-onnx-nemo-parakeet_tdt_ctc_110m-en-36000-int8", url: SO + "sherpa-onnx-nemo-parakeet_tdt_ctc_110m-en-36000-int8.tar.bz2",
              size: "105 МБ", name: "Очень хорошее: Parakeet (105 МБ)", rich: true,
              about: "Parakeet от NVIDIA: лучшее распознавание английского без интернета, сам ставит знаки и заглавные."),
    ModelInfo(lang: 3, tier: 0, kind: .vosk, dir: "vosk-model-small-kz-0.15", url: AC + "vosk-model-small-kz-0.15.zip", size: "42 МБ", name: "Быстрое: Vosk (42 МБ)",
              about: "Быстрая модель для казахского. Без интернета."),
    ModelInfo(lang: 2, tier: 2, kind: .ctc, dir: "sherpa-onnx-gigaam-uzbek-600m",
              url: "https://huggingface.co/Alex13/sherpa-onnx-gigaam-uzbek-600m/resolve/b53434a0b06418831dbc1cec73d6b851054f593d/",
              size: "590 МБ", name: "Очень хорошее: GigaAM Uzbek (590 МБ)", rich: true, files: ["model.int8.onnx", "tokens.txt"],
              page: "https://huggingface.co/Alex13/sherpa-onnx-gigaam-uzbek-600m/tree/main",
              about: "GigaAM Uzbek: дообучена на 1600 часах узбекской речи, в том числе разговорной; сама ставит знаки. Попробуй и её, и Multilingual v2: какая лучше понимает твою речь. Только для личного и некоммерческого использования (лицензия автора модели)."),
    ModelInfo(lang: 3, tier: 1, kind: .vosk, dir: "vosk-model-kz-0.15", url: AC + "vosk-model-kz-0.15.zip", size: "378 МБ", name: "Точное: Vosk (378 МБ)",
              about: "Точная модель Vosk для казахского. Без интернета, около 1 ГБ памяти во время диктовки."),
    ModelInfo(lang: 0, tier: 8, kind: .ctc, dir: "sherpa-onnx-nemo-ctc-punct-giga-am-v3-russian-2025-12-16",
              url: SO + "sherpa-onnx-nemo-ctc-punct-giga-am-v3-russian-2025-12-16.tar.bz2", size: "163 МБ",
              name: "GigaAM v3, знаки ставит сама (163 МБ)", rich: true,
              about: "GigaAM v3 со знаками: работает, пока не скачана GigaAM v4. Скачай v4 — она точнее и быстрее."),
    ModelInfo(lang: 0, tier: 2, kind: .ctc, dir: "sherpa-onnx-nemo-ctc-giga-am-v3-russian-2025-12-16",
              url: SO + "sherpa-onnx-nemo-ctc-giga-am-v3-russian-2025-12-16.tar.bz2", size: "163 МБ",
              name: "Очень хорошее: GigaAM v3, знаки голосом (163 МБ)",
              about: "GigaAM v3 от Сбера: отлично распознаёт русский без интернета. Знаки ставь голосом: «запятая», «точка», «новая строка»."),
    ModelInfo(lang: 0, tier: 3, kind: .tdt, dir: "sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28",
              url: SO + "sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28.tar.bz2", size: "167 МБ",
              name: "Лучшее: GigaAM v4, знаки ставит сама (167 МБ)", rich: true,
              about: "GigaAM v4 от Сбера (ноябрь 2026): лучшее распознавание русского без интернета, точнее и быстрее v3. Сама ставит запятые, точки, заглавные и пишет числа цифрами. Знаки голосом («запятая», «новая строка») тоже работают. Понимает и английский."),
    ModelInfo(lang: 1, tier: 3, kind: .tdt, dir: "sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28",
              url: SO + "sherpa-onnx-nemo-transducer-punct-giga-am-v4-ru-en-2026-11-28.tar.bz2", size: "167 МБ",
              name: "Лучшее: GigaAM v4 (167 МБ) — советую", rich: true,
              about: "GigaAM v4 от Сбера (ноябрь 2026): лучшее распознавание английского без интернета, сама ставит знаки и заглавные. Та же модель понимает и русский."),
    ModelInfo(lang: 2, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ)", rich: true,
              files: ML2FILES, page: ML2PAGE,
              about: "GigaAM Multilingual v2 от Сбера (ноябрь 2026, свободная лицензия MIT): самая точная открытая модель для узбекского по замерам авторов. Сама ставит знаки, заглавные и цифры. Если твою разговорную речь лучше понимает GigaAM Uzbek, выбери её."),
    ModelInfo(lang: 3, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", rich: true,
              files: ML2FILES, page: ML2PAGE,
              about: "GigaAM Multilingual v2 от Сбера (ноябрь 2026, свободная лицензия MIT): самая точная открытая модель для казахского. Сама ставит знаки, заглавные и цифры."),
    ModelInfo(lang: 5, tier: 0, kind: .vosk, dir: "vosk-model-small-ky-0.42", url: AC + "vosk-model-small-ky-0.42.zip", size: "49 МБ", name: "Быстрое: Vosk (49 МБ)",
              about: "Быстрая модель для кыргызского, без интернета. Пишет заметно хуже, чем GigaAM Multilingual v2."),
    ModelInfo(lang: 5, tier: 1, kind: .vosk, dir: "vosk-model-ky-0.42", url: AC + "vosk-model-ky-0.42.zip", size: "1,1 ГБ", name: "Точное: Vosk (1,1 ГБ)",
              about: "Точная модель Vosk для кыргызского. Без интернета, занимает несколько гигабайт памяти во время диктовки."),
    ModelInfo(lang: 7, tier: 0, kind: .vosk, dir: "vosk-model-small-tg-0.22", url: AC + "vosk-model-small-tg-0.22.zip", size: "50 МБ", name: "Быстрое: Vosk (50 МБ)",
              about: "Быстрая модель для таджикского, без интернета. Пишет заметно хуже, чем GigaAM Multilingual v2."),
    ModelInfo(lang: 7, tier: 1, kind: .vosk, dir: "vosk-model-tg-0.22", url: AC + "vosk-model-tg-0.22.zip", size: "327 МБ", name: "Точное: Vosk (327 МБ)",
              about: "Точная модель Vosk для таджикского. Без интернета, около 1 ГБ памяти во время диктовки."),
    ModelInfo(lang: 4, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ)", rich: true,
              files: ML2FILES, page: ML2PAGE, about: ml2About("белорусский без интернета")),
    ModelInfo(lang: 5, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", rich: true,
              files: ML2FILES, page: ML2PAGE, about: ml2About("кыргызский лучше всех открытых моделей")),
    ModelInfo(lang: 6, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ)", rich: true,
              files: ML2FILES, page: ML2PAGE, about: ml2About("туркменский без интернета")),
    ModelInfo(lang: 7, tier: 3, kind: .tdt, dir: ML2DIR, url: ML2URL, size: "790 МБ", name: "Лучшее: GigaAM Multilingual v2 (790 МБ) — советую", rich: true,
              files: ML2FILES, page: ML2PAGE, about: ml2About("таджикский лучше всех открытых моделей")),
]
private func ml2About(_ what: String) -> String {
    "GigaAM Multilingual v2 от Сбера (свободная лицензия MIT): распознаёт \(what), сама ставит знаки, заглавные и цифры. Если она уже скачана для другого языка, второй раз качать не нужно."
}
let M_GIGA2 = 4      // GigaAM v2 больше не предлагаем, но если уже скачана, работает, пока не скачана v3
let M_GIGA3 = 11
let M_GIGA3P = 10    // GigaAM v3 со знаками: работает вместо v4, пока та не скачана
let M_GIGA4 = 12
let M_UZ600 = 8      // GigaAM Uzbek: работает вместо Multilingual v2, пока та не скачана
let M_ML2UZ = 14

func modelFind(_ lang: Int, _ tier: Int) -> Int? { MODELS.firstIndex { $0.lang == lang && $0.tier == tier } }
func modelsFor(_ lang: Int) -> [Int] { MODELS.indices.filter { MODELS[$0].lang == lang && MODELS[$0].tier <= 3 }.sorted { MODELS[$0].tier < MODELS[$1].tier } }

func modelDir(_ i: Int) -> URL {
    if i == 0, let b = Bundle.main.resourceURL?.appendingPathComponent("model-small", isDirectory: true),
       FileManager.default.fileExists(atPath: b.appendingPathComponent("am/final.mdl").path) { return b }
    let d = Paths.models.appendingPathComponent(MODELS[i].dir, isDirectory: true)
    if !modelFilesIn(i, d) {   // уже скачанная в прежнюю папку тоже годится
        let o = Paths.defaultModels.appendingPathComponent(MODELS[i].dir, isDirectory: true)
        if modelFilesIn(i, o) { return o }
    }
    return d
}
func modelFilesIn(_ i: Int, _ d: URL) -> Bool {
    let f = MODELS[i].kind == .vosk ? "am/final.mdl" : MODELS[i].kind == .tdt ? "encoder.int8.onnx" : "model.int8.onnx"
    let fm = FileManager.default
    // модель из отдельных файлов: нужны все (без tokens.txt она не запустится)
    return ([f] + MODELS[i].files).allSatisfy { fm.fileExists(atPath: d.appendingPathComponent($0).path) }
}
func modelOK(_ i: Int?) -> Bool {
    guard let i = i, MODELS.indices.contains(i) else { return false }
    return modelFilesIn(i, modelDir(i))
}
func curModel(lang: Int, q: [Int]) -> Int { modelFind(lang, q[lang]) ?? modelsFor(lang).first ?? 0 }
func bestModel(_ lang: Int) -> Int? { for t in stride(from: 3, to: 0, by: -1) { if let i = modelFind(lang, t) { return i } }; return nil }

/// Скачивание одного файла с докачкой (Range), прогрессом и отменой.
final class FileFetch: NSObject, URLSessionDataDelegate {
    let url: URL, dest: URL
    var onProgress: (Int64, Int64) -> Void = { _, _ in }
    var onDone: (String?) -> Void = { _ in }
    private var fh: FileHandle?
    private var have: Int64 = 0, total: Int64 = 0
    private var session: URLSession?
    private var task: URLSessionDataTask?
    private var err: String?
    private var part: URL { dest.appendingPathExtension("part") }

    init(url: URL, dest: URL) { self.url = url; self.dest = dest }
    func start() {
        have = ((try? FileManager.default.attributesOfItem(atPath: part.path))?[.size] as? NSNumber)?.int64Value ?? 0
        var req = URLRequest(url: url, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 60)
        if have > 0 { req.setValue("bytes=\(have)-", forHTTPHeaderField: "Range") }
        let s = URLSession(configuration: .default, delegate: self, delegateQueue: nil); session = s
        task = s.dataTask(with: req); task?.resume()
    }
    func cancel() { err = "отменено"; task?.cancel() }

    func urlSession(_ s: URLSession, dataTask: URLSessionDataTask, didReceive response: URLResponse,
                    completionHandler: @escaping (URLSession.ResponseDisposition) -> Void) {
        guard let h = response as? HTTPURLResponse else { err = "нет ответа"; completionHandler(.cancel); return }
        if h.statusCode == 206 { total = have + max(0, h.expectedContentLength) }
        else if h.statusCode == 200 { have = 0; try? FileManager.default.removeItem(at: part); total = max(0, h.expectedContentLength) }
        else if h.statusCode == 416 { total = have; completionHandler(.cancel); return }   // уже скачано целиком
        else { err = "сервер ответил \(h.statusCode)"; completionHandler(.cancel); return }
        if !FileManager.default.fileExists(atPath: part.path) { FileManager.default.createFile(atPath: part.path, contents: nil) }
        fh = try? FileHandle(forWritingTo: part); fh?.seekToEndOfFile()
        completionHandler(fh == nil ? .cancel : .allow)
    }
    func urlSession(_ s: URLSession, dataTask: URLSessionDataTask, didReceive data: Data) {
        fh?.write(data); have += Int64(data.count); onProgress(have, total)
    }
    func urlSession(_ s: URLSession, task: URLSessionTask, didCompleteWithError error: Error?) {
        try? fh?.close(); fh = nil; s.finishTasksAndInvalidate()
        if err == nil, let e = error as NSError?, !(e.code == NSURLErrorCancelled && total > 0 && have >= total) { err = e.localizedDescription }
        if err == nil && total > 0 && have < total { err = "загрузка оборвалась" }
        if err == nil {
            try? FileManager.default.removeItem(at: dest)
            do { try FileManager.default.moveItem(at: part, to: dest) } catch { err = "не получилось сохранить файл" }
        }
        onDone(err)
    }
}

/// Загрузка и распаковка моделей.
final class Downloader: ObservableObject {
    static let s = Downloader()
    @Published var active: Int? = nil
    @Published var progress: Double = 0
    @Published var line = ""
    @Published var error = ""
    @Published var errorFor: Int? = nil
    private var fetch: FileFetch?

    func start(_ i: Int) {
        guard active == nil else { return }
        active = i; progress = 0; error = ""; errorFor = nil; line = "Подключаюсь…"
        let m = MODELS[i]
        if !m.files.isEmpty { fetchFiles(i, m.files, 0); return }
        guard let url = URL(string: m.url) else { return finish(i, "неверная ссылка") }
        let ext = m.url.hasSuffix(".tar.bz2") ? "tar.bz2" : "zip"
        let arch = Paths.models.appendingPathComponent(m.dir + "." + ext)
        run(url, arch, label: m.size) { [weak self] e in
            guard let self = self else { return }
            if let e = e { return self.finish(i, e) }
            DispatchQueue.main.async { self.line = "Распаковываю…"; self.progress = 1 }
            DispatchQueue.global(qos: .utility).async {
                let e2 = Downloader.extract(arch, into: Paths.models)
                try? FileManager.default.removeItem(at: arch)
                self.finish(i, e2 ?? (modelOK(i) ? nil : "в архиве нет нужных файлов"))
            }
        }
    }
    private func fetchFiles(_ i: Int, _ files: [String], _ k: Int) {
        let dir = modelDir(i); try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        if k >= files.count { return finish(i, modelOK(i) ? nil : "файлы скачались не полностью") }
        if FileManager.default.fileExists(atPath: dir.appendingPathComponent(files[k]).path) { return fetchFiles(i, files, k + 1) }   // уже скачан
        guard let url = URL(string: MODELS[i].url + files[k]) else { return finish(i, "неверная ссылка") }
        run(url, dir.appendingPathComponent(files[k]), label: "файл \(k + 1) из \(files.count)") { [weak self] e in
            if let e = e { self?.finish(i, e) } else { self?.fetchFiles(i, files, k + 1) }
        }
    }
    private func run(_ url: URL, _ dest: URL, label: String, done: @escaping (String?) -> Void) {
        let f = FileFetch(url: url, dest: dest); fetch = f
        f.onProgress = { [weak self] have, total in
            DispatchQueue.main.async {
                guard let self = self else { return }
                self.progress = total > 0 ? Double(have) / Double(total) : 0
                self.line = String(format: "Скачиваю %@: %.0f из %@ МБ", label, Double(have) / 1_048_576, total > 0 ? String(format: "%.0f", Double(total) / 1_048_576) : "?")
            }
        }
        f.onDone = done
        f.start()
    }
    func cancel() { fetch?.cancel() }
    private func finish(_ i: Int, _ e: String?) {
        DispatchQueue.main.async {
            self.active = nil; self.fetch = nil; self.progress = 0; self.line = ""
            if let e = e { self.error = "Не скачалось: \(e). Нажми «Скачать» ещё раз — загрузка продолжится с того же места."; self.errorFor = i }
            else { Tip.s.show("Модель готова: \(MODELS[i].name)", 2500) }
            NotificationCenter.default.post(name: .modelsChanged, object: nil)
        }
    }
    /// Установка из уже скачанного файла (архив .zip / .tar.bz2 или файл модели).
    func install(_ i: Int, from file: URL) {
        active = i; line = "Распаковываю…"; error = ""; errorFor = nil
        DispatchQueue.global(qos: .utility).async {
            var e: String?
            let name = file.lastPathComponent.lowercased()
            if name.hasSuffix(".zip") || name.hasSuffix(".tar.bz2") || name.hasSuffix(".tbz2") || name.hasSuffix(".tar") {
                e = Downloader.extract(file, into: Paths.models)
            } else {
                let dir = modelDir(i); try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
                let dest = dir.appendingPathComponent(file.lastPathComponent)
                try? FileManager.default.removeItem(at: dest)
                do { try FileManager.default.copyItem(at: file, to: dest) } catch { e = "не получилось скопировать файл" }
            }
            self.finish(i, e ?? (modelOK(i) ? nil : "это не та модель: нужных файлов в нём нет"))
        }
    }
    static func extract(_ arch: URL, into dir: URL) -> String? {
        let p = Process()
        if arch.path.hasSuffix(".zip") { p.executableURL = URL(fileURLWithPath: "/usr/bin/ditto"); p.arguments = ["-x", "-k", arch.path, dir.path] }
        else { p.executableURL = URL(fileURLWithPath: "/usr/bin/tar"); p.arguments = ["-xf", arch.path, "-C", dir.path] }
        do { try p.run(); p.waitUntilExit() } catch { return "не получилось распаковать" }
        return p.terminationStatus == 0 ? nil : "архив повреждён"
    }
}

extension Notification.Name { static let modelsChanged = Notification.Name("modelsChanged") }

/// Своя папка для моделей: выбрать, выгрузить модели из памяти и по желанию перенести уже скачанные.
enum ModelsFolder {
    static func choose() {
        if Downloader.s.active != nil { alert("Сейчас скачивается модель. Дождись конца или отмени скачивание."); return }
        if Recognizer.s.want { alert("Сначала закончи диктовку."); return }
        let p = NSOpenPanel(); p.canChooseFiles = false; p.canChooseDirectories = true; p.canCreateDirectories = true
        p.allowsMultipleSelection = false; p.prompt = "Выбрать"; p.message = "Где хранить модели распознавания? Каждая занимает 0,2–2 ГБ."
        p.directoryURL = Paths.models
        guard p.runModal() == .OK, let nw = p.url?.standardizedFileURL else { return }
        let old = Paths.models.standardizedFileURL, fm = FileManager.default
        if nw.path == old.path { return }
        guard fm.isWritableFile(atPath: nw.path) else { alert("В эту папку нельзя записывать. Выбери другую."); return }
        var have: [String] = []
        for (i, m) in MODELS.enumerated() where i > 0 && !have.contains(m.dir) && modelFilesIn(i, old.appendingPathComponent(m.dir)) { have.append(m.dir) }
        var move = false
        if !have.isEmpty {
            let a = NSAlert(); a.messageText = "Перенести уже скачанные модели (\(have.count)) в новую папку?"
            a.informativeText = "Если нет, их придётся скачать заново."
            a.addButton(withTitle: "Перенести"); a.addButton(withTitle: "Не переносить"); a.addButton(withTitle: "Отмена")
            let r = a.runModal(); if r == .alertThirdButtonReturn { return }; move = r == .alertFirstButtonReturn
        }
        if move {
            Recognizer.s.dropModels()
            for d in have {
                let to = nw.appendingPathComponent(d)
                if fm.fileExists(atPath: to.path) { continue }
                do { try fm.moveItem(at: old.appendingPathComponent(d), to: to) }
                catch { alert("Перенести не получилось (\(error.localizedDescription)). Папка не изменена."); return }
            }
        }
        UserDefaults.standard.set(nw.path == Paths.defaultModels.standardizedFileURL.path ? "" : nw.path, forKey: "modelsDir")
        NotificationCenter.default.post(name: .modelsChanged, object: nil)
    }
    private static func alert(_ s: String) { let a = NSAlert(); a.messageText = s; a.runModal() }
}
