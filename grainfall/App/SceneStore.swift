import UIKit
import Compression

/// Saved scenes: compressed snapshots with a thumbnail beside each.
enum SceneStore {
    static let fileExtension = "grain"
    private static let maxRaw = 8 << 20     // far above any real scene; stops a bad file from eating memory

    static let folder: URL = {
        let url = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Scenes", isDirectory: true)
        try? FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
        return url
    }()
    private static let current = folder.deletingLastPathComponent().appendingPathComponent("current.\(fileExtension)")

    static func pack(_ data: Data) -> Data? { try? (data as NSData).compressed(using: .lzfse) as Data }
    static func unpack(_ data: Data) -> Data? {
        guard !data.isEmpty, data.count < maxRaw else { return nil }
        var out = Data(count: maxRaw)
        let n = out.withUnsafeMutableBytes { dst in data.withUnsafeBytes { src in
            compression_decode_buffer(dst.bindMemory(to: UInt8.self).baseAddress!, maxRaw, src.bindMemory(to: UInt8.self).baseAddress!, data.count, nil, COMPRESSION_LZFSE)
        } }
        return n > 0 && n < maxRaw ? out.prefix(n) : nil
    }

    static func saveCurrent(_ world: World) { try? pack(world.snapshot())?.write(to: current, options: .atomic) }
    static func loadCurrent() -> Data? { (try? Data(contentsOf: current)).flatMap(unpack) }

    static func save(_ world: World, name: String) throws {
        let clean = name.components(separatedBy: CharacterSet(charactersIn: "/\\:")).joined(separator: "-").trimmingCharacters(in: .whitespacesAndNewlines)
        var url = folder.appendingPathComponent(clean.isEmpty ? "Scene" : clean).appendingPathExtension(fileExtension), n = 2
        let base = url.deletingPathExtension().lastPathComponent
        while FileManager.default.fileExists(atPath: url.path) { url = folder.appendingPathComponent("\(base) \(n)").appendingPathExtension(fileExtension); n += 1 }
        guard let data = pack(world.snapshot()) else { throw CocoaError(.fileWriteUnknown) }
        try data.write(to: url, options: .atomic)
        try? world.image(bottom: 230)?.pngData()?.write(to: thumbnail(url))
    }
    static func thumbnail(_ url: URL) -> URL { url.deletingPathExtension().appendingPathExtension("png") }
    static func load(_ url: URL) -> Data? { (try? Data(contentsOf: url)).flatMap(unpack) }
    static func all() -> [URL] {
        let files = (try? FileManager.default.contentsOfDirectory(at: folder, includingPropertiesForKeys: [.contentModificationDateKey])) ?? []
        func date(_ u: URL) -> Date { (try? u.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate) ?? .distantPast }
        return files.filter { $0.pathExtension == fileExtension }.sorted { date($0) > date($1) }
    }
    static func age(_ url: URL) -> String {
        guard let d = try? url.resourceValues(forKeys: [.contentModificationDateKey]).contentModificationDate else { return "" }
        return DateFormatter.localizedString(from: d, dateStyle: .medium, timeStyle: .short)
    }
    static func delete(_ url: URL) { try? FileManager.default.removeItem(at: url); try? FileManager.default.removeItem(at: thumbnail(url)) }
}

/// Which campaign levels have been beaten.
enum Progress {
    static var beaten: Set<Int> {
        get { Set(UserDefaults.standard.array(forKey: "beaten") as? [Int] ?? []) }
        set { UserDefaults.standard.set(Array(newValue), forKey: "beaten") }
    }
}
