import MetalKit

/// The flash of an explosion only fades in the world as time passes. This one also fades on the clock, so slow motion and pause do not leave the screen white.
struct Flash {
    private var shown: Float = 0, last: Float = 0, time = 0.0
    mutating func show(_ now: Float, at t: Double) -> Float {
        shown = now > last ? max(shown, now) : shown * Float(pow(0.88, max(0, t - time) * 60))
        last = now; time = t
        return min(shown, now)
    }
}

/// Uploads the simulation's pixels and draws the part the camera sees.
@MainActor final class Renderer {
    private struct Uniforms { var window: SIMD4<Float>; var texels: SIMD2<Float>; var flash: Float; var pixelsPerCell: Float }
    private static let inFlight = 3

    private let queue: MTLCommandQueue
    private let pipeline: MTLRenderPipelineState
    private let device: MTLDevice
    private let slots = DispatchSemaphore(value: inFlight)
    private var cells: [MTLTexture] = [], glows: [MTLTexture] = []
    private var pixels: [UInt32] = [], glow: [UInt32] = [], flash = Flash()
    private var size = (w: 0, h: 0, gw: 0, gh: 0), frame = 0

    init?(view: MTKView) {
        guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue(),
              let library = try? device.makeLibrary(source: shaderSource, options: nil) else { return nil }
        self.device = device; self.queue = queue
        view.device = device
        view.colorPixelFormat = .bgra8Unorm
        view.clearColor = MTLClearColor(red: 0.02, green: 0.02, blue: 0.035, alpha: 1)
        let d = MTLRenderPipelineDescriptor()
        d.vertexFunction = library.makeFunction(name: "quadVertex")
        d.fragmentFunction = library.makeFunction(name: "quadFragment")
        d.colorAttachments[0].pixelFormat = view.colorPixelFormat
        guard let p = try? device.makeRenderPipelineState(descriptor: d) else { return nil }
        pipeline = p
    }

    private func resize(for world: World) {
        let gw = Int(sand_glow_width(world.sim)), gh = Int(sand_glow_height(world.sim))
        guard size != (world.width, world.height, gw, gh) else { return }
        size = (world.width, world.height, gw, gh)
        pixels = [UInt32](repeating: 0, count: size.w * size.h); glow = [UInt32](repeating: 0, count: gw * gh)
        func make(_ w: Int, _ h: Int) -> [MTLTexture] {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .rgba8Unorm, width: w, height: h, mipmapped: false)
            d.usage = .shaderRead
            return (0 ..< Renderer.inFlight).compactMap { _ in device.makeTexture(descriptor: d) }
        }
        cells = make(size.w, size.h); glows = make(gw, gh)
    }

    /// `rattle` (0 to 1) tames the shaking when time is slow or stopped, since it only fades as time passes.
    func draw(_ world: World, in view: MTKView, camera: Camera, thermal: Bool, rattle: Double) {
        resize(for: world)
        guard cells.count == Renderer.inFlight, glows.count == Renderer.inFlight, view.bounds.width > 0 else { return }
        slots.wait()
        guard let pass = view.currentRenderPassDescriptor, let drawable = view.currentDrawable, let buffer = queue.makeCommandBuffer(),
              let encoder = buffer.makeRenderCommandEncoder(descriptor: pass) else { slots.signal(); return }
        frame = (frame + 1) % Renderer.inFlight
        sand_render(world.sim, &pixels, &glow, thermal)
        cells[frame].replace(region: MTLRegionMake2D(0, 0, size.w, size.h), mipmapLevel: 0, withBytes: pixels, bytesPerRow: size.w * 4)
        glows[frame].replace(region: MTLRegionMake2D(0, 0, size.gw, size.gh), mipmapLevel: 0, withBytes: glow, bytesPerRow: size.gw * 4)

        // Only the visible piece is drawn: the viewport never leaves the target, and `window` says which part of the world is in it.
        let scale = view.drawableSize.width / view.bounds.width, shake = CGFloat(sand_shake(world.sim)) * 0.015 * CGFloat(rattle)
        let f = camera.frame(world, in: view.bounds.size).offsetBy(dx: CGFloat.random(in: -1 ... 1) * shake * min(view.bounds.width, view.bounds.height), dy: CGFloat.random(in: -1 ... 1) * shake * view.bounds.height)
        let seen = f.intersection(view.bounds)
        var u = Uniforms(window: SIMD4(Float((seen.minX - f.minX) / f.width), Float((seen.minY - f.minY) / f.height), Float(seen.width / f.width), Float(seen.height / f.height)),
                         texels: SIMD2(Float(size.w), Float(size.h)), flash: flash.show(sand_flash(world.sim), at: CACurrentMediaTime()) * 0.8, pixelsPerCell: Float(f.width * scale) / Float(size.w))
        encoder.setViewport(MTLViewport(originX: Double(seen.minX * scale), originY: Double(seen.minY * scale), width: Double(seen.width * scale), height: Double(seen.height * scale), znear: 0, zfar: 1))
        encoder.setRenderPipelineState(pipeline)
        encoder.setVertexBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 0)
        encoder.setFragmentBytes(&u, length: MemoryLayout<Uniforms>.stride, index: 0)
        encoder.setFragmentTexture(cells[frame], index: 0)
        encoder.setFragmentTexture(glows[frame], index: 1)
        encoder.drawPrimitives(type: .triangleStrip, vertexStart: 0, vertexCount: 4)
        encoder.endEncoding()
        buffer.present(drawable)
        buffer.addCompletedHandler { [slots] _ in slots.signal() }
        buffer.commit()
    }
}
