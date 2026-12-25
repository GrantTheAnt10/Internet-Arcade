import CoreMotion
import MetalKit
import UniformTypeIdentifiers

final class GameViewController: UIViewController, MTKViewDelegate, UIDocumentPickerDelegate {
    private let canvas = TouchCanvas()
    private let palette = Palette(), pill = StatusPill()
    private var renderer: Renderer?
    private let feedback = Feedback()
    private let motion = CMMotionManager()

    private var sandbox: World?, puzzle: World?         // the sandbox waits untouched while a level is played
    private var world: World? { puzzle ?? sandbox }
    private var level: Int?
    private var undo: [Data] = [], pendingImport: URL?
    private var strokes: [ObjectIdentifier: CGPoint] = [:]
    private var paused = false, thermal = false, gravity: Int32 = 0, won = false, holdTicks = 0
    private var tilt = UserDefaults.standard.object(forKey: "tilt") as? Bool ?? true
    private var clock = 0.0, owed = 0.0

    private lazy var menuButton = RoundButton("line.3.horizontal", "Menu") { [unowned self] in showMenu() }
    private lazy var undoButton = RoundButton("arrow.uturn.backward", "Undo") { [unowned self] in undoStroke() }
    private lazy var restartButton = RoundButton("arrow.counterclockwise", "Restart level") { [unowned self] in if let level { play(level) } }
    private lazy var hintButton = RoundButton("lightbulb.fill", "Hint") { [unowned self] in showHint() }
    private lazy var pauseButton = RoundButton("pause.fill", "Pause") { [unowned self] in paused.toggle(); refreshBar() }
    private lazy var stepButton = RoundButton("forward.frame.fill", "Step one frame") { [unowned self] in if let world { sand_step(world.sim) } }
    private lazy var thermalButton = RoundButton("thermometer", "Thermal vision") { [unowned self] in thermal.toggle(); refreshBar() }
    private lazy var tiltButton = RoundButton("iphone.gen3.radiowaves.left.and.right", "Tilt gravity", fallback: "rotate.right") { [unowned self] in toggleTilt() }
    private lazy var clearButton = RoundButton("trash.fill", "Clear") { [unowned self] in clear() }
    private var barLeft: [RoundButton] = [], barRight: [RoundButton] = [], statusTicks = 0

