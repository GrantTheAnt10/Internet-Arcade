import UIKit

/// One material or tool: a picture of it, its name, and in the campaign how much is left.
final class ToolButton: UIControl {
    let tool: Int
    private let picture = UIImageView(), title = UILabel()
    var remaining: Int? { didSet { if remaining != oldValue { title.text = remaining.map(String.init) ?? ToolButton.name(tool) } } }
    override var isSelected: Bool { didSet { picture.layer.borderColor = (isSelected ? UIColor.white : UIColor(white: 1, alpha: 0.14)).cgColor; picture.layer.borderWidth = isSelected ? 3 : 1; title.textColor = isSelected ? .white : UIColor(white: 0.66, alpha: 1) } }

    static func name(_ tool: Int) -> String { String(cString: sand_name(Int32(tool))) }

    init(tool: Int) {
        self.tool = tool
        super.init(frame: .zero)
        if tool == M_EMPTY {
            picture.image = UIImage(systemName: "eraser.fill") ?? UIImage(systemName: "xmark"); picture.tintColor = UIColor(red: 1, green: 0.55, blue: 0.6, alpha: 1)
            picture.contentMode = .center; picture.backgroundColor = UIColor(white: 0.13, alpha: 1)
        } else { picture.image = World.swatch(tool); picture.layer.magnificationFilter = .nearest }
        picture.layer.cornerRadius = 9; picture.layer.cornerCurve = .continuous; picture.clipsToBounds = true
        title.font = .systemFont(ofSize: 10, weight: .semibold); title.textAlignment = .center; title.adjustsFontSizeToFitWidth = true; title.minimumScaleFactor = 0.7
        title.text = ToolButton.name(tool)
        addSubview(picture); addSubview(title)
        isAccessibilityElement = true; accessibilityLabel = title.text; accessibilityTraits = .button
        isSelected = false
    }
    required init?(coder: NSCoder) { fatalError() }
    override func layoutSubviews() {
        super.layoutSubviews()
        let s = min(bounds.width - 8, bounds.height - 16)
        picture.frame = CGRect(x: (bounds.width - s) / 2, y: 1, width: s, height: s)
        title.frame = CGRect(x: 1, y: s + 2, width: bounds.width - 2, height: 13)
    }
}

/// Scroll views do not take a drag away from a control by default, and here the controls cover everything.
private final class ToolScroll: UIScrollView {
    override func touchesShouldCancel(in view: UIView) -> Bool { true }
}

/// Two scrolling rows of tools, with the eraser always in reach on the left.
final class Palette: UIView {
    static let sandbox: [Int] = [
        M_SAND, M_WATER, M_STONE, M_BRICK, M_WOOD, M_METAL, M_GLASS, M_FIRE, M_LAVA, T_LIGHTNING, M_ICE, M_CRYO, M_SNOW, M_STEAM,
        M_OIL, M_GAS, M_COAL, M_PLANT, M_ACID, M_SALT, M_GUNPOWDER, M_FUSE, M_TNT, M_NITRO, T_BOMB, T_NUKE, T_HOLE, T_VORTEX,
        M_CLONER, M_DRAIN, M_GRAVEL, M_MOLTEN_METAL, M_ASH, M_BRINE,
    ]
    static let cell = CGSize(width: 56, height: 62)
    var onPick: ((Int) -> Void)?
    private(set) var tool = M_SAND
    private let scroll = ToolScroll()
    private var eraser: ToolButton?, buttons: [ToolButton] = []

    override init(frame: CGRect) {
        super.init(frame: frame)
        backgroundColor = UIColor(red: 0.075, green: 0.075, blue: 0.105, alpha: 1)
        scroll.showsHorizontalScrollIndicator = false; scroll.alwaysBounceHorizontal = true; scroll.delaysContentTouches = false
        addSubview(scroll)
    }
    required init?(coder: NSCoder) { fatalError() }

    func show(_ tools: [Int], eraser withEraser: Bool) {
        buttons.forEach { $0.removeFromSuperview() }; eraser?.removeFromSuperview(); eraser = nil
        buttons = tools.map(make); buttons.forEach(scroll.addSubview)
        if withEraser { let e = make(M_EMPTY); addSubview(e); eraser = e }
        scroll.contentOffset = .zero
        setNeedsLayout(); select(tools.first ?? M_SAND)
    }
    private func make(_ tool: Int) -> ToolButton {
        let b = ToolButton(tool: tool)
        b.addAction(UIAction { [weak self] _ in self?.select(tool); UISelectionFeedbackGenerator().selectionChanged() }, for: .touchUpInside)
        return b
    }
    func select(_ t: Int) { tool = t; (buttons + [eraser].compactMap { $0 }).forEach { $0.isSelected = $0.tool == t }; onPick?(t) }
    func setRemaining(_ slot: Int, _ n: Int) { if slot < buttons.count { buttons[slot].remaining = n } }

    override func layoutSubviews() {
        super.layoutSubviews()
        let c = Palette.cell, top: CGFloat = 8, left: CGFloat = eraser == nil ? 0 : c.width + 10
        eraser?.frame = CGRect(x: 6, y: top + c.height / 2, width: c.width, height: c.height)
        scroll.frame = CGRect(x: left, y: 0, width: bounds.width - left, height: top + c.height * 2)
        let rows = buttons.count > 6 ? 2 : 1, columns = (buttons.count + rows - 1) / rows
        let width = CGFloat(columns) * c.width, inset = rows == 1 ? max(0, (scroll.bounds.width - width) / 2) : 0
        for (i, b) in buttons.enumerated() {
            b.frame = CGRect(x: inset + CGFloat(i / rows) * c.width, y: top + (rows == 1 ? c.height / 2 : CGFloat(i % rows) * c.height), width: c.width, height: c.height)
        }
        scroll.contentSize = CGSize(width: max(width + 8, scroll.bounds.width), height: scroll.bounds.height)
    }
}
