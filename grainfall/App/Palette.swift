import UIKit

/// One material or tool: a picture of it, its name, and in the campaign how much is left.
final class ToolButton: UIControl {
    let tool: Int
    private let picture = UIImageView(), title = Theme.label(11, .semibold, Theme.soft)
    var remaining: Int? { didSet { if remaining != oldValue { title.text = remaining.map(String.init) ?? ToolButton.name(tool) } } }
    override var isSelected: Bool { didSet {
        picture.layer.borderColor = (isSelected ? Theme.accent : Theme.color(0xFFFFFF, 0.16)).cgColor; picture.layer.borderWidth = isSelected ? 3 : 1
        title.textColor = isSelected ? Theme.accent : Theme.soft
        accessibilityTraits = isSelected ? [.button, .selected] : .button
        if isSelected != oldValue { UIView.animate(withDuration: 0.3, delay: 0, usingSpringWithDamping: 0.5, initialSpringVelocity: 0, options: [.allowUserInteraction], animations: { self.picture.transform = self.isSelected ? CGAffineTransform(scaleX: 1.1, y: 1.1) : .identity }, completion: nil) }
    } }

    static func name(_ tool: Int) -> String { tool == Palette.inspect ? "Inspect" : String(cString: sand_name(Int32(tool))) }

    init(tool: Int) {
        self.tool = tool
        super.init(frame: .zero)
        if tool == M_EMPTY || tool == Palette.inspect {
            let look = tool == Palette.inspect
            picture.image = look ? Theme.icon("person.fill.viewfinder", 24, fallback: "magnifyingglass") : Theme.icon("eraser.fill", 22, fallback: "xmark")
            picture.tintColor = look ? Theme.color(0x7FD4FF) : Theme.color(0xFF8FA0)
            picture.contentMode = .center; picture.backgroundColor = Theme.raised
        } else { picture.image = World.swatch(tool); picture.layer.magnificationFilter = .nearest }
        picture.layer.cornerRadius = 15; picture.layer.cornerCurve = .continuous; picture.clipsToBounds = true
        title.textAlignment = .center; title.adjustsFontSizeToFitWidth = true; title.minimumScaleFactor = 0.7
        title.text = ToolButton.name(tool)
        addSubview(picture); addSubview(title)
        isAccessibilityElement = true; accessibilityLabel = title.text; accessibilityTraits = .button
        isSelected = false
    }
    required init?(coder: NSCoder) { fatalError() }
    override func layoutSubviews() {
        super.layoutSubviews()
        let s = min(bounds.width - 12, bounds.height - 24)
        picture.bounds = CGRect(x: 0, y: 0, width: s, height: s); picture.center = CGPoint(x: bounds.midX, y: 4 + s / 2)
        title.frame = CGRect(x: 1, y: s + 9, width: bounds.width - 2, height: 14)
    }
}

/// Scroll views do not take a drag away from a control by default, and here the controls cover everything.
private final class ToolScroll: UIScrollView {
    override func touchesShouldCancel(in view: UIView) -> Bool { true }
}

