import UIKit

/// Which part of the world is on screen. Drawing and touches both go through `frame`, so grains always land under the finger.
struct Camera: Equatable {
    static let closest: CGFloat = 8
    var zoom: CGFloat = 1, look = CGPoint(x: 0.5, y: 0.5)       // `look` is the spot in the middle of the view, as a fraction of the world
    var isWhole: Bool { zoom == 1 }

    /// Where the whole world lies in the view, in points. Zoomed in, it reaches far beyond the view.
    func frame(_ world: World, in view: CGSize) -> CGRect {
        let s = min(view.width / CGFloat(world.width), view.height / CGFloat(world.height)) * zoom
        let size = CGSize(width: CGFloat(world.width) * s, height: CGFloat(world.height) * s)
        func start(_ size: CGFloat, _ room: CGFloat, _ look: CGFloat) -> CGFloat { size <= room ? (room - size) / 2 : min(0, max(room - size, room / 2 - look * size)) }
        return CGRect(x: start(size.width, view.width, look.x), y: start(size.height, view.height, look.y), width: size.width, height: size.height)
    }
    /// Zooms so that the spot `anchor` of the world (a fraction) sits under the point `p` of the view, as far as the edges allow.
    mutating func place(_ anchor: CGPoint, under p: CGPoint, zoom wanted: CGFloat, _ world: World, in view: CGSize) {
        zoom = min(Camera.closest, max(1, wanted)); if zoom < 1.05 { zoom = 1 }
        let size = frame(world, in: view).size
        look = CGPoint(x: anchor.x + (view.width / 2 - p.x) / size.width, y: anchor.y + (view.height / 2 - p.y) / size.height)
        let f = frame(world, in: view)          // edges may have stopped it, so remember where it really is
        look = CGPoint(x: (view.width / 2 - f.minX) / size.width, y: (view.height / 2 - f.minY) / size.height)
    }
}

/// How big the grains are, which decides how many fit.
enum WorldSize: Int, CaseIterable {
    case small, medium, large, huge
    static let mostCells: CGFloat = 230_000, fewestColumns: CGFloat = 100

    var name: String { ["Small", "Medium", "Large", "Huge"][rawValue] }
    /// Points a grain on a phone.
    var points: CGFloat { [3.5, 2, 1.4, 1][rawValue] }

    func grid(in view: CGSize) -> (w: Int, h: Int) {
        let roomy = max(1, view.width / 430)                    // an iPad shows bigger grains, not just more of them
        let cell = min(max(points * roomy, (view.width * view.height / WorldSize.mostCells).squareRoot()), view.width / WorldSize.fewestColumns)
        let columns = (view.width / cell).rounded()
        return (Int(columns), max(16, Int(view.height / (view.width / columns))))
    }

    /// A pile, a wall and somebody to compare them with, for the pictures in the menu.
    private static let sample: UIImage? = {
        let w = World(width: 90, height: 70), s = w.sim
        func line(_ x0: Int32, _ x1: Int32, _ y: Int32, _ t: Int) { sand_paint(s, x0, y, x1, y, 0, Int32(t)) }
        for y in 0 ..< Int32(8) { line(49, 80, 69 - y, M_BRICK) }
        for y in 0 ..< Int32(13) { line(2 + y, 40 - y, 69 - y, M_SAND) }
        for y in 0 ..< Int32(4) { line(0, 48, 69 - y, M_SAND) }
        sand_paint(s, 45, 62, 45, 62, 0, Int32(T_FOLK))
        for _ in 0 ..< 40 { sand_step(s) }
        return w.image()
    }()
    /// A piece of the sample at the scale this size has in the game.
    @MainActor static func picture(_ size: WorldSize, _ box: CGSize) -> UIView {
        let v = UIView(), i = UIImageView(image: sample), p = size.points
        v.clipsToBounds = true; i.layer.magnificationFilter = .nearest
        i.frame = CGRect(x: box.width / 2 - 45 * p, y: box.height - 70 * p, width: 90 * p, height: 70 * p)
        v.isUserInteractionEnabled = false; v.backgroundColor = Theme.color(0x0B0A1A); v.addSubview(i)
        return v
    }
}
