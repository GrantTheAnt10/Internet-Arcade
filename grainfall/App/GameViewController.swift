import CoreMotion
import MetalKit
import UniformTypeIdentifiers

final class GameViewController: UIViewController, MTKViewDelegate, UIDocumentPickerDelegate {
    private static let brushes = [0, 1, 3, 6, 11]

    private let canvas = TouchCanvas()
    private let palette = Palette(), bar = UIStackView()
    private let goalLabel = UILabel(), goalBar = UIProgressView(progressViewStyle: .bar)
    private var renderer: Renderer?
    private let feedback = Feedback()
    private let motion = CMMotionManager()

    private var sandbox: World?, puzzle: World?         // the sandbox waits untouched while a level is played
    private var world: World? { puzzle ?? sandbox }
    private var level: Int?
    private var undo: [Data] = [], pendingImport: URL?
    private var strokes: [ObjectIdentifier: CGPoint] = [:]
    private var paused = false, thermal = false, brush = 2, gravity: Int32 = 0, won = false, holdTicks = 0
    private var tilt = UserDefaults.standard.object(forKey: "tilt") as? Bool ?? true
    private var clock = 0.0, owed = 0.0

    private lazy var menuButton = iconButton("line.3.horizontal", "Menu")
    private lazy var campaignButton = iconButton("flag.checkered", "Campaign", fallback: "flag.fill") { $0.showLevels() }
    private lazy var undoButton = iconButton("arrow.uturn.backward", "Undo") { $0.undoStroke() }
    private lazy var pauseButton = iconButton("pause.fill", "Pause") { $0.paused.toggle(); $0.refreshBar() }
    private lazy var stepButton = iconButton("forward.frame.fill", "Step one frame") { if let w = $0.world { sand_step(w.sim) } }
    private lazy var thermalButton = iconButton("thermometer", "Thermal vision") { $0.thermal.toggle(); $0.refreshBar() }
    private lazy var tiltButton = iconButton("iphone.gen3.radiowaves.left.and.right", "Tilt gravity", fallback: "rotate.right") { $0.toggleTilt() }
    private lazy var brushButton = iconButton("circle.fill", "Brush size")
    private lazy var clearButton = iconButton("trash", "Clear") { $0.clear() }
    private lazy var restartButton = iconButton("arrow.counterclockwise", "Restart level") { if let l = $0.level { $0.play(l) } }
    private lazy var hintButton = iconButton("lightbulb", "Hint") { $0.showHint() }

    // MARK: setup

    override func viewDidLoad() {
        super.viewDidLoad()
        view.backgroundColor = UIColor(red: 0.075, green: 0.075, blue: 0.105, alpha: 1)
        renderer = Renderer(view: canvas)
        canvas.delegate = self
        canvas.preferredFramesPerSecond = 60
        canvas.isMultipleTouchEnabled = true
        canvas.onBegan = { [unowned self] in began($0) }
        canvas.onEnded = { [unowned self] in ended($0) }
        goalLabel.font = .systemFont(ofSize: 14, weight: .semibold); goalLabel.textAlignment = .center; goalLabel.textColor = .white
        goalLabel.adjustsFontSizeToFitWidth = true; goalLabel.minimumScaleFactor = 0.6
        goalBar.progressTintColor = .systemGreen; goalBar.trackTintColor = UIColor(white: 1, alpha: 0.12)
        bar.distribution = .fillEqually
        for v in [canvas, palette, bar, goalLabel, goalBar] as [UIView] { view.addSubview(v) }
        menuButton.showsMenuAsPrimaryAction = true
        brushButton.showsMenuAsPrimaryAction = true
        palette.show(Palette.sandbox, eraser: true)
        refreshBar()
        motion.deviceMotionUpdateInterval = 1.0 / 20
        if tilt { motion.startDeviceMotionUpdates() }
    }

    override func viewDidLayoutSubviews() {
        super.viewDidLayoutSubviews()
        let safe = view.safeAreaInsets, w = view.bounds.width, h = view.bounds.height
        let paletteTop = h - max(safe.bottom, 8) - Palette.cell.height * 2 - 8
        bar.frame = CGRect(x: 6, y: safe.top, width: w - 12, height: 44)
        palette.frame = CGRect(x: 0, y: paletteTop, width: w, height: h - paletteTop)
        let goals: CGFloat = level == nil ? 0 : 34
        goalLabel.frame = CGRect(x: 12, y: bar.frame.maxY, width: w - 24, height: 24)
        goalBar.frame = CGRect(x: 24, y: bar.frame.maxY + 27, width: w - 48, height: 4)
        goalLabel.isHidden = level == nil; goalBar.isHidden = level == nil
        let top = bar.frame.maxY + goals
        canvas.frame = CGRect(x: 0, y: top, width: w, height: paletteTop - top)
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
        if level != nil { updateGoal(world) }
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
        sand_paint(world.sim, a.x, a.y, b.x, b.y, Int32(Self.brushes[brush]), Int32(palette.tool))
    }
    private func paint(_ world: World) {
        holdTicks += 1
        for (id, last) in strokes {
            guard let touch = canvas.live[id] else { continue }
            let p = touch.location(in: canvas), a = cell(at: last, world), b = cell(at: p, world)
            strokes[id] = p
            if palette.tool < T_LIGHTNING { sand_paint(world.sim, a.x, a.y, b.x, b.y, Int32(Self.brushes[brush]), Int32(palette.tool)) }
            else if palette.tool == T_LIGHTNING, level == nil, holdTicks % 9 == 0 { sand_paint(world.sim, b.x, b.y, b.x, b.y, 0, Int32(T_LIGHTNING)) }
        }
    }
    private func undoStroke() { if let data = undo.popLast() { sandbox?.restore(data) }; undoButton.isEnabled = !undo.isEmpty }
    private func clear() { guard let sandbox else { return }; undo.append(sandbox.snapshot()); if undo.count > 12 { undo.removeFirst() }; undoButton.isEnabled = true; sand_clear(sandbox.sim) }

