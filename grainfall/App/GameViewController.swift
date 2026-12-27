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
    private var paused = false, thermal = false, gravity: Int32 = 0, won = false
    private var wonFirst = false, cardDue = false       // the solved card waits until no other card or sheet is in the way
    private var beforeStroke: Data?                     // kept for undo once the stroke has changed something
    private var peaceful = UserDefaults.standard.bool(forKey: "peaceful")
    /// How thickly the brush pours: 0 a sprinkle, 1 normal, 2 solid.
    private var sky = UserDefaults.standard.integer(forKey: "sky")      // see sand_set_sky
    private var flow = UserDefaults.standard.object(forKey: "flow") as? Int ?? 1
    private var tilt = UserDefaults.standard.object(forKey: "tilt") as? Bool ?? true

    // Time. Fingers live on a steady 60 ticks a second; the world is owed steps at whatever speed the slider says.
    private static let budget = 0.009               // seconds of simulation a frame, so 50x never freezes the controls
    private var clock = 0.0, fingerTime = 0.0, owed = 0.0
    private var meterTime = 0.0, meterSteps = 0.0, meter: Double?
    private var speed: Double { palette.time.speed }
    private var sandboxPaused = false
    private var sandboxSpeed: Double?               // kept while a level is played, which starts at normal speed

    // Fingers. One draws, two move the camera. A stroke waits a moment for a possible second finger before it leaves anything behind.
    private enum Grip { case none, waiting, drawing, camera, spent }
    private var fingers: [UITouch] = [], grip = Grip.none, start = CGPoint.zero, last = CGPoint.zero, holdTicks = 0
    private var pinch = (anchor: CGPoint.zero, spread: CGFloat(1), zoom: CGFloat(1))
    private(set) var camera = Camera()

    private var watched: Int32?, chasing = false, goneAt = 0.0, saidCalm = -100.0
    private let ring = UIView(), news = NewsTicker()
    private lazy var person: PersonCard = PersonCard(follow: { [unowned self] in chasing.toggle(); person.following = chasing }, close: { [unowned self] in stopWatching() })
    /// Shown while a person or a UFO is under the player's control.
    private lazy var pad: Pad = Pad { [unowned self] in if let sandbox { sand_drive_end(sandbox.sim) } }
    private var driving = 0, drivenName = "", driven: Int32 = 0, zooming = false, undid = false
    private lazy var wholeButton = RoundButton("arrow.down.right.and.arrow.up.left", "Show the whole world") { [unowned self] in stopChasing(); camera = Camera() }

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
        palette.time.onChange = { [unowned self] in owed = 0; meter = nil; meterTime = 0; meterSteps = 0 }
        pill.onTap = { [unowned self] in showClans() }
        ring.isUserInteractionEnabled = false; ring.isHidden = true; ring.layer.borderWidth = 2.5; canvas.addSubview(ring)
        canvas.layer.cornerRadius = 14; canvas.layer.cornerCurve = .continuous; canvas.clipsToBounds = true
        for v in [canvas, palette, pill, news, pad, person, wholeButton] as [UIView] { view.addSubview(v) }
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
        let size = WorldSize(rawValue: UserDefaults.standard.object(forKey: "size") as? Int ?? -1), grid = (size ?? .medium).grid(in: canvas.bounds.size)
        let w = World(width: grid.w, height: grid.h)
        install(w)
        #if DEBUG
        if let demo = UserDefaults.standard.string(forKey: "demo") { startDemo(demo, w); return }
        #endif
        if let data = SceneStore.loadCurrent(), load(data), size == nil, let old = sandbox, w !== old {
            // The first start since sizes exist: the old world moves to the bigger grains if all of it fits.
            if w.restore(data), !w.isMissing(partOf: old) { install(w) } else { news.push("plus.magnifyingglass", Theme.accent, "Pinch to zoom in, or pick a World size in the menu for bigger grains") }
        }
        if size == nil { UserDefaults.standard.set(WorldSize.medium.rawValue, forKey: "size") }
        if let url = pendingImport { pendingImport = nil; importScene(from: url) }
    }
    /// Every new sandbox comes through here, whether from the menu, a file or undo.
    private func install(_ w: World) { sand_set_gravity(w.sim, gravity); sand_set_peaceful(w.sim, peaceful); sand_set_flow(w.sim, Int32(flow)); sand_set_sky(w.sim, Int32(sky)); sandbox = w; freshView() }
    /// The world on screen is another one now.
    private func freshView() { forgetDriver(); camera = Camera(); grip = fingers.isEmpty ? .none : .spent; stopWatching(); news.clear(); statusTicks = 0; owed = 0 }
    /// Puts a snapshot in the sandbox, at the size it was taken if that is a sensible one.
    private func load(_ data: Data) -> Bool {
        guard let sandbox else { return false }
        if let size = World.size(of: data), size != (sandbox.width, sandbox.height) {
            let w = World(width: size.w, height: size.h)
            guard w.restore(data) else { return false }
            install(w); return true
        }
        guard sandbox.restore(data) else { return false }
        forgetDriver(); stopWatching(); return true
    }

    override var prefersStatusBarHidden: Bool { true }
    override var prefersHomeIndicatorAutoHidden: Bool { true }
    override var preferredScreenEdgesDeferringSystemGestures: UIRectEdge { .bottom }
    override var supportedInterfaceOrientations: UIInterfaceOrientationMask { .portrait }

    // MARK: frame loop

    func mtkView(_ view: MTKView, drawableSizeWillChange size: CGSize) {}
    func draw(in view: MTKView) {
        guard let world else { return }
        let now = CACurrentMediaTime(), real = now - clock, passed = min(max(0, real), 2.5 / 60); clock = now
        readTilt()
        // A little slack, so display jitter does not cause a double step.
        fingerTime += passed
        while fingerTime > 0.8 / 60 { fingerTime -= 1.0 / 60; touch(world) }
        if grip == .camera { moveCamera(world) }
        if driving != 0 { let d = pad.direction; sand_drive(world.sim, Float(d.dx), Float(d.dy), pad.held) }
        advance(world, by: passed, since: now, real: real)
        let events = sand_take_events(world.sim)
        feedback.handle(events, speed: speed)
        updateStatus(world); updateDriver(world); updatePeople(world, now)
        renderer?.draw(world, in: canvas, camera: camera, thermal: thermal, rattle: paused ? 0 : min(1, speed))
    }
    private func advance(_ world: World, by passed: Double, since: Double, real: Double) {
        guard !paused else { owed = 0; meterTime = 0; meterSteps = 0; return }
        if real > 0.2 { meterTime = 0; meterSteps = 0 }         // a hiccup says nothing about how fast the world can run
        owed += passed * 60 * speed
        while owed > 0.8 {
            sand_step(world.sim); owed -= 1; meterSteps += 1
            if CACurrentMediaTime() - since > GameViewController.budget { owed = min(owed, 0); break }      // what did not fit is dropped, or it would pile up
        }
        meterTime += real > 0.2 ? 0 : real
        guard meterTime > 0.5 else { return }
        let sample = meterSteps / 60 / meterTime; meterTime = 0; meterSteps = 0
        let smooth = meter.map { $0 * 0.6 + sample * 0.4 } ?? sample; meter = smooth
        let slow = speed >= 1 && smooth < speed * (palette.time.real == nil ? 0.85 : 0.93)
        palette.time.real = slow ? smooth : nil
    }

    /// Watching a town grow is not idling, so the screen only goes dark on a paused game.
    private func stayAwake() { UIApplication.shared.isIdleTimerDisabled = !canvas.isPaused && !paused }
    func setActive(_ on: Bool) { canvas.isPaused = !on; stayAwake(); clock = CACurrentMediaTime(); owed = 0; fingerTime = 0; meterTime = 0; meterSteps = 0; if !on { fingers = []; grip = .none } }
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

    // MARK: fingers

    private func cell(at p: CGPoint, _ world: World) -> (x: Int32, y: Int32) {
        let r = camera.frame(world, in: canvas.bounds.size)
        return (Int32(((p.x - r.minX) / r.width * CGFloat(world.width)).rounded(.down)), Int32(((p.y - r.minY) / r.height * CGFloat(world.height)).rounded(.down)))
    }
    private func began(_ finger: UITouch) {
        fingers.append(finger)
        if fingers.count == 1 { start = finger.location(in: canvas); last = start; holdTicks = 0; grip = .waiting } else if fingers.count == 2 { grip = .camera; stopChasing(); startPinch() }
    }
    private func ended(_ finger: UITouch) {
        guard let i = fingers.firstIndex(of: finger) else { return }
        fingers.remove(at: i)
        if finger.phase == .ended, let world {              // quick taps and flicks are not lost
            if grip == .waiting { beginStroke(world); draw(to: finger.location(in: canvas), world) } else if grip == .drawing { draw(to: finger.location(in: canvas), world) }
        }
        if fingers.isEmpty { grip = .none; beforeStroke = nil } else if grip == .camera, fingers.count >= 2 { startPinch() } else { grip = .spent }
    }
    /// 60 times a second, whatever the speed of the world.
    private func touch(_ world: World) {
        guard grip == .waiting || grip == .drawing, let finger = fingers.first else { return }
        let p = finger.location(in: canvas)
        holdTicks += 1
        if grip == .waiting {
            guard holdTicks > 4 || hypot(p.x - start.x, p.y - start.y) > 4 else { return }
            beginStroke(world); grip = .drawing
        }
        draw(to: p, world)
        guard level == nil || palette.tool == T_FOLK, holdTicks > 0 else { return }
        switch palette.tool {
        case T_LIGHTNING where holdTicks % 9 == 0, T_FOLK where holdTicks % 12 == 0, T_RAGE where holdTicks % 12 == 0, T_PEACE where holdTicks % 12 == 0: use(at: p, world)
        default: break
        }
    }
    private func beginStroke(_ world: World) {
        holdTicks = 0
        if palette.tool == Palette.inspect { if driving == 0 { inspect(at: start, world) }; return }
        // A finger that slips off the pad must not swap the one being steered for another.
        if (driving == DRIVE_UFO && palette.tool == T_PILOT) || (driving == DRIVE_PERSON && palette.tool == T_PLAY) { return }
        beforeStroke = level == nil ? world.snapshot() : nil
        if Palette.isBrush(palette.tool) { changed() } else { use(at: start, world) }
    }
    /// A stroke that did nothing is nothing to undo.
    private func changed() { if let data = beforeStroke { beforeStroke = nil; remember(data) } }
    private func use(at p: CGPoint, _ world: World) {
        let c = cell(at: p, world), now = CACurrentMediaTime()
        let done = sand_paint(world.sim, c.x, c.y, c.x, c.y, 0, Int32(palette.tool))
        if palette.tool == T_PLAY, done == 0, now - saidCalm > 3 { saidCalm = now; news.push("gamecontroller.fill", Theme.accent, "Tap a person to become them") }
        if palette.tool == T_RAGE, peaceful, level == nil, now - saidCalm > 6 { saidCalm = now; news.push("heart.fill", Theme.good, "Wars are off. Turn them on in the menu") }
        if done != 0 { changed() }
    }
    private func draw(to p: CGPoint, _ world: World) {
        if Palette.isBrush(palette.tool) {
            let a = cell(at: last, world), b = cell(at: p, world)
            sand_paint(world.sim, a.x, a.y, b.x, b.y, Int32(palette.brush.radius), Int32(palette.tool))
        }
        last = p
    }

    private var twoFingers: (middle: CGPoint, spread: CGFloat) {
        let a = fingers[0].location(in: canvas), b = fingers[1].location(in: canvas)
        return (CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2), max(24, hypot(a.x - b.x, a.y - b.y)))
    }
    private func startPinch() {
        guard let world else { return }
        let f = camera.frame(world, in: canvas.bounds.size), t = twoFingers
        pinch = (CGPoint(x: (t.middle.x - f.minX) / f.width, y: (t.middle.y - f.minY) / f.height), t.spread, camera.zoom)
    }
    private func moveCamera(_ world: World) {
        let t = twoFingers
        camera.place(pinch.anchor, under: t.middle, zoom: pinch.zoom * t.spread / pinch.spread, world, in: canvas.bounds.size)
    }

    private func remember(_ data: Data) { undo.append(data); if undo.count > 12 { undo.removeFirst() }; undoButton.isEnabled = true }
    /// Whoever is under control stays that way, if they are still about.
    private func undoStroke() {
        var d = SandDriver()
        let kind = sandbox.map { Int(sand_driver($0.sim, &d)) } ?? DRIVE_NOTHING, key = sandbox.map { sand_driver_key($0.sim) } ?? 0
        if let data = undo.popLast(), load(data), kind != DRIVE_NOTHING, let s = sandbox?.sim {
            let x = Int32(d.x), y = Int32(d.y)
            undid = kind == DRIVE_UFO ? sand_paint(s, x, y, x, y, 0, Int32(T_PILOT)) != 0 : sand_drive_again(s, key)
        }
        undoButton.isEnabled = !undo.isEmpty
    }
    private func clear() { guard let sandbox else { return }; remember(sandbox.snapshot()); sand_clear(sandbox.sim); forgetDriver(); stopWatching() }

    // MARK: being somebody

    /// The engine decides who is under control, this follows along: the pad, and a camera that keeps them in the middle.
    private func forgetDriver() { driving = 0; driven = 0; pad.hide() }
    private func updateDriver(_ world: World) {
        var d = SandDriver()
        let kind = Int(sand_driver(world.sim, &d)), view = canvas.bounds.size
        if kind == DRIVE_NOTHING {
            if driving == DRIVE_PERSON, sand_person(world.sim, driven, nil) == false { news.push("heart.slash.fill", Theme.bad, "\(drivenName) is gone") }
            if driving != 0 { driving = 0; pad.hide() }
            return
        }
        if kind != driving || d.id != driven {
            zooming = !undid; undid = false; driving = kind; driven = d.id; stopWatching(); drivenName = "UFO"
            if kind == DRIVE_PERSON { var p = SandPerson(); if sand_person(world.sim, d.id, &p) { drivenName = text(p.name) } }
            if palette.time.speed > 2 { palette.time.set(1) }       // nobody can steer at 50x
        }
        var title = drivenName
        if d.cargo > 0 { title += kind == DRIVE_UFO ? ", \(d.cargo) aboard" : ", \(d.cargo) \(text(d.load))" }
        pad.show(d, title: title)
        guard grip != .camera else { zooming = false; return }
        let spot = CGPoint(x: (CGFloat(d.x) + 0.5) / CGFloat(world.width), y: (CGFloat(d.y) + 0.5) / CGFloat(world.height)), f = camera.frame(world, in: view), ease: CGFloat = 0.14
        let at = CGPoint(x: f.minX + spot.x * f.width, y: f.minY + spot.y * f.height), wanted: CGFloat = kind == DRIVE_UFO ? 1.8 : 3
        if camera.zoom >= wanted - 0.05 { zooming = false }
        let closer = zooming ? camera.zoom + max(0.055, (wanted - camera.zoom) * 0.1) : camera.zoom
        camera.place(spot, under: CGPoint(x: at.x + (view.width / 2 - at.x) * ease, y: at.y + (view.height / 2 - at.y) * ease), zoom: closer, world, in: view)
    }

    // MARK: people

    private func inspect(at p: CGPoint, _ world: World) {
        let c = cell(at: p, world), perCell = camera.frame(world, in: canvas.bounds.size).width / CGFloat(world.width)
        let id = sand_person_near(world.sim, c.x, c.y, Int32(max(2, (22 / perCell).rounded())))
        guard id != 0 else { stopWatching(); return }
        if id != watched { stopChasing() }
        watched = id; statusTicks = 0; UISelectionFeedbackGenerator().selectionChanged()
    }
    private func stopChasing() { chasing = false; person.following = false }
    private func stopWatching() { watched = nil; ring.isHidden = true; person.isHidden = true; stopChasing() }

    /// The card, the ring around whoever it is about, and the news.
    private func updatePeople(_ world: World, _ now: Double) {
        let view = canvas.bounds.size
        if let id = watched {
            var p = SandPerson()
            if sand_person(world.sim, id, &p) {
                let spot = CGPoint(x: (CGFloat(p.x) + 0.5) / CGFloat(world.width), y: (CGFloat(p.y) + 0.5) / CGFloat(world.height))
                if chasing {        // glide there: closer, and with them moving towards the middle
                    let f = camera.frame(world, in: view), at = CGPoint(x: f.minX + spot.x * f.width, y: f.minY + spot.y * f.height), ease: CGFloat = 0.1
                    camera.place(spot, under: CGPoint(x: at.x + (view.width / 2 - at.x) * ease, y: at.y + (view.height / 2 - at.y) * ease),
                                 zoom: camera.zoom < 3.95 ? camera.zoom + max(0.055, (4 - camera.zoom) * ease) : camera.zoom, world, in: view)
                }
                let f = camera.frame(world, in: view), side = max(26, 13 * f.width / CGFloat(world.width))
                ring.bounds = CGRect(x: 0, y: 0, width: side, height: side); ring.layer.cornerRadius = side / 2
                ring.center = CGPoint(x: f.minX + spot.x * f.width, y: f.minY + spot.y * f.height)
                ring.layer.borderColor = Theme.clan(p.r, p.g, p.b).cgColor; ring.isHidden = false
                if statusTicks % 5 == 0 || person.isHidden { person.show(p); person.isHidden = false }
            } else { watched = nil; ring.isHidden = true; stopChasing(); person.showGone(); goneAt = now }
        } else if person.isGone, !person.isHidden, now - goneAt > 3.5 { person.isHidden = true }

        var item = SandNews()
        while sand_take_news(world.sim, &item) {
            if level != nil { continue }
            if Int(item.kind) == NEWS_WAR { feedback.war() }
            news.push(NewsTicker.icon(Int(item.kind)), Theme.clan(item.r, item.g, item.b), text(item.text), weight: NewsTicker.weight(Int(item.kind)))
        }
        news.tick(now)
        placeOverlays()
    }
    private func placeOverlays() {
        let c = canvas.frame, wide = min(c.width - 24, 380), tall = PersonCard.height
        // the card sits at the top and only moves down while the one it is about is behind it
        let low = !person.isHidden && !ring.isHidden && ring.center.y < tall + 30
        person.frame = CGRect(x: c.midX - wide / 2, y: low ? c.maxY - tall - 10 : c.minY + 10, width: wide, height: tall)
        let top = c.minY + 10 + (person.isHidden || low ? 0 : tall + 8)
        wholeButton.isHidden = camera.isWhole || driving != 0; wholeButton.frame = CGRect(x: c.maxX - 52, y: top, width: 40, height: 40)
        pad.frame = c
        news.place(x: c.midX, top: driving == 0 ? top : top + 52, room: c.width - 116)
    }
    private func showClans() {
        guard let world = sandbox, level == nil else { return }
        var list = [SandClan](repeating: SandClan(), count: Int(SAND_CLANS))
        let n = max(0, min(list.count, Int(sand_clans(world.sim, &list, Int32(SAND_CLANS)))))
        guard n > 0 else { return }
        let rows = list.prefix(n).map { c in (view: ClanRow(c, enemy: c.enemy >= 0 && Int(c.enemy) < n ? text(list[Int(c.enemy)].name) : nil) as UIView, height: ClanRow.height) }
        CardView(title: "Clans", panels: rows, rows: [CardView.Row(title: "Back to the world", icon: "checkmark", style: .main)]).show(in: view)
    }

    // MARK: top bar and menu

    private func refreshBar() {
        stayAwake()
        let left = level == nil ? [menuButton, undoButton] : [menuButton, restartButton]
        let right = level == nil ? [] : [hintButton], clock = [pauseButton] + (paused ? [stepButton] : [])
        if left != barLeft || right != barRight {
            (barLeft + barRight).forEach { $0.removeFromSuperview() }; (left + right).forEach(view.addSubview)
            barLeft = left; barRight = right; view.setNeedsLayout()
        }
        if palette.clock != clock { palette.clock = clock }
        let wanted = level == nil ? [tiltButton, thermalButton, clearButton] : [thermalButton]
        if palette.switches != wanted { palette.switches = wanted }
        pauseButton.setIcon(paused ? "play.fill" : "pause.fill"); pauseButton.isOn = paused; pauseButton.accessibilityLabel = paused ? "Play" : "Pause"
        thermalButton.isOn = thermal; tiltButton.isOn = tilt; undoButton.isEnabled = !undo.isEmpty
        if level != nil { pill.isEnabled = false }
        statusTicks = 0
    }
    private func showMenu() {
        let solved = Progress.beaten.count, total = Int(sand_level_count())
        let tiles = [
            CardView.Tile(title: "Sandbox", detail: "Do what you want", image: sandbox?.image(bottom: 150), chosen: level == nil) { [weak self] in if self?.level != nil { self?.leaveLevel() } },
            CardView.Tile(title: "Campaign", detail: "\(solved) of \(total) solved", image: LevelList.picture(level ?? 3), chosen: level != nil) { [weak self] in self?.showLevels() },
        ]
        let scenes = [CardView.Row(title: "Save scene", icon: "square.and.arrow.down.fill", half: true) { [weak self] in self?.saveScene() },
                      CardView.Row(title: "My scenes", icon: "square.stack.fill", half: true) { [weak self] in self?.showScenes() }]
        func sound() -> (title: String, icon: String) { Feedback.muted ? ("Sound is off", "speaker.slash.fill") : ("Sound is on", "speaker.wave.2.fill") }
        func wars() -> (title: String, icon: String) { peaceful ? ("Wars are off", "heart.fill") : ("Wars are on", "shield.fill") }
        let switches = [CardView.Row(title: sound().title, icon: sound().icon, half: true, toggle: { Feedback.muted.toggle(); return sound() }),
                        CardView.Row(title: wars().title, icon: wars().icon, half: true, toggle: { [weak self] in self?.togglePeace(); return wars() })]
        func pour() -> (title: String, icon: String) { [("Pour a sprinkle", "drop"), ("Pour normally", "drop.fill"), ("Pour it solid", "square.fill")][flow] }
        let pouring = CardView.Row(title: pour().title, icon: pour().icon, half: true, toggle: { [weak self] in self?.nextFlow(); return pour() })
        func hours() -> (title: String, icon: String) { [("Day and night", "sunset.fill"), ("Always day", "sun.max.fill"), ("Always night", "moon.stars.fill")][sky] }
        let skies = CardView.Row(title: hours().title, icon: hours().icon, half: true, toggle: { [weak self] in self?.nextSky(); return hours() })
        let sizes = WorldSize.allCases.map { size -> CardView.Choice in
            let grid = size.grid(in: canvas.bounds.size)
            return CardView.Choice(title: size.name, picture: { WorldSize.picture(size, $0) }, chosen: sandbox.map { grid == ($0.width, $0.height) } ?? false) { [weak self] in self?.resize(to: size) }
        }
        CardView(title: "Grainfall", tiles: tiles, choices: level == nil ? sizes : [], caption: "World size, and how big the grains look", rows: (level == nil ? scenes + [pouring, skies] : []) + switches).show(in: view)
    }
    private func togglePeace() {
        peaceful.toggle(); UserDefaults.standard.set(peaceful, forKey: "peaceful")
        for w in [sandbox, puzzle].compactMap({ $0 }) { sand_set_peaceful(w.sim, peaceful) }
    }
    private func nextSky() {
        sky = (sky + 1) % 3; UserDefaults.standard.set(sky, forKey: "sky")
        if let w = sandbox { sand_set_sky(w.sim, Int32(sky)) }
    }
    private func nextFlow() {
        flow = (flow + 1) % 3; UserDefaults.standard.set(flow, forKey: "flow")
        if let w = sandbox { sand_set_flow(w.sim, Int32(flow)) }
    }
    private func resize(to size: WorldSize, anyway: Bool = false) {
        guard let old = sandbox else { return }
        let grid = size.grid(in: canvas.bounds.size)
        guard grid != (old.width, old.height) else { return }
        let before = old.snapshot(), w = World(width: grid.w, height: grid.h)
        guard w.restore(before) else { return }
        if !anyway, w.isMissing(partOf: old) {
            CardView(title: "Not all of it fits", message: "\(size.name) has bigger grains and room for fewer of them, so what sticks out over the top or the sides would be cut off. Undo brings it back.",
                     rows: [CardView.Row(title: "Cut it to \(size.name)", icon: "scissors", style: .main) { [weak self] in self?.resize(to: size, anyway: true) }, CardView.Row(title: "Leave it as it is", icon: "xmark")]).show(in: view)
            return
        }
        remember(before); install(w); UserDefaults.standard.set(size.rawValue, forKey: "size")
    }
    /// The pill at the top, refreshed a few times a second.
    private func updateStatus(_ world: World) {
        if level != nil { updateGoal(world); return }
        statusTicks -= 1
        guard statusTicks < 0 else { return }
        statusTicks = 15
        let t = sand_town(world.sim)
        if pill.isEnabled != (t.people > 0) { pill.isEnabled = t.people > 0 }
        guard t.people > 0 else { pill.show("hourglass", Theme.accent, "Sandbox", "Add people, then feed them bricks"); return }
        let who = count(Int(t.people), "person", "people") + ", " + String(cString: sand_age_name(t.age)), several = t.clans > 1
        let homes = [several ? "\(t.clans) clans" : nil, t.houses > 0 ? count(Int(t.houses), "house") : nil, t.towers > 0 ? count(Int(t.towers), "tower") + (several ? "" : ", tallest \(t.tallest)") : nil].compactMap { $0 }.joined(separator: ", ")
        switch Int(t.status) {
        case TOWN_WAR: pill.show("shield.fill", Theme.bad, who, (t.wars > 1 ? "\(t.wars) wars" : "At war") + (homes.isEmpty ? "" : ", " + homes))
        case TOWN_HUNGRY: pill.show("cube.fill", Theme.warn, who, "Out of materials, pour some more")
        case TOWN_NO_ROOM: pill.show("exclamationmark.triangle.fill", Theme.warn, who, "Nowhere flat enough to build")
        case TOWN_FINISHED: pill.show("star.fill", Theme.accent, who, "City complete, \(homes)")
        case TOWN_BUILDING: pill.show("hammer.fill", Theme.accent, who, homes.isEmpty ? "Building their first home" : homes)
        default: pill.show("person.2.fill", Theme.good, who, homes.isEmpty ? "Settling in" : homes)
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
        guard let data, load(data) else { alert("Couldn't open that scene", "The file is damaged or isn't a Grainfall scene."); return }
        remember(before); refreshBar()
    }

    // MARK: campaign

    private func showLevels() { let list = LevelList(title: "Campaign"); list.onPick = { [weak self] in self?.play($0) }; sheet(list) }
    private func play(_ index: Int) {
        guard let info = sand_level_info(Int32(index))?.pointee else { return }
        let w = puzzle ?? World(width: Int(LEVEL_W), height: Int(LEVEL_H))
        let entering = level != index
        if entering { if level == nil { sandboxSpeed = speed; sandboxPaused = paused }; palette.time.set(1) }
        level = index; sand_set_peaceful(w.sim, peaceful); sand_level_start(w.sim, Int32(index)); if entering { freshView() }
        puzzle = w; won = false; cardDue = false; paused = false
        if entering { palette.show([info.tools.0, info.tools.1, info.tools.2].map(Int.init).filter { $0 != 0 }) }
        refreshBar(); view.setNeedsLayout()
    }
    private func leaveLevel() {
        level = nil; puzzle = nil; freshView(); paused = sandboxPaused; sandboxPaused = false
        if let v = sandboxSpeed { sandboxSpeed = nil; palette.time.set(v) }
        palette.show(nil); refreshBar(); view.setNeedsLayout()
    }
    private func showHint() { if let l = level, let info = sand_level_info(Int32(l))?.pointee { CardView(title: String(cString: info.title), message: String(cString: info.hint), rows: [CardView.Row(title: "Got it", icon: "checkmark", style: .main) {}]).show(in: view) } }
    private func updateGoal(_ world: World) {
        if let level, let info = sand_level_info(Int32(level))?.pointee { pill.show("flag.fill", Theme.good, "\(level + 1). \(String(cString: info.title))", String(cString: info.goal), progress: CGFloat(sand_level_progress(world.sim))) }
        for slot in 0 ..< Int(LEVEL_TOOLS) { palette.setRemaining(slot, Int(sand_level_left(world.sim, Int32(slot)))) }
        guard let level else { return }
        if !won, sand_level_won(world.sim) { won = true; cardDue = true; wonFirst = Progress.beaten.insert(level).inserted; feedback.won() }
        guard cardDue, presentedViewController == nil, !view.subviews.contains(where: { $0 is CardView }) else { return }
        cardDue = false
        let count = Int(sand_level_count()), beaten = Progress.beaten
        let unsolved = (1 ..< count).map { (level + $0) % count }.first { !beaten.contains($0) }      // from the start again after the last
        let following = wonFirst ? unsolved : level + 1 < count ? level + 1 : unsolved      // playing old levels again goes through them in order
        let next = following.map { n in [CardView.Row(title: "Next level", icon: "arrow.right", style: .main) { [weak self] in self?.play(n) }] } ?? []
        CardView(title: unsolved == nil && following == nil ? "That's the whole campaign" : "Solved!", rows: next + [CardView.Row(title: "Keep watching", icon: "eye.fill") {}, CardView.Row(title: "Back to sandbox", icon: "house.fill") { [weak self] in self?.leaveLevel() }]).show(in: view)
    }

    // MARK: demo scenes for the screenshots CI takes

    #if DEBUG
    private func startDemo(_ name: String, _ w: World) {
        let W = Int32(w.width), H = Int32(w.height), s = w.sim
        func fill(_ x0: Int32, _ y0: Int32, _ x1: Int32, _ y1: Int32, _ t: Int) { for _ in 0 ..< 14 { for y in y0 ... y1 { sand_paint(s, x0, y, x1, y, 0, Int32(t)) } } }
        if name.hasPrefix("level"), let n = Int(name.dropFirst(5)) { play(n - 1); return }
        let until = CACurrentMediaTime() + 5             // however slow the simulator is, launching has to finish
        func live(_ steps: Int, _ dropsEvery: Int) {
            for t in 0 ..< steps {
                if t % 64 == 0, CACurrentMediaTime() > until { return }
                if t % dropsEvery == 0 { let x = Int32.random(in: 12 ... W - 12), m = [M_BRICK, M_SAND, M_STONE, M_GLASS, M_METAL][t / dropsEvery % 5]; for _ in 0 ..< 6 { sand_paint(s, x - 8, H * 2 / 3, x + 8, H * 2 / 3, 4, Int32(m)) } }
                sand_step(s)
            }
        }
        if name == "war" || name == "future" {
            for x in [W / 7, W - W / 7] { for k in Int32(0) ..< 7 { sand_paint(s, x - 9 + k * 3, H - 12, x - 9 + k * 3, H - 12, 0, Int32(T_FOLK)) } }
            live(name == "war" ? 14000 : 60000, 110)
            if name == "war" { for k in Int32(1) ..< 8 { sand_paint(s, W * k / 8, H - 8, W * k / 8, H - 8, 0, Int32(T_RAGE)) }; for _ in 0 ..< 500 { sand_step(s) } }
            return
        }
        if name == "town" || name == "menu" || name == "zoom" {
            for k in 0 ..< 8 { sand_paint(s, W / 2 - 40 + Int32(k) * 10, H - 12, W / 2 - 40 + Int32(k) * 10, H - 12, 0, Int32(T_FOLK)) }
            for t in 0 ..< 16000 {
                if t % 120 == 0 { let x = Int32.random(in: 15 ... W - 15), m = [M_BRICK, M_SAND, M_STONE, M_GLASS][t / 120 % 4]; for _ in 0 ..< 6 { sand_paint(s, x - 8, H - 60, x + 8, H - 60, 5, Int32(m)) } }
                sand_step(s)
            }
            if name == "zoom" { camera.place(CGPoint(x: 0.5, y: 0.93), under: CGPoint(x: canvas.bounds.midX, y: canvas.bounds.midY), zoom: 4, w, in: canvas.bounds.size) }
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

/// Metal view that reports touches. The game holds on to them, so a finger held still keeps pouring.
final class TouchCanvas: MTKView {
    var onBegan: ((UITouch) -> Void)?, onEnded: ((UITouch) -> Void)?
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { onBegan?($0) } }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { touches.forEach { onEnded?($0) } }
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { touchesEnded(touches, with: event) }
}