    // MARK: setup

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = Theme.back
        renderer = Renderer(view: canvas)
        canvas.delegate = self
        canvas.preferredFramesPerSecond = 60
        canvas.isMultipleTouchEnabled = true
        canvas.onBegan = { [unowned self] in began($0) }
        canvas.onEnded = { [unowned self] in ended($0) }
        canvas.layer.cornerRadius = 14; canvas.layer.cornerCurve = .continuous; canvas.clipsToBounds = true
        for v in [canvas, palette, pill] as [UIView] { view.addSubview(v) }
        palette.show(nil)
        refreshBar()
        motion.deviceMotionUpdateInterval = 1.0 / 20
        if tilt { motion.startDeviceMotionUpdates() }
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let safe = view.safeAreaInsets, w = view.bounds.width, h = view.bounds.height
        let paletteTop = h - max(safe.bottom - 8, 4) - Palette.height, top = safe.top + 6, size: CGFloat = 40, side: CGFloat = 12
        palette.frame = CGRect(x: 0, y: paletteTop, width: w, height: h - paletteTop)
        var left = side, right = w - side
        for b in barLeft { b.frame = CGRect(x: left, y: top, width: size, height: size); left += size + 8 }
        for b in barRight.reversed() { right -= size; b.frame = CGRect(x: right, y: top, width: size, height: size); right -= 8 }
        let room = right - left, wide = min(room, 420)
        pill.frame = CGRect(x: left + (room - wide) / 2, y: top, width: wide, height: size)
        canvas.frame = CGRect(x: 0, y: top + size + 8, width: w, height: paletteTop - top - size - 16)
        if sandbox == nil, canvas.bounds.width > 0, canvas.bounds.height > 0 { openSandbox() }
    }

    private func openSandbox() {
        // about 1.5 points a cell on a phone, coarser on an iPad so the grid stays near 200k cells
        let columns = min(384, (canvas.bounds.width / 1.5).rounded()), cell = canvas.bounds.width / columns
        let w = World(width: Int(columns), height: max(16, Int((canvas.bounds.height / cell).rounded(.down))))
        sandbox = w
        #if DEBUG
        if let demo = UserDefaults.standard.string(forKey: "demo") { startDemo(demo, w); return }
        #endif
        if let data = SceneStore.loadCurrent() { w.restore(data) }
        if let url = pendingImport { pendingImport = nil; importScene(from: url) }
    }

    override var prefersStatusBarHidden: Bool { true }
    override var prefersHomeIndicatorAutoHidden: Bool { true }
    override var preferredScreenEdgesDeferringSystemGestures: UIRectEdge { .bottom }
    override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .portrait }

    // MARK: frame loop

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}
    func draw(in view: MTKView) {
        guard let world else { return }
        let now = CACurrentMediaTime(); owed = min(owed + now - clock, 2.5 / 60); clock = now
        readTilt()
        // Fixed 60 steps a second, with a little slack so display jitter does not cause a double step.
        while owed > 0.8 / 60 { owed -= 1.0 / 60; paint(world); if !paused { sand_step(world.sim) } }
        feedback.handle(sand_take_events(world.sim))
        updateStatus(world)
        renderer?.draw(world, in: canvas, thermal: thermal)
    }

    func setActive(_ on: Bool) { canvas.isPaused = !on; clock = CACurrentMediaTime(); owed = 0; if !on { strokes.removeAll() } }
    func autosave() { if let sandbox { SceneStore.saveCurrent(sandbox) } }

    private func readTilt() {
        guard tilt, level == nil, let g = motion.deviceMotion?.gravity, let world, hypot(g.x, g.y) > 0.3 else { return }
        // 0 = down the screen, clockwise, in eighths of a turn
        let turn = atan2(-g.x, -g.y) / (.pi / 4)
        var off = turn - Double(gravity); off -= 8 * (off / 8).rounded()
        guard abs(off) > 0.7 else { return }        // hold on to the current direction until well past halfway
        gravity = Int32((Int(turn.rounded()) + 8) % 8)
        sand_set_gravity(world.sim, gravity)
    }

    // MARK: drawing with fingers

    private func cell(at p: CGPoint, _ world: World) -> (x: Int32, y: Int32) {
        let r = Renderer.fit(world, in: canvas.bounds.size)
        return (Int32(((p.x - r.minX) / r.width * CGFloat(world.width)).rounded(.down)), Int32(((p.y - r.minY) / r.height * CGFloat(world.height)).rounded(.down)))
    }
    private func began(_ touch: UITouch) {
        guard let world else { return }
        if strokes.isEmpty, level == nil { undo.append(world.snapshot()); if undo.count > 12 { undo.removeFirst() }; undoButton.isEnabled = true }
        let p = touch.location(in: canvas); strokes[ObjectIdentifier(touch)] = p; canvas.live[ObjectIdentifier(touch)] = touch
        if palette.tool >= T_LIGHTNING { let c = cell(at: p, world); sand_paint(world.sim, c.x, c.y, c.x, c.y, 0, Int32(palette.tool)); holdTicks = 0 }
    }
    /// Draws the piece since the last step, so quick taps and flicks are not lost.
    private func ended(_ touch: UITouch) {
        guard let last = strokes.removeValue(forKey: ObjectIdentifier(touch)), touch.phase == .ended, let world, palette.tool < T_LIGHTNING else { return }
        let a = cell(at: last, world), b = cell(at: touch.location(in: canvas), world)
        sand_paint(world.sim, a.x, a.y, b.x, b.y, Int32(palette.brush.radius), Int32(palette.tool))
    }
    private func paint(_ world: World) {
        holdTicks += 1
        for (id, last) in strokes {
            guard let touch = canvas.live[id] else { continue }
            let p = touch.location(in: canvas), a = cell(at: last, world), b = cell(at: p, world)
            strokes[id] = p
            if palette.tool < T_LIGHTNING { sand_paint(world.sim, a.x, a.y, b.x, b.y, Int32(palette.brush.radius), Int32(palette.tool)) }
            else if palette.tool == T_LIGHTNING, level == nil, holdTicks % 9 == 0 { sand_paint(world.sim, b.x, b.y, b.x, b.y, 0, Int32(T_LIGHTNING)) }
            else if palette.tool == T_FOLK, holdTicks % 12 == 0 { sand_paint(world.sim, b.x, b.y, b.x, b.y, 0, Int32(T_FOLK)) }
        }
    }
    private func undoStroke() { if let data = undo.popLast() { sandbox?.restore(data) }; undoButton.isEnabled = !undo.isEmpty }
    private func clear() { guard let sandbox else { return }; undo.append(sandbox.snapshot()); if undo.count > 12 { undo.removeFirst() }; undoButton.isEnabled = true; sand_clear(sandbox.sim) }

    // MARK: top bar and menu

    private func refreshBar() {
        let left = level == nil ? [menuButton, undoButton] : [menuButton, restartButton]
        let right = (level == nil ? [] : [hintButton]) + (paused ? [stepButton] : []) + [pauseButton]
        if left != barLeft || right != barRight {
            (barLeft + barRight).forEach { $0.removeFromSuperview() }; (left + right).forEach(view.addSubview)
            barLeft = left; barRight = right; view.setNeedsLayout()
        }
        let wanted = level == nil ? [tiltButton, thermalButton, clearButton] : [thermalButton]
        if palette.switches != wanted { palette.switches = wanted }
        pauseButton.setIcon(paused ? "play.fill" : "pause.fill"); pauseButton.isOn = paused; pauseButton.accessibilityLabel = paused ? "Play" : "Pause"
        thermalButton.isOn = thermal; tiltButton.isOn = tilt; undoButton.isEnabled = !undo.isEmpty
        statusTicks = 0
    }
    private func showMenu() {
        let solved = Progress.beaten.count, total = Int(sand_level_count())
        let tiles = [
            CardView.Tile(title: "Sandbox", detail: "Do what you want", image: sandbox?.image(bottom: 150), chosen: level == nil) { [weak self] in if self?.level != nil { self?.leaveLevel() } },
            CardView.Tile(title: "Campaign", detail: "\(solved) of \(total) solved", image: LevelList.picture(level ?? 3), chosen: level != nil) { [weak self] in self?.showLevels() },
        ]
        let scenes = [CardView.Row(title: "Save scene", icon: "square.and.arrow.down.fill") { [weak self] in self?.saveScene() },
                      CardView.Row(title: "My scenes", icon: "square.stack.fill") { [weak self] in self?.showScenes() }]
        let sound = CardView.Row(title: Feedback.muted ? "Sound is off" : "Sound is on", icon: Feedback.muted ? "speaker.slash.fill" : "speaker.wave.2.fill") { Feedback.muted.toggle() }
        CardView(title: "Grainfall", tiles: tiles, rows: (level == nil ? scenes : []) + [sound]).show(in: view)
    }
    /// The pill at the top, refreshed a few times a second.
    private func updateStatus(_ world: World) {
        if level != nil { updateGoal(world); return }
        statusTicks -= 1
        guard statusTicks < 0 else { return }
        statusTicks = 15
        let t = sand_town(world.sim)
        guard t.people > 0 else { pill.show("hourglass", Theme.accent, "Sandbox", "Add people, then feed them bricks"); return }
        let people = t.people == 1 ? "1 person" : "\(t.people) people"
        let homes = [t.houses > 0 ? "\(t.houses) house\(t.houses == 1 ? "" : "s")" : nil, t.towers > 0 ? "\(t.towers) tower\(t.towers == 1 ? "" : "s"), tallest \(t.tallest)" : nil].compactMap { $0 }.joined(separator: ", ")
        switch Int(t.status) {
        case TOWN_HUNGRY: pill.show("cube.fill", Theme.warn, people, "Out of materials, pour some more")
        case TOWN_NO_ROOM: pill.show("exclamationmark.triangle.fill", Theme.warn, people, "Nowhere flat enough to build")
        case TOWN_FINISHED: pill.show("star.fill", Theme.accent, people, "City complete, \(homes)")
        case TOWN_BUILDING: pill.show("hammer.fill", Theme.accent, people, homes.isEmpty ? "Building their first house" : homes)
        default: pill.show("person.2.fill", Theme.good, people, homes.isEmpty ? "Settling in" : homes)
        }
    }
    private func toggleTilt() {
        tilt.toggle(); UserDefaults.standard.set(tilt, forKey: "tilt")
        if tilt { motion.startDeviceMotionUpdates() } else { motion.stopDeviceMotionUpdates(); gravity = 0; if let sandbox { sand_set_gravity(sandbox.sim, 0) } }
        refreshBar()
    }
    private func sheet(_ list: UIViewController) { present(UINavigationController(rootViewController: list), animated: true) }
    private func alert(_ title: String, _ text: String?) {
        let a = UIAlertController(title: title, message: text, preferredStyle: .alert); a.addAction(UIAlertAction(title: "OK", style: .default)); present(a, animated: true)
    }

    // MARK: scenes

    private func saveScene() {
        guard let sandbox else { return }
        let a = UIAlertController(title: "Save scene", message: nil, preferredStyle: .alert)
        a.addTextField { $0.placeholder = "Name"; $0.autocapitalizationType = .sentences }
        a.addAction(UIAlertAction(title: "Cancel", style: .cancel))
        a.addAction(UIAlertAction(title: "Save", style: .default) { [weak self, weak a] _ in
            do { try SceneStore.save(sandbox, name: a?.textFields?.first?.text ?? "") } catch { self?.alert("Couldn't save", error.localizedDescription) }
        })
        present(a, animated: true)
    }
    private func showScenes() {
        let list = SceneList(title: "My scenes")
        list.onPick = { [weak self] in self?.openScene(SceneStore.load($0)) }
        list.onImport = { [weak self] in
            guard let self else { return }
            let picker = UIDocumentPickerViewController(forOpeningContentTypes: [UTType(filenameExtension: SceneStore.fileExtension) ?? .data], asCopy: true)
            picker.delegate = self; present(picker, animated: true)
        }
        sheet(list)
    }
    func documentPicker(_ controller: UIDocumentPickerViewController, didPickDocumentsAt urls: [URL]) { if let u = urls.first { importScene(from: u) } }
    func importScene(from url: URL) {
        guard sandbox != nil else { pendingImport = url; return }
        let scoped = url.startAccessingSecurityScopedResource(); defer { if scoped { url.stopAccessingSecurityScopedResource() } }
        let data = SceneStore.load(url)
        if presentedViewController != nil { dismiss(animated: true) { [weak self] in self?.openScene(data) } } else { openScene(data) }
    }
    private func openScene(_ data: Data?) {
        if level != nil { leaveLevel() }
        guard let sandbox else { return }
        let before = sandbox.snapshot()
        guard let data, sandbox.restore(data) else { alert("Couldn't open that scene", "The file is damaged or isn't a Grainfall scene."); return }
        undo.append(before); refreshBar()
    }

    // MARK: campaign

    private func showLevels() { let list = LevelList(title: "Campaign"); list.onPick = { [weak self] in self?.play($0) }; sheet(list) }
    private func play(_ index: Int) {
        guard let info = sand_level_info(Int32(index))?.pointee else { return }
        let w = puzzle ?? World(width: Int(LEVEL_W), height: Int(LEVEL_H))
        sand_level_start(w.sim, Int32(index)); strokes.removeAll()
        let entering = level != index
        puzzle = w; level = index; won = false; paused = false
        if entering { palette.show([info.tools.0, info.tools.1, info.tools.2].map(Int.init).filter { $0 != 0 }) }
        refreshBar(); view.setNeedsLayout()
    }
    private func leaveLevel() {
        level = nil; puzzle = nil; strokes.removeAll(); paused = false
        palette.show(nil); refreshBar(); view.setNeedsLayout()
    }
    private func showHint() { if let l = level, let info = sand_level_info(Int32(l))?.pointee { CardView(title: String(cString: info.title), message: String(cString: info.hint), rows: [CardView.Row(title: "Got it", icon: "checkmark", style: .main) {}]).show(in: view) } }
    private func updateGoal(_ world: World) {
        if let level, let info = sand_level_info(Int32(level))?.pointee { pill.show("flag.fill", Theme.good, "\(level + 1). \(String(cString: info.title))", String(cString: info.goal), progress: CGFloat(sand_level_progress(world.sim))) }
        for slot in 0 ..< Int(LEVEL_TOOLS) { palette.setRemaining(slot, Int(sand_level_left(world.sim, Int32(slot)))) }
        guard !won, let level, sand_level_won(world.sim), presentedViewController == nil else { return }
        won = true; Progress.beaten.insert(level); feedback.won()
        let last = level + 1 >= Int(sand_level_count())
        let next = last ? [] : [CardView.Row(title: "Next level", icon: "arrow.right", style: .main) { [weak self] in self?.play(level + 1) }]
        CardView(title: last ? "That's the whole campaign" : "Solved!", rows: next + [CardView.Row(title: "Keep watching", icon: "eye.fill") {}, CardView.Row(title: "Back to sandbox", icon: "house.fill") { [weak self] in self?.leaveLevel() }]).show(in: view)
    }

    // MARK: demo scenes for the screenshots CI takes

    #if DEBUG
    private func startDemo(_ name: String, _ w: World) {
        let W = Int32(w.width), H = Int32(w.height), s = w.sim
        func fill(_ x0: Int32, _ y0: Int32, _ x1: Int32, _ y1: Int32, _ t: Int) { for _ in 0 ..< 14 { for y in y0 ... y1 { sand_paint(s, x0, y, x1, y, 0, Int32(t)) } } }
        if name.hasPrefix("level"), let n = Int(name.dropFirst(5)) { play(n - 1); return }
        if name == "town" || name == "menu" {
            for k in 0 ..< 8 { sand_paint(s, W / 2 - 40 + Int32(k) * 10, H - 12, W / 2 - 40 + Int32(k) * 10, H - 12, 0, Int32(T_FOLK)) }
            for t in 0 ..< 16000 {
                if t % 120 == 0 { let x = Int32.random(in: 15 ... W - 15), m = [M_BRICK, M_SAND, M_STONE, M_GLASS][t / 120 % 4]; for _ in 0 ..< 6 { sand_paint(s, x - 8, H - 60, x + 8, H - 60, 5, Int32(m)) } }
                sand_step(s)
            }
            if name == "menu" { DispatchQueue.main.asyncAfter(deadline: .now() + 1) { self.showMenu() } }
            return
        }
        for k in 0 ..< H / 3 { fill(W / 2 - k * 3 / 4, H * 2 / 3 + k, W / 2 + k * 3 / 4, H * 2 / 3 + k, M_STONE) }
        fill(0, H - H / 8, W - 1, H - 1, M_WATER)
        fill(4, H / 3, W / 3, H / 3 + 8, M_BRICK); fill(8, H / 3 - 30, W / 3 - 4, H / 3 - 1, M_SAND)
        for _ in 0 ..< 240 { sand_paint(s, W / 2, H / 2, W / 2, H / 2 + 6, 5, Int32(M_LAVA)); sand_step(s) }
        if name == "vortex" { sand_paint(s, W / 3, H / 3, W / 3, H / 3, 0, Int32(T_VORTEX)); for _ in 0 ..< 150 { sand_step(s) } }
        if name == "thermal" { thermal = true; refreshBar() }
        if name == "nuke" { sand_paint(s, W / 2, H / 2, W / 2, H / 2, 0, Int32(T_NUKE)); for _ in 0 ..< 60 { sand_step(s) }; paused = true; refreshBar() }
        if name == "lists" { DispatchQueue.main.asyncAfter(deadline: .now() + 1) { self.showLevels() } }
    }
    #endif
}

/// Metal view that reports touches and keeps hold of the live ones, so a finger held still keeps pouring.
final class TouchCanvas: MTKView {
    var onBegan: ((UITouch) -> Void)?, onEnded: ((UITouch) -> Void)?
    var live: [ObjectIdentifier: UITouch] = [:]
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { onBegan?($0) } }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { live[ObjectIdentifier($0)] = nil; onEnded?($0) } }
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touchesEnded(touches, with: event) }
}
