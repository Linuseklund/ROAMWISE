import SwiftUI
import WebKit

@main
struct DimmaApp: App {
    var body: some Scene {
        WindowGroup {
            Screen()
                .ignoresSafeArea()
                .background(Color("Ground"))
                .persistentSystemOverlays(.hidden)
                .defersSystemGestures(on: .bottom)
                .preferredColorScheme(.light)
        }
    }
}

/// The screen is the page in the web folder, the same one as in the browser.
/// It talks to the synth through sound.js.
struct Screen: UIViewRepresentable {
    func makeCoordinator() -> Link { Link() }

    func makeUIView(context: Context) -> WKWebView {
        let setup = WKWebViewConfiguration()
        setup.userContentController.addScriptMessageHandler(context.coordinator, contentWorld: .page, name: "dimma")
        let view = WKWebView(frame: .zero, configuration: setup)
        view.isOpaque = false
        view.backgroundColor = UIColor(named: "Ground")
        view.scrollView.isScrollEnabled = false
        view.scrollView.contentInsetAdjustmentBehavior = .never
        #if DEBUG
        view.isInspectable = true
        #endif
        context.coordinator.show(in: view)
        return view
    }

    func updateUIView(_ view: WKWebView, context: Context) {}
}

@MainActor
final class Link: NSObject, WKScriptMessageHandlerWithReply, WKNavigationDelegate {
    private let player = Player()
    private let dice = Dice()
    private let light = UISelectionFeedbackGenerator(), firm = UIImpactFeedbackGenerator(style: .rigid)
    private weak var view: WKWebView?
    private var clock: CADisplayLink?

    func show(in view: WKWebView) {
        self.view = view
        view.navigationDelegate = self
        load()
        UIApplication.shared.isIdleTimerDisabled = true // it is played by hand, with pauses
        clock = CADisplayLink(target: self, selector: #selector(tick))
        clock?.preferredFrameRateRange = CAFrameRateRange(minimum: 20, maximum: 30, preferred: 30)
        clock?.add(to: .main, forMode: .common)
    }

    private func load() {
        guard let folder = Bundle.main.url(forResource: "web", withExtension: nil) else { return }
        view?.loadFileURL(folder.appendingPathComponent("index.html"), allowingReadAccessTo: folder)
    }

    // Links go to the browser; the page itself stays.
    func webView(_ webView: WKWebView, decidePolicyFor action: WKNavigationAction) async -> WKNavigationActionPolicy {
        guard let url = action.request.url, url.scheme == "https" else { return .allow }
        await UIApplication.shared.open(url)
        return .cancel
    }

    // The system may throw the page away while the app is in the background.
    func webViewWebContentProcessDidTerminate(_ webView: WKWebView) {
        player.panic()
        load()
    }

    @objc private func tick() {
        guard let view, !view.isLoading, UIApplication.shared.applicationState == .active else { return }
        let state = player.state().map(String.init).joined(separator: ",")
        view.evaluateJavaScript("Sound.heard([\(state)],\"\(player.wave().base64EncodedString())\",\(player.rate / 2))")
    }

    func userContentController(_ controller: WKUserContentController, didReceive message: WKScriptMessage) async -> (Any?, String?) {
        guard let parts = message.body as? [Any], let what = parts.first as? String else { return (nil, "not understood") }
        func whole(_ i: Int) -> Int32 { parts.count > i ? (parts[i] as? NSNumber)?.int32Value ?? 0 : 0 }
        func floats(_ i: Int) -> [Float] { parts.count > i ? (parts[i] as? [NSNumber])?.map(\.floatValue) ?? [] : [] }
        func seed(_ i: Int) -> UInt32 { parts.count > i ? (parts[i] as? NSNumber)?.uint32Value ?? 1 : 1 }

        switch what {
        case "set": player.set(values: floats(1), steps: floats(2).map { Int32($0) })
        case "note": player.note(whole(1), velocity: whole(2))
        case "tick": whole(1) == 0 ? light.selectionChanged() : firm.impactOccurred(intensity: 0.6)
        case "panic": player.panic()
        case "roll": return (await dice.roll(floats(1), module: whole(2), seed: seed(3)).map { NSNumber(value: $0) }, nil)
        case "pattern": return (await dice.pattern(length: whole(1), seed: seed(2)).map { NSNumber(value: $0) }, nil)
        default: return (nil, "not understood")
        }
        return (true, nil)
    }
}