    // MARK: top bar and menu

    private func iconButton(_ symbol: String, _ label: String, fallback: String? = nil, _ action: ((GameViewController) -> Void)? = nil) -> UIButton {
        let b = UIButton(type: .system)
        b.setImage(UIImage(systemName: symbol) ?? fallback.flatMap { UIImage(systemName: $0) }, for: .normal)
        b.tintColor = UIColor(white: 0.86, alpha: 1); b.accessibilityLabel = label
        if let action { b.addAction(UIAction { [weak self] _ in if let self { action(self) } }, for: .touchUpInside) }
        return b
    }
    private func refreshBar() {
        let wanted = level == nil ? [menuButton, campaignButton, undoButton, clearButton, brushButton, pauseButton] + (paused ? [stepButton] : []) + [thermalButton, tiltButton]
                                  : [menuButton, restartButton, hintButton, brushButton, pauseButton, thermalButton]
        if bar.arrangedSubviews != wanted { bar.arrangedSubviews.forEach { $0.removeFromSuperview() }; wanted.forEach(bar.addArrangedSubview) }
        let on = UIColor.systemYellow, off = UIColor(white: 0.86, alpha: 1)
        pauseButton.setImage(UIImage(systemName: paused ? "play.fill" : "pause.fill"), for: .normal); pauseButton.tintColor = paused ? on : off
        thermalButton.tintColor = thermal ? on : off; tiltButton.tintColor = tilt ? on : off
        undoButton.isEnabled = !undo.isEmpty
        brushButton.setImage(UIImage(systemName: "circle.fill", withConfiguration: UIImage.SymbolConfiguration(pointSize: CGFloat(5 + brush * 4))), for: .normal)
        brushButton.menu = UIMenu(title: "Brush size", children: ["Dot", "Small", "Medium", "Large", "Huge"].enumerated().map { i, name in
            UIAction(title: name, state: i == brush ? .on : .off) { [weak self] _ in self?.brush = i; self?.refreshBar() }
        })
        func item(_ title: String, _ icon: String, _ f: @escaping (GameViewController) -> Void) -> UIAction { UIAction(title: title, image: UIImage(systemName: icon)) { [weak self] _ in if let self { f(self) } } }
        let sound = item(Feedback.muted ? "Turn sound on" : "Turn sound off", Feedback.muted ? "speaker.wave.2" : "speaker.slash") { Feedback.muted.toggle(); $0.refreshBar() }
        menuButton.menu = UIMenu(children: level == nil
            ? [item("Campaign", "flag.checkered") { $0.showLevels() }, item("Save scene", "square.and.arrow.down") { $0.saveScene() }, item("My scenes", "square.stack") { $0.showScenes() }, sound]
            : [item("Back to sandbox", "xmark") { $0.leaveLevel() }, item("All levels", "flag.checkered") { $0.showLevels() }, sound])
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
        if entering { palette.show([info.tools.0, info.tools.1, info.tools.2].map(Int.init).filter { $0 != 0 }, eraser: false) }
        goalLabel.text = String(cString: info.goal)
        refreshBar(); view.setNeedsLayout()
    }
    private func leaveLevel() {
        level = nil; puzzle = nil; strokes.removeAll(); paused = false; goalLabel.text = nil
        palette.show(Palette.sandbox, eraser: true); refreshBar(); view.setNeedsLayout()
    }
    private func showHint() { if let l = level, let info = sand_level_info(Int32(l))?.pointee { alert(String(cString: info.title), String(cString: info.hint)) } }
    private func updateGoal(_ world: World) {
        goalBar.progress = sand_level_progress(world.sim)
        for slot in 0 ..< Int(LEVEL_TOOLS) { palette.setRemaining(slot, Int(sand_level_left(world.sim, Int32(slot)))) }
        guard !won, let level, sand_level_won(world.sim), presentedViewController == nil else { return }
        won = true; Progress.beaten.insert(level); feedback.won()
        let last = level + 1 >= Int(sand_level_count())
        let a = UIAlertController(title: last ? "That's the whole campaign" : "Solved", message: nil, preferredStyle: .alert)
        if !last { let next = UIAlertAction(title: "Next level", style: .default) { [weak self] _ in self?.play(level + 1) }; a.addAction(next); a.preferredAction = next }
        a.addAction(UIAlertAction(title: "Keep watching", style: .cancel))
        a.addAction(UIAlertAction(title: "Back to sandbox", style: .default) { [weak self] _ in self?.leaveLevel() })
        present(a, animated: true)
    }

    // MARK: demo scenes for the screenshots CI takes

    #if DEBUG
    private func startDemo(_ name: String, _ w: World) {
        let W = Int32(w.width), H = Int32(w.height), s = w.sim
        func fill(_ x0: Int32, _ y0: Int32, _ x1: Int32, _ y1: Int32, _ t: Int) { for _ in 0 ..< 14 { for y in y0 ... y1 { sand_paint(s, x0, y, x1, y, 0, Int32(t)) } } }
        if name.hasPrefix("level"), let n = Int(name.dropFirst(5)) { play(n - 1); return }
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