/// The panel under the world: the flow of time, brush size and switches, groups of tools, and the tools themselves in one long strip.
final class Palette: UIView, UIScrollViewDelegate {
    /// Looking at people is a tool like any other to the player, but the engine never hears of it.
    static let inspect = 100
    /// Drawn with, in the size of the brush. Everything else happens once, where the finger lands.
    static func isBrush(_ tool: Int) -> Bool { tool < T_LIGHTNING || tool == T_HEAT || tool == T_COOL }
    struct Group { let name: String, tint: UInt32, tools: [Int] }
    static let groups = [
        Group(name: "Build", tint: 0xFFC24B, tools: [T_FOLK, Palette.inspect, T_PLAY, M_SAND, M_BRICK, M_STONE, M_WOOD, M_MAHOGANY, M_BIRCH, M_METAL, M_GLASS, M_CEMENT, M_GRAVEL, M_SAWDUST, M_GOLD]),
        Group(name: "Liquid", tint: 0x5AB4FF, tools: [M_WATER, M_LAVA, M_OIL, M_ACID, M_BRINE, M_MOLTEN_METAL, M_MOLTEN_WAX, M_CRYO]),
        Group(name: "Nature", tint: 0x6BDD84, tools: [M_SEED, M_SOIL, M_BAMBOO, M_LEAF, M_ANT, M_FISH, M_VIRUS, M_ICE, M_SNOW, M_COAL, M_SALT, M_WAX, M_ASH, M_STEAM, M_GAS, M_VAPOR]),
        Group(name: "Boom", tint: 0xFF7A59, tools: [M_FIRE, M_BLUE_FIRE, M_VIOLET_FIRE, M_GREEN_FIRE, T_BOMB, T_NUKE, M_FIREWORK, M_TNT, M_FUSE, M_GUNPOWDER, M_NITRO, M_THERMITE]),
        Group(name: "Chaos", tint: 0xFF6FA5, tools: [T_MONSTER, T_PILOT, T_UFO, T_TORNADO, T_METEOR, T_CLOUD, T_LIGHTNING, T_HOLE, T_VORTEX]),
        Group(name: "Magic", tint: 0xC08CFF, tools: [T_HEAT, T_COOL, T_RAGE, T_PEACE, M_MIDAS, M_BOUNCY, M_CLONER, M_DRAIN]),
        Group(name: "Taps", tint: 0x9BE15D, tools: [M_SAND, M_WATER, M_FIRE, M_LAVA, M_SEED, M_SOIL, M_BOUNCY, M_FIREWORK, M_OIL, M_ACID, M_SNOW].map { $0 + T_PUMP }),
    ]
    static let height: CGFloat = 218
    private static let cell = CGSize(width: 70, height: 86)

