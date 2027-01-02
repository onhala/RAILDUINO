// Copyright (C) 2026-2027  Ondřej Hala
// SPDX-License-Identifier: GPL-3.0-or-later
// Stránka v jádru Safari (WebKit) bez okna. Volá ho web_safari.py, přeloží si ho sám.
//   safari URL šířka výška [heslo zpoždění soubor]
// Každý příkaz na vstupu je řádek: "go URL" | "js výraz" | "wait ms" | "password heslo" | "asked". Odpověď je jeden řádek JSON.
// Přihlašovací okno nahrazuje delegate: počká zadané zpoždění (jako člověk, který píše heslo), odpoví a výzvu započítá.
import WebKit
import AppKit

let A = CommandLine.arguments, wide = Double(A[2])!, high = Double(A[3])!
var password = A.count > 4 ? A[4] : "", delay = A.count > 5 ? Double(A[5])! / 1000 : 0, file = A.count > 6 ? A[6] : ""

final class Page: NSObject, WKNavigationDelegate, WKUIDelegate {
    let view: WKWebView, window: NSWindow
    var prompts = 0, opened = 0, loaded: (() -> Void)?
    override init() {
        let c = WKWebViewConfiguration()
        c.websiteDataStore = .nonPersistent()                       // nic ze Safari uživatele se nečte ani neukládá
        c.preferences.inactiveSchedulingPolicy = .none              // neviditelné stránce se nezpomalí časovače
        c.defaultWebpagePreferences.preferredContentMode = wide < 900 ? .mobile : .desktop
        let r = NSRect(x: 0, y: 0, width: wide, height: high)
        view = WKWebView(frame: r, configuration: c)
        if wide < 900 { view.customUserAgent = "Mozilla/5.0 (iPhone; CPU iPhone OS 18_7 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Mobile/15E148 Safari/604.1" }
        window = NSWindow(contentRect: r, styleMask: .borderless, backing: .buffered, defer: false)
        super.init()
        view.setValue(false, forKey: "windowOcclusionDetectionEnabled")   // okno mimo obrazovku by stránka brala jako skrytou záložku a neptala by se desky
        window.contentView = view; window.setFrameOrigin(NSPoint(x: -20000, y: -20000)); window.orderBack(nil)
        view.navigationDelegate = self; view.uiDelegate = self
    }
    func go(_ u: String, _ done: @escaping () -> Void) { loaded = done; view.load(URLRequest(url: URL(string: u)!, cachePolicy: .useProtocolCachePolicy, timeoutInterval: 60)) }
    func finish() { let f = loaded; loaded = nil; f?() }
    func webView(_ w: WKWebView, didFinish n: WKNavigation!) { finish() }
    func webView(_ w: WKWebView, didFail n: WKNavigation!, withError e: Error) { finish() }
    func webView(_ w: WKWebView, didFailProvisionalNavigation n: WKNavigation!, withError e: Error) { finish() }
    func webView(_ w: WKWebView, didReceive c: URLAuthenticationChallenge, completionHandler h: @escaping (URLSession.AuthChallengeDisposition, URLCredential?) -> Void) {
        guard c.protectionSpace.authenticationMethod == NSURLAuthenticationMethodHTTPBasic else { h(.performDefaultHandling, nil); return }
        if let p = c.proposedCredential, c.previousFailureCount == 0 { h(.useCredential, p); return }   // Safari si heslo pamatuje, okno neotevře
        prompts += 1
        if password.isEmpty || c.previousFailureCount > 2 { h(.cancelAuthenticationChallenge, nil); return }
        DispatchQueue.main.asyncAfter(deadline: .now() + delay) { h(.useCredential, URLCredential(user: "admin", password: password, persistence: .forSession)) }
    }
    func webView(_ w: WKWebView, runOpenPanelWith p: WKOpenPanelParameters, initiatedByFrame f: WKFrameInfo, completionHandler h: @escaping ([URL]?) -> Void) {
        opened += 1; h(file.isEmpty ? nil : [URL(fileURLWithPath: file)])
    }
    func webView(_ w: WKWebView, runJavaScriptAlertPanelWithMessage m: String, initiatedByFrame f: WKFrameInfo, completionHandler h: @escaping () -> Void) { h() }
    func webView(_ w: WKWebView, runJavaScriptConfirmPanelWithMessage m: String, initiatedByFrame f: WKFrameInfo, completionHandler h: @escaping (Bool) -> Void) { h(true) }
}

func say(_ v: Any) {
    let d = (try? JSONSerialization.data(withJSONObject: ["r": v], options: .fragmentsAllowed)) ?? Data("{\"r\":null}".utf8)
    FileHandle.standardOutput.write(d + Data("\n".utf8))
}
let app = NSApplication.shared; app.setActivationPolicy(.prohibited)
let page = Page()
func handle(_ l: String) {
    let p = l.split(separator: " ", maxSplits: 1).map(String.init), x = p.count > 1 ? p[1] : ""
    switch p.first ?? "" {
    case "go": page.go(x) { say(["url": page.view.url?.absoluteString ?? "", "title": page.view.title ?? ""]) }
    case "wait": DispatchQueue.main.asyncAfter(deadline: .now() + Double(x)! / 1000) { say("ok") }
    case "js": page.view.callAsyncJavaScript("return (\(x))", arguments: [:], in: nil, in: .page) { r in
        switch r { case .success(let v): say(v is NSNull ? NSNull() : v); case .failure(let e): say(["error": "\(e)"]) } }
    case "password": password = x; say("ok")
    case "asked": say(["prompts": page.prompts, "opened": page.opened])
    default: say(["error": "neznámý příkaz"])
    }
}
page.go(A[1]) { say("start") }
Thread.detachNewThread { while let l = readLine() { DispatchQueue.main.async { handle(l) } }; DispatchQueue.main.async { exit(0) } }
app.run()
