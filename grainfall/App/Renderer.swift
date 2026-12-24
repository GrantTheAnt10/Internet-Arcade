import MetalKit

/// Uploads the simulation's pixels and draws them as one textured quad.
@MainActor final class Renderer {
    private struct Uniforms { var shake: SIMD2<Float>; var texels: SIMD2<Float>; var flash: Float; var pixelsPerCell: Float }
    private static let inFlight = 3

    private let queue: MTLCommandQueue
    private let pipeline: MTLRenderPipelineState
    private let device: MTLDevice
    private let slots = DispatchSemaphore(value: inFlight)
    private var cells: [MTLTexture] = [], glows: [MTLTexture] = []
    private var pixels: [UInt32] = [], glow: [UInt32] = []
    private var size = (w: 0, h: 0, gw: 0, gh: 0), frame = 0

    init?(view: MTKView) {
        guard let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue(), let library = device.makeDefaultLibrary() else { return nil }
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

    /// Where the grid lands in the view, in points.
    static func fit(_ world: World, in bounds: CGSize) -> CGRect {
        let s = min(bounds.width / CGFloat(world.width), bounds.height / CGFloat(world.height))
        let w = CGFloat(world.width) * s, h = CGFloat(world.height) * s
        return CGRect(x: (bounds.width - w) / 2, y: (bounds.height - h) / 2, width: w, height: h)
    }

    func draw(_ world: World, in view: MTKView, thermal: Bool) {
        resize(for: world)
        guard cells.count == Renderer.inFlight, glows.count == Renderer.inFlight, view.bounds.width > 0 else { return }
        slots.wait()
        guard let pass = view.currentRenderPassDescriptor, let drawable = view.currentDrawable, let buffer = queue.makeCommandBuffer(),
              let encoder = buffer.makeRenderCommandEncoder(descriptor: pass) else { slots.signal(); return }
        frame = (frame + 1) % Renderer.inFlight
        sand_render(world.sim, &pixels, &glow, thermal)
        cells[frame].replace(region: MTLRegionMake2D(0, 0, size.w, size.h), mipmapLevel: 0, withBytes: pixels, bytesPerRow: size.w * 4)
        glows[frame].replace(region: MTLRegionMake2D(0, 0, size.gw, size.gh), mipmapLevel: 0, withBytes: glow, bytesPerRow: size.gw * 4)

        let scale = view.drawableSize.width / view.bounds.width, r = Renderer.fit(world, in: view.bounds.size)
        let shake = sand_shake(world.sim) * 0.03
        var u = Uniforms(shake: SIMD2(Float.random(in: -1 ... 1), Float.random(in: -1 ... 1)) * shake, texels: SIMD2(Float(size.w), Float(size.h)),
                         flash: sand_flash(world.sim) * 0.8, pixelsPerCell: Float(r.width * scale) / Float(size.w))
        encoder.setViewport(MTLViewport(originX: Double(r.minX * scale), originY: Double(r.minY * scale), width: Double(r.width * scale), height: Double(r.height * scale), znear: 0, zfar: 1))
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