    private(set) var tool = M_SAND
    let brush = BrushSlider(), time = TimeSlider()
    /// Pause and step, beside the time slider.
    var clock: [RoundButton] = [] { didSet { oldValue.forEach { $0.removeFromSuperview() }; clock.forEach(addSubview); setNeedsLayout() } }
    var switches: [RoundButton] = [] { didSet { oldValue.forEach { $0.removeFromSuperview() }; switches.forEach(addSubview); setNeedsLayout() } }
    private let scroll = ToolScroll()
    private var eraser: ToolButton?, buttons: [ToolButton] = [], tabs: [UIButton] = [], starts: [CGFloat] = [], current = -1

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = Theme.panel; layer.cornerRadius = 26; layer.cornerCurve = .continuous; layer.maskedCorners = [.layerMinXMinYCorner, .layerMaxXMinYCorner]
        layer.borderWidth = 1; layer.borderColor = Theme.line.cgColor
        scroll.showsHorizontalScrollIndicator = false; scroll.alwaysBounceHorizontal = true; scroll.delaysContentTouches = false; scroll.delegate = self
        addSubview(scroll); addSubview(brush); addSubview(time)
        tabs = Palette.groups.enumerated().map { i, g in
            let b = UIButton(type: .custom)
            b.setTitle(g.name, for: .normal); b.titleLabel?.font = Theme.font(12, .bold)
            b.layer.cornerRadius = 15; b.layer.cornerCurve = .continuous
            b.addAction(UIAction { [weak self] _ in self?.jump(to: i) }, for: .touchUpInside)
            addSubview(b); return b
        }
        mark(0)
    }
    required init?(coder: NSCoder) { fatalError() }

    /// nil shows everything, in groups, with the eraser. A list shows just those tools.
    func show(_ tools: [Int]?) {
        buttons.forEach { $0.removeFromSuperview() }; eraser?.removeFromSuperview(); eraser = nil
        buttons = (tools ?? Palette.groups.flatMap { $0.tools }).map(make); buttons.forEach(scroll.addSubview)
        if tools == nil { let e = make(M_EMPTY); addSubview(e); eraser = e }
        tabs.forEach { $0.isHidden = tools != nil }
        scroll.contentOffset = .zero; mark(0)
        setNeedsLayout(); select(tools?.first ?? M_SAND)
    }
    private func make(_ tool: Int) -> ToolButton {
        let b = ToolButton(tool: tool)
        b.addAction(UIAction { [weak self] _ in self?.select(tool); UISelectionFeedbackGenerator().selectionChanged() }, for: .touchUpInside)
        return b
    }
    func select(_ t: Int) { tool = t; (buttons + [eraser].compactMap { $0 }).forEach { $0.isSelected = $0.tool == t }; brush.alpha = Palette.isBrush(t) ? 1 : 0.35 }
    func setRemaining(_ slot: Int, _ n: Int) { if slot < buttons.count { buttons[slot].remaining = n } }

    private func jump(to i: Int) {
        guard i < starts.count else { return }
        UISelectionFeedbackGenerator().selectionChanged()
        scroll.setContentOffset(CGPoint(x: min(starts[i], max(0, scroll.contentSize.width - scroll.bounds.width)), y: 0), animated: true); mark(i)
    }
    private func mark(_ i: Int) {
        guard i != current else { return }
        current = i
        for (k, b) in tabs.enumerated() {
            let tint = Theme.color(Palette.groups[k].tint)
            b.backgroundColor = k == i ? Theme.color(Palette.groups[k].tint, 0.2) : .clear
            b.tintColor = k == i ? tint : Theme.soft; b.setTitleColor(k == i ? tint : Theme.soft, for: .normal)
            b.accessibilityTraits = k == i ? [.button, .selected] : .button
        }
    }
    func scrollViewDidScroll(_ scrollView: UIScrollView) {
        guard scrollView.isDragging || scrollView.isDecelerating, !starts.isEmpty else { return }       // a tap on a tab has already marked it
        let end = scrollView.contentOffset.x >= scrollView.contentSize.width - scrollView.bounds.width - 2
        mark(end ? starts.count - 1 : starts.lastIndex { $0 <= scrollView.contentOffset.x + 40 } ?? 0)
    }

    override func layoutSubviews() {
        super.layoutSubviews()
        let c = Palette.cell, w = bounds.width, side = max(12, (w - 720) / 2), left = eraser == nil ? 0 : side + c.width
        var x = side
        for b in clock { b.frame = CGRect(x: x, y: 8, width: 36, height: 36); x += 44 }
        time.frame = CGRect(x: x + 4, y: 8, width: w - side - x - 4, height: 36)
        x = w - side
        for b in switches.reversed() { x -= 36; b.frame = CGRect(x: x, y: 50, width: 36, height: 36); x -= 8 }
        brush.frame = CGRect(x: side, y: 50, width: max(60, min(320, x - side - 8)), height: 36)
        let tab = (w - side * 2) / CGFloat(tabs.count)
        for (i, b) in tabs.enumerated() { b.frame = CGRect(x: side + CGFloat(i) * tab, y: 92, width: tab, height: 30) }
        let top: CGFloat = eraser == nil ? 108 : 126
        eraser?.frame = CGRect(x: side - 6, y: top, width: c.width, height: c.height)
        scroll.frame = CGRect(x: left, y: top, width: w - left, height: c.height)
        starts = []
        if eraser == nil {
            let inset = max(0, (w - CGFloat(buttons.count) * c.width) / 2)
            for (i, b) in buttons.enumerated() { b.frame = CGRect(x: inset + CGFloat(i) * c.width, y: 0, width: c.width, height: c.height) }
            scroll.contentSize = CGSize(width: w, height: c.height); return
        }
        var at: CGFloat = 0, i = 0
        for g in Palette.groups {
            starts.append(at)
            for _ in g.tools { buttons[i].frame = CGRect(x: at, y: 0, width: c.width, height: c.height); at += c.width; i += 1 }
            at += 14
        }
        scroll.contentSize = CGSize(width: at, height: c.height)
    }
}
