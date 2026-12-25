import UIKit

enum Theme {
    static func color(_ hex: UInt32, _ alpha: CGFloat = 1) -> UIColor {
        UIColor(red: CGFloat(hex >> 16 & 255) / 255, green: CGFloat(hex >> 8 & 255) / 255, blue: CGFloat(hex & 255) / 255, alpha: alpha)
    }
    static let back = color(0x0B0C16), panel = color(0x171A2B), raised = color(0x242841), line = color(0xFFFFFF, 0.09)
    static let text = color(0xF3F4FB), soft = color(0x9BA1BD), accent = color(0xFFC24B), ink = color(0x2A1C00)
    static let good = color(0x5EE08A), warn = color(0xFF9C5A), bad = color(0xFF6470)

    static func font(_ size: CGFloat, _ weight: UIFont.Weight = .semibold) -> UIFont {
        let f = UIFont.systemFont(ofSize: size, weight: weight)
        return f.fontDescriptor.withDesign(.rounded).map { UIFont(descriptor: $0, size: size) } ?? f
    }
    static func icon(_ name: String, _ size: CGFloat, fallback: String? = nil) -> UIImage? {
        let c = UIImage.SymbolConfiguration(pointSize: size, weight: .semibold)
        return UIImage(systemName: name, withConfiguration: c) ?? fallback.flatMap { UIImage(systemName: $0, withConfiguration: c) }
    }
    @MainActor static func label(_ size: CGFloat, _ weight: UIFont.Weight = .semibold, _ color: UIColor = Theme.text) -> UILabel {
        let l = UILabel(); l.font = font(size, weight); l.textColor = color; return l
    }
}

/// Round icon button. Lit in the accent colour while `isOn`.
final class RoundButton: UIControl {
    private let picture = UIImageView()
    var isOn = false { didSet { restyle() } }
    override var isEnabled: Bool { didSet { restyle() } }
    override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.6 : 1 } }

    init(_ symbol: String, _ label: String, fallback: String? = nil, _ action: @escaping () -> Void) {
        super.init(frame: .zero)
        picture.contentMode = .center; addSubview(picture)
        layer.cornerCurve = .continuous; layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        setIcon(symbol, fallback: fallback)
        addAction(UIAction { _ in action() }, for: .touchUpInside)
        isAccessibilityElement = true; accessibilityLabel = label; accessibilityTraits = .button
        restyle()
    }
    required init?(coder: NSCoder) { fatalError() }
    func setIcon(_ symbol: String, fallback: String? = nil) { picture.image = Theme.icon(symbol, 16, fallback: fallback) }
    private func restyle() {
        backgroundColor = isOn ? Theme.accent : Theme.raised
        picture.tintColor = isOn ? Theme.ink : Theme.text; picture.alpha = isEnabled ? 1 : 0.3
    }
    override func layoutSubviews() { super.layoutSubviews(); picture.frame = bounds; layer.cornerRadius = bounds.height / 2 }
}

/// Brush size: drag along a wedge that gets thicker, with the brush itself as the knob.
final class BrushSlider: UIControl {
    static let largest = 14
    var radius = 3 { didSet { setNeedsLayout(); accessibilityValue = "\(radius * 2 + 1) grains wide" } }
    private let track = CAShapeLayer(), knob = UIView()

    override init(frame: CGRect) {
        super.init(frame: frame)
        track.fillColor = Theme.color(0x3A4064).cgColor; layer.addSublayer(track)
        knob.backgroundColor = Theme.accent; knob.isUserInteractionEnabled = false; addSubview(knob)
        isAccessibilityElement = true; accessibilityLabel = "Brush size"; accessibilityTraits = .adjustable
        accessibilityValue = "7 grains wide"
    }
    required init?(coder: NSCoder) { fatalError() }
    override func layoutSubviews() {
        super.layoutSubviews()
        let h = bounds.height, w = bounds.width, p = UIBezierPath()
        p.move(to: CGPoint(x: 8, y: h / 2 - 1.5)); p.addLine(to: CGPoint(x: w - 13, y: h / 2 - 11))
        p.addLine(to: CGPoint(x: w - 6, y: h / 2 - 7)); p.addLine(to: CGPoint(x: w - 6, y: h / 2 + 7))
        p.addLine(to: CGPoint(x: w - 13, y: h / 2 + 11)); p.addLine(to: CGPoint(x: 8, y: h / 2 + 1.5)); p.close()
        track.path = p.cgPath
        let f = CGFloat(radius) / CGFloat(BrushSlider.largest), d = 10 + 18 * f, x = 14 + (w - 34) * f
        knob.frame = CGRect(x: x - d / 2, y: (h - d) / 2, width: d, height: d); knob.layer.cornerRadius = d / 2
    }
    private func follow(_ touch: UITouch) {
        let f = (touch.location(in: self).x - 14) / max(1, bounds.width - 34)
        let r = Int((min(1, max(0, f)) * CGFloat(BrushSlider.largest)).rounded())
        if r != radius { radius = r; UISelectionFeedbackGenerator().selectionChanged() }
    }
    override func beginTracking(_ touch: UITouch, with event: UIEvent?) -> Bool { follow(touch); return true }
    override func continueTracking(_ touch: UITouch, with event: UIEvent?) -> Bool { follow(touch); return true }
    override func accessibilityIncrement() { radius = min(BrushSlider.largest, radius + 1) }
    override func accessibilityDecrement() { radius = max(0, radius - 1) }
}

