import UIKit

/// The stick and buttons for whoever the player has taken over. Only its own parts catch fingers, the world around them can still be drawn on.
final class Pad: UIView {
    private let stick = Stick(), name = UILabel(), health = UIView(), left = UIView()
    private let buttons = [PadButton(1), PadButton(2), PadButton(4)]
    private lazy var leave = RoundButton("xmark", "Let go") { [unowned self] in onLeave() }
    private let onLeave: () -> Void
    private var kind = 0, amount: CGFloat = 1

    var direction: CGVector { stick.direction }
    var held: Int32 { buttons.reduce(0) { $0 | ($1.isDown ? $1.bit : 0) } }

    init(onLeave: @escaping () -> Void) {
        self.onLeave = onLeave
        super.init(frame: .zero)
        name.font = Theme.font(13, .bold); name.textColor = Theme.text; name.textAlignment = .center
        name.backgroundColor = Theme.panel.withAlphaComponent(0.8); name.layer.cornerRadius = 14; name.clipsToBounds = true
        health.backgroundColor = Theme.raised; health.layer.cornerRadius = 3; health.clipsToBounds = true; health.addSubview(left)
        for v in [stick, name, health, leave] as [UIView] { addSubview(v) }
        buttons.forEach(addSubview)
        isHidden = true
    }
    required init?(coder: NSCoder) { fatalError() }

    func show(_ d: SandDriver, title: String) {
        if Int(d.kind) != kind {
            kind = Int(d.kind); let ufo = kind == DRIVE_UFO
            buttons[0].set(ufo ? "arrow.up.to.line" : "bolt.fill", ufo ? "Beam" : "Attack")
            buttons[1].set(ufo ? "rays" : "hammer.fill", ufo ? "Laser" : "Dig")
            buttons[2].set(ufo ? "burst.fill" : "square.stack.3d.up.fill", ufo ? "Bomb" : "Build")
        }
        name.text = title; amount = CGFloat(max(0, min(1, d.health)))
        left.backgroundColor = amount > 0.35 ? Theme.good : Theme.bad
        isHidden = false; setNeedsLayout()
    }
    func hide() { guard !isHidden else { return }; isHidden = true; kind = 0; stick.reset(); buttons.forEach { $0.isDown = false } }

    override func point(inside point: CGPoint, with event: UIEvent?) -> Bool {
        ([stick, leave] as [UIView] + buttons).contains { $0.frame.contains(point) }
    }
    override func layoutSubviews() {
        super.layoutSubviews()
        let w = bounds.width, h = bounds.height, size: CGFloat = 120, b: CGFloat = 58
        stick.frame = CGRect(x: 14, y: h - size - 14, width: size, height: size)
        buttons[0].frame = CGRect(x: w - b - 14, y: h - b - 22, width: b, height: b)
        buttons[1].frame = CGRect(x: w - b * 2 - 26, y: h - b - 14, width: b, height: b)
        buttons[2].frame = CGRect(x: w - b - 22, y: h - b * 2 - 34, width: b, height: b)
        leave.frame = CGRect(x: 12, y: 10, width: 40, height: 40)
        let wide = min(w - 130, 230)
        name.frame = CGRect(x: (w - wide) / 2, y: 12, width: wide, height: 28)
        health.frame = CGRect(x: (w - wide) / 2 + 14, y: 44, width: wide - 28, height: 6)
        left.frame = CGRect(x: 0, y: 0, width: (wide - 28) * amount, height: 6)
    }
}

/// Points wherever the finger is, measured from the middle of the ring.
private final class Stick: UIView {
    private(set) var direction = CGVector(dx: 0, dy: 0)
    private let knob = UIView()

    init() {
        super.init(frame: .zero)
        backgroundColor = Theme.panel.withAlphaComponent(0.55); layer.borderWidth = 2; layer.borderColor = Theme.line.cgColor
        knob.backgroundColor = Theme.accent; knob.isUserInteractionEnabled = false; addSubview(knob)
        isAccessibilityElement = true; accessibilityLabel = "Move"
    }
    required init?(coder: NSCoder) { fatalError() }
    func reset() { direction = CGVector(dx: 0, dy: 0); setNeedsLayout() }
    private func follow(_ touches: Set<UITouch>) {
        guard let p = touches.first?.location(in: self) else { return }
        let r = bounds.width / 2 - 14, x = (p.x - bounds.midX) / r, y = (p.y - bounds.midY) / r, far = max(1, hypot(x, y))
        direction = CGVector(dx: x / far, dy: y / far); setNeedsLayout()
    }
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { follow(touches) }
    override func touchesMoved(_ touches: Set<UITouch>, with event: UIEvent?) { follow(touches) }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { reset() }
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { reset() }
    override func layoutSubviews() {
        super.layoutSubviews()
        layer.cornerRadius = bounds.width / 2
        let r = bounds.width / 2 - 24
        knob.bounds = CGRect(x: 0, y: 0, width: 48, height: 48); knob.layer.cornerRadius = 24
        knob.center = CGPoint(x: bounds.midX + direction.dx * r, y: bounds.midY + direction.dy * r)
    }
}

/// Works for as long as it is held down.
private final class PadButton: UIView {
    let bit: Int32
    var isDown = false { didSet { alpha = isDown ? 0.6 : 1 } }
    private let picture = UIImageView(), label = UILabel()

    init(_ bit: Int32) {
        self.bit = bit
        super.init(frame: .zero)
        backgroundColor = Theme.panel.withAlphaComponent(0.75); layer.borderWidth = 2; layer.borderColor = Theme.accent.cgColor
        picture.contentMode = .center; picture.tintColor = Theme.text
        label.font = Theme.font(10, .bold); label.textColor = Theme.soft; label.textAlignment = .center
        addSubview(picture); addSubview(label)
        isAccessibilityElement = true; accessibilityTraits = .button
    }
    required init?(coder: NSCoder) { fatalError() }
    func set(_ symbol: String, _ title: String) { picture.image = Theme.icon(symbol, 18); label.text = title; accessibilityLabel = title }
    override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { isDown = true }
    override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { isDown = false }
    override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { isDown = false }
    override func layoutSubviews() {
        super.layoutSubviews()
        layer.cornerRadius = bounds.width / 2
        picture.frame = CGRect(x: 0, y: 8, width: bounds.width, height: 26)
        label.frame = CGRect(x: 0, y: 34, width: bounds.width, height: 14)
    }
}
