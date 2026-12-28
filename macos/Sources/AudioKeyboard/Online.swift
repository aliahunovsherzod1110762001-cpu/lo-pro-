// Онлайн-распознавание: OpenAI, Groq, Google Cloud, Яндекс SpeechKit, Microsoft Azure, свой сервер.
import Foundation

enum Online {
    struct Info { let name: String, needKey: Bool, extra: Int /* 1 регион, 2 адрес */, hasModel: Bool, model: String, help: String }
    static let list: [Info] = [
        Info(name: "На этом Mac, без интернета", needKey: false, extra: 0, hasModel: false, model: "", help: ""),
        Info(name: "OpenAI", needKey: true, extra: 0, hasModel: true, model: "gpt-4o-mini-transcribe",
             help: "Ключ: platform.openai.com → API keys. Платно, около 0,2 цента за минуту."),
        Info(name: "Groq (есть бесплатный ключ)", needKey: true, extra: 0, hasModel: true, model: "whisper-large-v3-turbo",
             help: "Ключ: console.groq.com → API Keys. Бесплатно в пределах дневного лимита."),
        Info(name: "Google Cloud", needKey: true, extra: 0, hasModel: false, model: "",
             help: "Ключ API из Google Cloud Console с включённым Speech-to-Text. 60 минут в месяц бесплатно."),
        Info(name: "Яндекс SpeechKit", needKey: true, extra: 0, hasModel: false, model: "",
             help: "API-ключ сервисного аккаунта в Yandex Cloud с ролью ai.speechkit-stt.user."),
        Info(name: "Microsoft Azure", needKey: true, extra: 1, hasModel: false, model: "",
             help: "Ключ и регион ресурса Speech в портале Azure (например westeurope). 5 часов в месяц бесплатно."),
        Info(name: "Свой сервер (как OpenAI)", needKey: false, extra: 2, hasModel: true, model: "whisper-1",
             help: "Любой сервер с API как у OpenAI: например, свой Whisper на другом компьютере. Укажи адрес до /v1."),
    ]
    static let LANG2 = ["ru", "en", "uz", "kk", "be", "ky", "tk", "tg"], LANG5 = ["ru-RU", "en-US", "uz-UZ", "kk-KZ", "be-BY", "ky-KG", "tk-TM", "tg-TJ"]

    struct Params { let key: String, region: String, url: String, model: String, lang: Int }

    static func wavHeader(_ bytes: Int) -> Data {
        var d = Data()
        func u32(_ v: UInt32) { var x = v.littleEndian; d.append(Data(bytes: &x, count: 4)) }
        func u16(_ v: UInt16) { var x = v.littleEndian; d.append(Data(bytes: &x, count: 2)) }
        d.append(Data("RIFF".utf8)); u32(UInt32(36 + bytes)); d.append(Data("WAVEfmt ".utf8)); u32(16)
        u16(1); u16(1); u32(16000); u32(32000); u16(2); u16(16); d.append(Data("data".utf8)); u32(UInt32(bytes))
        return d
    }