/// How fast time runs, from a tenth to fifty times the normal speed. Every step along the track multiplies it by the same amount.
final class TimeSlider: UIControl {
    static let slowest = 0.1, fastest = 50.0
    private static let stops = [0.1, 0.25, 0.5, 1, 2, 5, 10, 20, 50]
    private let slow = UIImageView(), fast = UIImageView(), track = UIView(), fill = UIView(), notch = UIView(), knob = UIView()
    private let value = Theme.label(16, .heavy), note = Theme.label(10, .bold, Theme.warn)
    private(set) var speed = 1.0
    private var secondTap: CGFloat?     // where a quick second touch landed: a double tap for normal speed, unless it turns into a drag
    /// What the phone manages, when that is clearly less than asked for.
    var real: Double? { didSet { if real != oldValue { restyle() } } }
    var onChange: (() -> Void)?

    override init(frame: CGRect) {
        super.init(frame: frame)
        for (v, n) in [(slow, "tortoise.fill"), (fast, "hare.fill")] { v.image = Theme.icon(n, 12); v.tintColor = Theme.soft; v.contentMode = .center; addSubview(v) }
        track.backgroundColor = Theme.color(0x3A4064); track.layer.cornerRadius = 3; fill.layer.cornerRadius = 3
        notch.backgroundColor = Theme.color(0x6A72A0); notch.layer.cornerRadius = 1.5; knob.backgroundColor = Theme.accent; fill.backgroundColor = Theme.accent
        for v in [track, notch, fill, knob] as [UIView] { v.isUserInteractionEnabled = false; addSubview(v) }
        for l in [value, note] { l.textAlignment = .center; l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.7; addSubview(l) }
        isAccessibilityElement = true; accessibilityLabel = "Speed of time"; accessibilityTraits = .adjustable; accessibilityHint = "Double-tap for normal speed"
        restyle()
    }
    required init?(coder: NSCoder) { fatalError() }

