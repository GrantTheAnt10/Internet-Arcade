import UIKit

/// Swift owner of one C simulation.
final class World {
    let sim: OpaquePointer
    let width: Int, height: Int

    init(width: Int, height: Int) {
        self.width = width; self.height = height
        sim = sand_create(Int32(width), Int32(height), UInt32.random(in: 1 ... .max))
    }
    deinit { sand_free(sim) }

    func snapshot() -> Data {
        var data = Data(count: sand_save_size(sim))
        data.withUnsafeMutableBytes { sand_save(sim, $0.bindMemory(to: UInt8.self).baseAddress!) }
        return data
    }

    @discardableResult func restore(_ data: Data) -> Bool {
        data.withUnsafeBytes { raw in
            guard let p = raw.bindMemory(to: UInt8.self).baseAddress else { return false }
            return sand_load(sim, p, raw.count)
        }
    }

    /// The size a snapshot was taken at, if it is one this app would make. Files come from anywhere, so nothing is taken on trust.
    static func size(of data: Data) -> (w: Int, h: Int)? {
        guard data.count > 8 else { return nil }
        let b = [UInt8](data.prefix(8)), w = Int(b[4]) | Int(b[5]) << 8, h = Int(b[6]) | Int(b[7]) << 8
        guard min(w, h) >= 64, max(w, h) <= 1200, w * h <= 260_000, max(w, h) <= 5 * min(w, h), data.count >= 8 + w * h * 5 else { return nil }
        return (w, h)
    }
    /// How much there is in it, to notice when something got cut off.
    private var filled: Int { width * height - Int(sand_count(sim, Int32(M_EMPTY))) }
    func isMissing(partOf old: World) -> Bool { filled < old.filled || sand_town(sim).people < sand_town(old.sim).people }

    /// `bottom` keeps only that many rows from the ground up, where things usually are.
    func image(bottom: Int? = nil) -> UIImage? {
        var pixels = [UInt32](repeating: 0, count: width * height)
        var glow = [UInt32](repeating: 0, count: Int(sand_glow_width(sim) * sand_glow_height(sim)))
        sand_render(sim, &pixels, &glow, false)
        let rows = min(height, bottom ?? height)
        return World.image(Array(pixels.suffix(rows * width)), width, rows)
    }

    static func swatch(_ tool: Int, size: Int = 16) -> UIImage? {
        var pixels = [UInt32](repeating: 0, count: size * size)
        sand_swatch(Int32(tool), &pixels, Int32(size))
        return image(pixels, size, size)
    }

    private static func image(_ pixels: [UInt32], _ w: Int, _ h: Int) -> UIImage? {
        let data = pixels.withUnsafeBytes { Data($0) }
        guard let provider = CGDataProvider(data: data as CFData),
              let cg = CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4,
                               space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.noneSkipLast.rawValue),
                               provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent) else { return nil }
        return UIImage(cgImage: cg)
    }
}