    /// Возвращает текст или ошибку.
    static func recognize(engine e: Int, pcm: Data, p: Params) -> (text: String?, err: String) {
        let lang = (0..<LANG2.count).contains(p.lang) ? p.lang : 0
        if (1...5).contains(e) && p.key.isEmpty { return (nil, "не указан ключ") }
        var req: URLRequest
        var field = "text", all = false
        switch e {
        case 1, 2, 6:
            var urlS: String
            if e == 1 { urlS = "https://api.openai.com/v1/audio/transcriptions" }
            else if e == 2 { urlS = "https://api.groq.com/openai/v1/audio/transcriptions" }
            else {
                urlS = p.url.trimmingCharacters(in: .whitespaces); while urlS.hasSuffix("/") { urlS.removeLast() }
                if urlS.isEmpty { return (nil, "не указан адрес сервера") }
                if !urlS.contains("/audio/transcriptions") { urlS += "/audio/transcriptions" }
            }
            guard let u = URL(string: urlS) else { return (nil, "неверный адрес") }
            let model = p.model.isEmpty ? list[e].model : p.model
            let B = "----AudioKeyboardBoundary7MA4YWxk"
            var body = Data()
            func part(_ name: String, _ v: String) { body.append(Data("--\(B)\r\nContent-Disposition: form-data; name=\"\(name)\"\r\n\r\n\(v)\r\n".utf8)) }
            part("model", model); part("language", LANG2[lang]); part("response_format", "json")
            body.append(Data("--\(B)\r\nContent-Disposition: form-data; name=\"file\"; filename=\"speech.wav\"\r\nContent-Type: audio/wav\r\n\r\n".utf8))
            body.append(wavHeader(pcm.count)); body.append(pcm); body.append(Data("\r\n--\(B)--\r\n".utf8))
            req = URLRequest(url: u); req.httpMethod = "POST"; req.httpBody = body
            req.setValue("multipart/form-data; boundary=\(B)", forHTTPHeaderField: "Content-Type")
            if !p.key.isEmpty { req.setValue("Bearer \(p.key)", forHTTPHeaderField: "Authorization") }
        case 3:
            guard let u = URL(string: "https://speech.googleapis.com/v1/speech:recognize?key=\(p.key.addingPercentEncoding(withAllowedCharacters: .urlQueryAllowed) ?? "")") else { return (nil, "неверный ключ") }
            let json: [String: Any] = ["config": ["encoding": "LINEAR16", "sampleRateHertz": 16000, "languageCode": LANG5[lang], "enableAutomaticPunctuation": true],
                                       "audio": ["content": pcm.base64EncodedString()]]
            req = URLRequest(url: u); req.httpMethod = "POST"; req.httpBody = try? JSONSerialization.data(withJSONObject: json)
            req.setValue("application/json", forHTTPHeaderField: "Content-Type"); field = "transcript"; all = true
        case 4:
            guard let u = URL(string: "https://stt.api.cloud.yandex.net/speech/v1/stt:recognize?lang=\(LANG5[lang])&format=lpcm&sampleRateHertz=16000") else { return (nil, "") }
            req = URLRequest(url: u); req.httpMethod = "POST"; req.httpBody = pcm
            req.setValue("Api-Key \(p.key)", forHTTPHeaderField: "Authorization"); req.setValue("application/octet-stream", forHTTPHeaderField: "Content-Type")
            field = "result"
        case 5:
            let reg = p.region.trimmingCharacters(in: .whitespaces)
            if reg.isEmpty { return (nil, "не указан регион") }
            guard let u = URL(string: "https://\(reg).stt.speech.microsoft.com/speech/recognition/conversation/cognitiveservices/v1?language=\(LANG5[lang])&format=simple") else { return (nil, "неверный регион") }
            var body = wavHeader(pcm.count); body.append(pcm)
            req = URLRequest(url: u); req.httpMethod = "POST"; req.httpBody = body
            req.setValue(p.key, forHTTPHeaderField: "Ocp-Apim-Subscription-Key")
            req.setValue("audio/wav; codecs=audio/pcm; samplerate=16000", forHTTPHeaderField: "Content-Type"); req.setValue("application/json", forHTTPHeaderField: "Accept")
            field = "DisplayText"
        default: return (nil, "неизвестный сервис")
        }
        req.timeoutInterval = 60
        var status = -1; var resp = Data()
        let sem = DispatchSemaphore(value: 0)
        URLSession.shared.dataTask(with: req) { d, r, _ in
            status = (r as? HTTPURLResponse)?.statusCode ?? -1; resp = d ?? Data(); sem.signal()
        }.resume()
        if sem.wait(timeout: .now() + 70) == .timedOut { return (nil, "сервис не ответил") }
        let obj = try? JSONSerialization.jsonObject(with: resp)
        if status != 200 {
            let m = message(obj)
            if status < 0 { return (nil, "нет связи с сервисом") }
            if status == 401 || status == 403 { return (nil, "ключ не подошёл (\(status))" + (m.isEmpty ? "" : ": " + m.prefix(120))) }
            if status == 429 { return (nil, "слишком много запросов или кончился лимит") }
            return (nil, "ошибка \(status)" + (m.isEmpty ? "" : ": " + m.prefix(160)))
        }
        var parts: [String] = []
        collect(obj, field, &parts)
        if !all, let f = parts.first { parts = [f] }
        return (parts.joined(separator: " ").trimmingCharacters(in: .whitespaces), "")
    }
    private static func collect(_ o: Any?, _ key: String, _ out: inout [String]) {
        if let d = o as? [String: Any] { for (k, v) in d { if k == key, let s = v as? String { out.append(s) } else { collect(v, key, &out) } } }
        else if let a = o as? [Any] { for v in a { collect(v, key, &out) } }
    }
    private static func message(_ o: Any?) -> String { var m: [String] = []; collect(o, "message", &m); return m.first ?? "" }

    /// Проверка ключа: полсекунды тишины.
    static func check(engine: Int, p: Params, done: @escaping (String) -> Void) {
        DispatchQueue.global().async {
            let r = recognize(engine: engine, pcm: Data(count: 16000), p: p)
            DispatchQueue.main.async { done(r.text != nil ? "Работает ✓" : "Не работает: \(r.err)") }
        }
    }
}