    static func name(_ v: Double) -> String { let fine: Double = v >= 9.95 ? 1 : v >= 1 ? 10 : 100; return String(format: "%gx", (v * fine).rounded() / fine) }
    private static func place(_ speed: Double) -> CGFloat { CGFloat(log(speed / slowest) / log(fastest / slowest)) }
    private static func speed(at f: CGFloat) -> Double {
        if abs(f - place(1)) < 0.035 { return 1 }
        let v = slowest * pow(fastest / slowest, Double(min(1, max(0, f)))), step = v < 1 ? 0.05 : v < 3 ? 0.1 : v < 10 ? 0.5 : 1
        return min(fastest, max(slowest, (v / step).rounded() * step))
    }
    func set(_ v: Double) {
        guard v != speed else { return }
        speed = v; real = nil; restyle(); onChange?()
    }
    private func restyle() {
        value.text = TimeSlider.name(speed); value.textColor = speed == 1 ? Theme.text : Theme.accent
        note.text = real.map { TimeSlider.name($0) + " real" }; note.isHidden = real == nil
        accessibilityValue = "\(TimeSlider.name(speed).dropLast()) times normal" + (real.map { ", the phone manages \(TimeSlider.name($0).dropLast())" } ?? "")
        setNeedsLayout()
    }
    private var rail: (x: CGFloat, width: CGFloat) { (33, max(1, bounds.width - 33 - 33 - 54)) }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = bounds.width, h = bounds.height, r = rail, at = r.x + r.width * TimeSlider.place(speed), one = r.x + r.width * TimeSlider.place(1)
        slow.frame = CGRect(x: 0, y: 0, width: 20, height: h); fast.frame = CGRect(x: r.x + r.width + 13, y: 0, width: 20, height: h)
        track.frame = CGRect(x: r.x - 4, y: h / 2 - 3, width: r.width + 8, height: 6)
        fill.frame = CGRect(x: min(at, one), y: h / 2 - 3, width: abs(at - one), height: 6)
        notch.frame = CGRect(x: one - 1.5, y: h / 2 - 8, width: 3, height: 16)
        knob.frame = CGRect(x: at - 11, y: h / 2 - 11, width: 22, height: 22); knob.layer.cornerRadius = 11
        value.frame = CGRect(x: w - 52, y: real == nil ? 0 : 1, width: 52, height: real == nil ? h : 20); note.frame = CGRect(x: w - 52, y: 21, width: 52, height: 13)
    }
    private func follow(_ touch: UITouch) {
        let r = rail, v = TimeSlider.speed(at: (touch.location(in: self).x - r.x) / r.width)
        if v == 1, speed != 1 { UIImpactFeedbackGenerator(style: .light).impactOccurred() }
        set(v)
    }
    private func reset() { if speed != 1 { UIImpactFeedbackGenerator(style: .light).impactOccurred(); set(1) } }
    override func beginTracking(_ touch: UITouch, with event: UIEvent?) -> Bool {
        if touch.location(in: self).x > bounds.width - 54 { reset(); return false }
        if touch.tapCount >= 2 { secondTap = touch.location(in: self).x } else { secondTap = nil; follow(touch) }
        return true
    }
    override func continueTracking(_ touch: UITouch, with event: UIEvent?) -> Bool {
        if let x = secondTap { guard abs(touch.location(in: self).x - x) > 6 else { return true }; secondTap = nil }
        follow(touch); return true
    }
    override func endTracking(_ touch: UITouch?, with event: UIEvent?) { if secondTap != nil { secondTap = nil; reset() } }
    override func cancelTracking(with event: UIEvent?) { secondTap = nil }
    override func accessibilityIncrement() { set(TimeSlider.stops.first { $0 > speed } ?? speed) }
    override func accessibilityDecrement() { set(TimeSlider.stops.last { $0 < speed } ?? speed) }
    override func accessibilityActivate() -> Bool { reset(); return true }
}

/// The pill at the top: which mode this is and how it is going.
final class StatusPill: UIControl {
    private let picture = UIImageView(), title = Theme.label(15, .bold), detail = Theme.label(11, .medium, Theme.soft), bar = UIView(), fill = UIView(), arrow = UIImageView()
    private var shown = "", progress: CGFloat?
    var onTap: (() -> Void)?
    /// Whether there is anything behind it to open.
    override var isEnabled: Bool { didSet { arrow.isHidden = !isEnabled; accessibilityTraits = isEnabled ? .button : []; setNeedsLayout() } }
    override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.6 : 1 } }

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = Theme.panel; layer.cornerCurve = .continuous; layer.cornerRadius = 20; layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        picture.contentMode = .center
        for l in [title, detail] { l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.7 }
        bar.backgroundColor = Theme.raised; bar.layer.cornerRadius = 1.5; fill.backgroundColor = Theme.good; fill.layer.cornerRadius = 1.5
        arrow.contentMode = .center; arrow.image = Theme.icon("chevron.right", 11); arrow.tintColor = Theme.soft
        for v in [picture, title, detail, bar, fill, arrow] as [UIView] { v.isUserInteractionEnabled = false; addSubview(v) }
        isAccessibilityElement = true
        addAction(UIAction { [weak self] _ in self?.onTap?() }, for: .touchUpInside)
    }
    required init?(coder: NSCoder) { fatalError() }
    func show(_ icon: String, _ tint: UIColor, _ top: String, _ bottom: String, progress p: CGFloat? = nil) {
        if progress != p { progress = p; setNeedsLayout() }
        let key = icon + top + bottom
        guard key != shown else { return }
        shown = key; picture.image = Theme.icon(icon, 17, fallback: "circle.fill"); picture.tintColor = tint
        title.text = top; detail.text = bottom; accessibilityLabel = top + ". " + bottom
    }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = bounds.width, h = bounds.height, lift: CGFloat = progress == nil ? 0 : 3, room = w - (isEnabled ? 67 : 55)
        picture.frame = CGRect(x: 8, y: 0, width: 30, height: h)
        title.frame = CGRect(x: 43, y: h / 2 - 17 - lift, width: room, height: 19)
        detail.frame = CGRect(x: 43, y: h / 2 + 1 - lift, width: room, height: 14); arrow.frame = CGRect(x: w - 25, y: 0, width: 16, height: h)
        bar.isHidden = progress == nil; fill.isHidden = progress == nil
        bar.frame = CGRect(x: 43, y: h - 8, width: w - 57, height: 3)
        fill.frame = CGRect(x: 43, y: h - 8, width: (w - 57) * min(1, max(0, progress ?? 0)), height: 3)
    }
}

