// Подсказка внизу экрана: что программа слышит и что сделала. Не забирает фокус и не мешает мыши.
import AppKit

final class Tip {
    static let s = Tip()
    private var panel: NSPanel?
    private let label = NSTextField(wrappingLabelWithString: "")
    private var hideWork: DispatchWorkItem?

    private func build() -> NSPanel {
        let p = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 300, height: 44), styleMask: [.nonactivatingPanel, .borderless], backing: .buffered, defer: false)
        p.level = .statusBar; p.isOpaque = false; p.backgroundColor = .clear; p.hasShadow = true; p.ignoresMouseEvents = true
        p.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        p.appearance = NSAppearance(named: .vibrantDark)
        let v = NSVisualEffectView(); v.material = .hudWindow; v.state = .active; v.blendingMode = .behindWindow
        v.wantsLayer = true; v.layer?.cornerRadius = 12; v.layer?.masksToBounds = true
        label.font = .systemFont(ofSize: 15); label.textColor = .white; label.alignment = .center; label.maximumNumberOfLines = 4
        label.translatesAutoresizingMaskIntoConstraints = false
        v.addSubview(label)
        NSLayoutConstraint.activate([label.leadingAnchor.constraint(equalTo: v.leadingAnchor, constant: 16), label.trailingAnchor.constraint(equalTo: v.trailingAnchor, constant: -16),
                                     label.centerYAnchor.constraint(equalTo: v.centerYAnchor)])
        p.contentView = v
        return p
    }
    func show(_ text: String, _ ms: Int) {
        if !Thread.isMainThread { DispatchQueue.main.async { self.show(text, ms) }; return }
        let p = panel ?? build(); panel = p
        label.stringValue = text
        label.preferredMaxLayoutWidth = 460
        let sz = label.fittingSize
        let w = min(500, max(160, sz.width + 34)), h = min(130, sz.height + 22)
        let mouse = NSEvent.mouseLocation
        let scr = NSScreen.screens.first { NSMouseInRect(mouse, $0.frame, false) } ?? NSScreen.main ?? NSScreen.screens[0]
        let vf = scr.visibleFrame
        p.setFrame(NSRect(x: vf.midX - w / 2, y: vf.minY + 70, width: w, height: h), display: true)
        p.orderFrontRegardless()
        hideWork?.cancel()
        if ms > 0 { let wk = DispatchWorkItem { [weak self] in self?.hide() }; hideWork = wk; DispatchQueue.main.asyncAfter(deadline: .now() + .milliseconds(ms), execute: wk) }
    }
    func hide() { if !Thread.isMainThread { DispatchQueue.main.async { self.hide() }; return }; hideWork?.cancel(); panel?.orderOut(nil) }
    var window: NSWindow? { panel }
}
