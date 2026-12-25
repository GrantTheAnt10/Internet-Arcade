import UIKit

enum Theme {
    static func color(_ hex: UInt32, _ alpha: CGFloat = 1) -> UIColor {
        UIColor(red: CGFloat(hex >> 16 & 255) / 255, green: CGFloat(hex >> 8 & 255) / 255, blue: CGFloat(hex & 255) / 255, alpha: alpha)
    }
    static let back = color(0x0B0C16), panel = color(0x171A2B), raised = color(0x242841), line = color(0xFFFFFF, 0.09)
    static let text = color(0xF3F4FB), soft = color(0x9BA1BD), accent = color(0xFFC24B), ink = color(0x2A1C00)
    static let good = color(0x5EE08A), warn = color(0xFF9C5A)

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

/// The pill at the top: which mode this is and how it is going.
final class StatusPill: UIView {
    private let picture = UIImageView(), title = Theme.label(15, .bold), detail = Theme.label(11, .medium, Theme.soft), bar = UIView(), fill = UIView()
    private var shown = "", progress: CGFloat?

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = Theme.panel; layer.cornerCurve = .continuous; layer.cornerRadius = 20; layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        picture.contentMode = .center
        for l in [title, detail] { l.adjustsFontSizeToFitWidth = true; l.minimumScaleFactor = 0.7 }
        bar.backgroundColor = Theme.raised; bar.layer.cornerRadius = 1.5; fill.backgroundColor = Theme.good; fill.layer.cornerRadius = 1.5
        for v in [picture, title, detail, bar, fill] as [UIView] { addSubview(v) }
        isAccessibilityElement = true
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
        let w = bounds.width, h = bounds.height, lift: CGFloat = progress == nil ? 0 : 3
        picture.frame = CGRect(x: 8, y: 0, width: 30, height: h)
        title.frame = CGRect(x: 43, y: h / 2 - 17 - lift, width: w - 55, height: 19)
        detail.frame = CGRect(x: 43, y: h / 2 + 1 - lift, width: w - 55, height: 14)
        bar.isHidden = progress == nil; fill.isHidden = progress == nil
        bar.frame = CGRect(x: 43, y: h - 8, width: w - 57, height: 3)
        fill.frame = CGRect(x: 43, y: h - 8, width: (w - 57) * min(1, max(0, progress ?? 0)), height: 3)
    }
}

/// A card over a dimmed game: the menu, hints and the end of a level.
final class CardView: UIView {
    enum Style { case plain, main, chosen }
    struct Row { var title: String, icon: String, style = Style.plain, action: () -> Void }
    struct Tile { var title: String, detail: String, image: UIImage?, chosen: Bool, action: () -> Void }

    private final class Button: UIControl {
        let picture = UIImageView(), title = Theme.label(16), detail = Theme.label(12, .medium, Theme.soft), tall: Bool
        init(tall: Bool) { self.tall = tall; super.init(frame: .zero); layer.cornerRadius = 16; layer.cornerCurve = .continuous; clipsToBounds = true; for v in [picture, title, detail] as [UIView] { addSubview(v) }; isAccessibilityElement = true; accessibilityTraits = .button }
        required init?(coder: NSCoder) { fatalError() }
        override var isHighlighted: Bool { didSet { alpha = isHighlighted ? 0.6 : 1 } }
        override func layoutSubviews() {
            super.layoutSubviews()
            let w = bounds.width, h = bounds.height
            if tall { picture.frame = CGRect(x: 0, y: 0, width: w, height: h - 54); title.frame = CGRect(x: 12, y: h - 48, width: w - 20, height: 21); detail.frame = CGRect(x: 12, y: h - 27, width: w - 20, height: 16) }
            else { picture.frame = CGRect(x: 12, y: 0, width: 30, height: h); title.frame = CGRect(x: 52, y: 0, width: w - 60, height: h) }
        }
    }
    private let card = UIView(), heading: UILabel, message = Theme.label(15, .regular, Theme.soft)
    private var tiles: [Button] = [], rows: [Button] = []

    init(title: String, message text: String? = nil, tiles: [Tile] = [], rows: [Row]) {
        heading = Theme.label(24, .heavy)
        super.init(frame: .zero)
        backgroundColor = Theme.color(0x05060C, 0.62)
        card.backgroundColor = Theme.panel; card.layer.cornerRadius = 28; card.layer.cornerCurve = .continuous; card.layer.borderWidth = 1; card.layer.borderColor = Theme.line.cgColor
        heading.text = title; message.text = text; message.numberOfLines = 0
        addSubview(card); card.addSubview(heading); card.addSubview(message)
        self.tiles = tiles.map { t in
            let b = Button(tall: true); b.backgroundColor = Theme.raised
            b.picture.image = t.image; b.picture.contentMode = .scaleAspectFill; b.picture.clipsToBounds = true; b.picture.layer.magnificationFilter = .nearest
            b.title.text = t.title; b.detail.text = t.detail; b.accessibilityLabel = t.title + ". " + t.detail
            if t.chosen { b.layer.borderWidth = 2.5; b.layer.borderColor = Theme.accent.cgColor }
            return add(b, t.action)
        }
        self.rows = rows.map { r in
            let b = Button(tall: false); b.backgroundColor = r.style == .main ? Theme.accent : Theme.raised
            b.picture.image = Theme.icon(r.icon, 17); b.picture.contentMode = .center
            b.picture.tintColor = r.style == .main ? Theme.ink : Theme.accent; b.title.textColor = r.style == .main ? Theme.ink : Theme.text
            b.title.text = r.title; b.accessibilityLabel = r.title
            return add(b, r.action)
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
            for (i, t) in tiles.enumerated() { t.frame = CGRect(x: 18 + CGFloat(i) * (each + 12), y: y, width: each, height: 176) }
            y += 188
        }
        for r in rows { r.frame = CGRect(x: 18, y: y, width: inner, height: 50); y += 58 }
        y += 10
        card.bounds = CGRect(x: 0, y: 0, width: w, height: y); card.center = CGPoint(x: bounds.midX, y: bounds.midY)
    }
}