/// A card over a dimmed game: the menu, the clans, hints and the end of a level.
final class CardView: UIView {
    enum Style { case plain, main, chosen }
    /// Two `half` rows in a row share a line. A row with a `toggle` keeps the card open and shows what the toggle returns.
    struct Row { var title: String, icon: String, style = Style.plain, half = false, action: () -> Void = {}, toggle: (() -> (title: String, icon: String))? = nil }
    struct Tile { var title: String, detail: String, image: UIImage?, chosen: Bool, action: () -> Void }
    /// A line of small tiles under a caption.
    struct Choice { var title: String, picture: (CGSize) -> UIView, chosen: Bool, action: () -> Void }

    private final class Button: UIControl {
        enum Shape { case row, tile, choice }
        let picture = UIImageView(), title = Theme.label(16), detail = Theme.label(12, .medium, Theme.soft), shape: Shape
        var view: UIView?
        init(_ shape: Shape) { self.shape = shape; super.init(frame: .zero); layer.cornerRadius = shape == .choice ? 13 : 16; layer.cornerCurve = .continuous; clipsToBounds = true; for v in [picture, title, detail] as [UIView] { addSubview(v) }; title.adjustsFontSizeToFitWidth = true; title.minimumScaleFactor = 0.7; isAccessibilityElement = true; accessibilityTraits = .button }
        required init?(coder: NSCoder) { fatalError() }
        override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.6 : 1 } }
        override func layoutSubviews() {
            super.layoutSubviews()
            let w = bounds.width, h = bounds.height
            switch shape {
            case .tile: picture.frame = CGRect(x: 0, y: 0, width: w, height: h - 54); title.frame = CGRect(x: 12, y: h - 48, width: w - 20, height: 21); detail.frame = CGRect(x: 12, y: h - 27, width: w - 20, height: 16)
            case .choice: title.frame = CGRect(x: 3, y: h - 22, width: w - 6, height: 18)
            case .row: picture.frame = CGRect(x: 10, y: 0, width: 30, height: h); title.frame = CGRect(x: 47, y: 0, width: w - 55, height: h)
            }
        }
        func say(_ text: String, _ icon: String) { picture.image = Theme.icon(icon, 17, fallback: "circle.fill"); title.text = text; accessibilityLabel = text }
        func mark() { layer.borderWidth = 2.5; layer.borderColor = Theme.accent.cgColor; accessibilityTraits = [.button, .selected] }
    }
    private static let choiceHeight: CGFloat = 78, tileHeight: CGFloat = 176
    private let card = UIView(), heading: UILabel, message = Theme.label(15, .regular, Theme.soft), caption = Theme.label(13, .bold, Theme.soft)
    private var tiles: [Button] = [], choices: [Button] = [], rows: [Button] = [], halves: [Bool] = [], panels: [(view: UIView, height: CGFloat)] = [], pictures: [(CGSize) -> UIView] = []

    init(title: String, message text: String? = nil, tiles: [Tile] = [], panels: [(view: UIView, height: CGFloat)] = [], choices: [Choice] = [], caption line: String = "", rows: [Row]) {
        heading = Theme.label(24, .heavy)
        super.init(frame: .zero)
        backgroundColor = Theme.color(0x05060C, 0.62)
        card.backgroundColor = Theme.panel; card.layer.cornerRadius = 28; card.layer.cornerCurve = .continuous; card.layer.borderWidth = 1; card.layer.borderColor = Theme.line.cgColor
        heading.text = title; heading.adjustsFontSizeToFitWidth = true; heading.minimumScaleFactor = 0.7; message.text = text; message.numberOfLines = 0; caption.text = line
        for v in [heading, message, caption] { card.addSubview(v) }
        addSubview(card); self.panels = panels; panels.forEach { card.addSubview($0.view) }
        self.tiles = tiles.map { t in
            let b = Button(.tile); b.backgroundColor = Theme.raised
            b.picture.image = t.image; b.picture.contentMode = .scaleAspectFill; b.picture.clipsToBounds = true; b.picture.layer.magnificationFilter = .nearest
            b.title.text = t.title; b.detail.text = t.detail; b.accessibilityLabel = t.title + ". " + t.detail
            if t.chosen { b.mark() }
            return add(b, t.action)
        }
        self.choices = choices.map { c in
            let b = Button(.choice); b.backgroundColor = Theme.raised
            b.title.text = c.title; b.title.font = Theme.font(12, .bold); b.title.textAlignment = .center; b.accessibilityLabel = line + ", " + c.title
            if c.chosen { b.mark(); b.title.textColor = Theme.accent }
            return add(b, c.action)
        }
        pictures = choices.map { $0.picture }
        halves = rows.map { $0.half }
        self.rows = rows.map { r in
            let b = Button(.row); b.backgroundColor = r.style == .main ? Theme.accent : Theme.raised; b.picture.contentMode = .center
            b.picture.tintColor = r.style == .main ? Theme.ink : Theme.accent; b.title.textColor = r.style == .main ? Theme.ink : Theme.text
            b.say(r.title, r.icon)
            guard let toggle = r.toggle else { return add(b, r.action) }
            b.addAction(UIAction { [weak b] _ in let now = toggle(); b?.say(now.title, now.icon) }, for: .touchUpInside); card.addSubview(b); return b
        }
        accessibilityViewIsModal = true
    }
    required init?(coder: NSCoder) { fatalError() }
    private func add(_ b: Button, _ action: @escaping () -> Void) -> Button {
        b.addAction(UIAction { [weak self] _ in self?.close(); action() }, for: .touchUpInside); card.addSubview(b); return b
    }
    func show(in host: UIView) {
        frame = host.bounds; host.addSubview(self); layoutIfNeeded()
        alpha = 0; card.transform = CGAffineTransform(scaleX: 0.92, y: 0.92)
        UIView.animate(withDuration: 0.32, delay: 0, usingSpringWithDamping: 0.78, initialSpringVelocity: 0, options: [.allowUserInteraction], animations: { self.alpha = 1; self.card.transform = .identity }, completion: nil)
    }
    func close() { UIView.animate(withDuration: 0.16, animations: { self.alpha = 0 }, completion: { _ in self.removeFromSuperview() }) }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { if let p = touches.first?.location(in: self), !card.frame.contains(p) { close() } }

    override func layoutSubviews() {
        super.layoutSubviews()
        let w = min(bounds.width - 36, 400), inner = w - 36; var y: CGFloat = 20
        heading.frame = CGRect(x: 20, y: y, width: inner, height: 30); y += 38
        if message.text != nil { let h = message.sizeThatFits(CGSize(width: inner, height: 400)).height; message.frame = CGRect(x: 20, y: y, width: inner, height: h); y += h + 12 }
        y += 4
        if !tiles.isEmpty {
            let each = (inner - 12 * CGFloat(tiles.count - 1)) / CGFloat(tiles.count)
            for (i, t) in tiles.enumerated() { t.frame = CGRect(x: 18 + CGFloat(i) * (each + 12), y: y, width: each, height: CardView.tileHeight) }
            y += CardView.tileHeight + 12
        }
        for p in panels { p.view.frame = CGRect(x: 18, y: y, width: inner, height: p.height); y += p.height + 8 }
        caption.isHidden = choices.isEmpty
        if !choices.isEmpty {
            caption.frame = CGRect(x: 20, y: y, width: inner, height: 18); y += 24
            let each = (inner - 8 * CGFloat(choices.count - 1)) / CGFloat(choices.count), box = CGSize(width: each, height: CardView.choiceHeight - 25)
            for (i, c) in choices.enumerated() {
                c.frame = CGRect(x: 18 + CGFloat(i) * (each + 8), y: y, width: each, height: CardView.choiceHeight)
                c.view?.removeFromSuperview(); let v = pictures[i](box); v.frame = CGRect(origin: .zero, size: box); c.addSubview(v); c.view = v
            }
            y += CardView.choiceHeight + 12
        }
        var second = false
        for (i, r) in rows.enumerated() {
            let half = (inner - 8) / 2
            r.frame = CGRect(x: second ? 26 + half : 18, y: y, width: halves[i] ? half : inner, height: 50)
            second = halves[i] && !second
            if !second || i == rows.count - 1 || !halves[i + 1] { y += 58; second = false }
        }
        y += 10
        card.bounds = CGRect(x: 0, y: 0, width: w, height: y); card.center = CGPoint(x: bounds.midX, y: bounds.midY)
    }
}
