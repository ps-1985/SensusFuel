// the app: asks the service, keeps what the screens show, and says which screen that is
import QtQuick 2.0

Item {
    id: app
    property string base: "http://127.0.0.1:47146/api/"
    property bool tile: false                     // the half screen
    property bool onScreen: true
    signal fullScreenAsked()

    property var st: null                         // the service's state, null until it answers
    property var got: null                        // the stations, as the service sorted and marked them
    property var items: []
    property var near: null
    property var cheap: null
    property var sure: null                       // without prices: the nearest that is known to sell the fuel
    property var best: null                       // where a fill costs least, the drive counted
    property var base_: null                      // what that is compared with: the nearest that has a price
    property var chosen: null                     // the station to navigate to, while that is asked
    property int going: 0                         // how often to look yet whether the car's navigation took it
    property int stamp: 0
    property double now: 0
    property int silent: 0                        // how often the service did not answer
    property string page: ""                      // "" the stations; search, settings, key, brands
    property string keyFor: ""                    // whose key is asked for
    property string keyBack: ""                   // the page to go back to from there
    property bool refreshing: false
    property int tries: 0
    property string toast: ""

    property string version_: "0.2.0-it"          // as in app.conf; the service may still be the one of before an update
    property bool old_: st !== null && st.version !== version_

    property bool charging: st !== null && st.settings.mode === "charge"
    property bool diesel: st !== null && !charging && st.settings.grade === "diesel"
    property bool priced: got !== null && got.priced
    property bool oneBrand: got !== null && got.one_brand && st !== null      // only the favourite brand is shown
    property bool aki: got !== null && got.aki
    property bool ready_: st !== null && st.online && st.known && got !== null && got.loaded
    property bool miles: st !== null && (st.settings.unit === "mi" || (st.settings.unit === "auto" && st.miles))
    property string fuelName: charging ? "Chargers" : diesel ? "Diesel" : aki ? "Premium 91+" : st && st.settings.grade === "98" && !(got && got.no98) ? "Premium 98" : "Premium 95+"

    function price(p) { return !p ? "" : got.currency === "AUD" ? (p / 10).toFixed(1) : (p / 1000).toFixed(3) }
    function priceUnit() { return !got ? "" : got.currency === "AUD" ? "c/L" : got.currency === "EUR" ? "€/L" : got.currency + "/L" }
    function distance(m) {
        if (miles) { var mi = m / 1609.344; return (mi < 10 ? mi.toFixed(1) : Math.round(mi)) + " mi" }
        return m < 1000 ? Math.round(m / 50) * 50 + " m" : m < 10000 ? (m / 1000).toFixed(1) + " km" : Math.round(m / 1000) + " km"
    }
    function way(s) { return ["N", "NE", "E", "SE", "S", "SW", "W", "NW"][(Math.round(Math.atan2(s.east, s.north) / Math.PI * 4) + 8) % 8] }
    function ago(t) {
        var a = now - t
        return a < 90 ? "just now" : a < 3600 ? Math.round(a / 60) + " min ago" : a < 129600 ? Math.round(a / 3600) + " h ago" : Math.round(a / 86400) + " days ago"
    }
    // what is worth knowing of a station, in few words
    function about(s) {
        if (!s) return ""
        if (s.open === 2) return "Closed now"
        if (charging) return s.info !== "" ? s.info : "Plugs not known"
        if (!priced) return got.diesel ? (s.premium ? "Sells diesel" : "Diesel not confirmed") : s.premium ? "Sells premium" : "Premium not confirmed"
        if (!s.price) return "Price not published"
        return (got.diesel ? (s.grade === 2 ? "Premium diesel" : "Diesel") : s.grade + " octane") + (s.when ? ", " + ago(s.when) : "")
    }
    // why there is no cheapest; "" when there is one
    function noPrices() {
        if (old_) return "Restart the car's screen to finish the update."
        if (!got || charging) return charging ? "Chargers: positions only, no prices" : ""
        if (got.lacking !== "") return "Prices here need a free key. Tap to enter it."
        if (!priced && keyWrong()) return "The key was not accepted. Tap to change it."
        if (!priced) return st && st.error !== "" ? "The price service cannot be reached. Showing the nearest." : "No open price data for this area. Showing the nearest."
        if (got.no98) return "98 is not reported here. Showing 95."
        return cheap === null ? "No current price " + (oneBrand ? "at " + st.brand + " " : "") + "within " + reach() : ""
    }
    function keyWrong() { return st !== null && !old_ && st.key_here !== "" && st.error.indexOf("accept") >= 0 }
    function keyWanted() { return st !== null && !old_ && st.key_here !== "" && !charging && ((got !== null && got.lacking !== "") || keyWrong()) }
    function keyInfo(k) { if (st) for (var i = 0; i < st.keys.length; i++) if (st.keys[i].key === k) return st.keys[i]; return null }
    function askKey(k, back) { keyFor = k; keyBack = back; page = "key" }
    function navigate(s) { chosen = null; if (s) send("go?lat=" + s.lat + "&lon=" + s.lon, function (r) { if (r && r.ok) going = 8 }) }
    function arrived() {
        if (!going || !st) return
        if (st.nav === "waiting" && --going > 0) return
        going = 0
        say(st.nav === "sent" ? "Sent to the car's navigation" : "The car's navigation did not take it")
    }
    function money(t) { var v = (Math.abs(t) / 1000).toFixed(2); return got.currency === "AUD" ? "$" + v : got.currency === "EUR" ? "€" + v : v + " " + got.currency }
    // is the cheapest worth the drive? null when there is nothing to compare
    function verdict() {
        if (!priced || !cheap || !base_ || !best || cheap.base) return null
        var fill = "on " + st.settings.fill + " L", other = !best.cheapest && !best.base ? "Best value: " + best.name + ", " + distance(best.m) + " " + way(best) : ""
        if (cheap.saves <= 0) return { yes: false, to: other !== "" ? best : null, head: "Not worth driving to the cheapest", text: other !== "" ? other + ", saves " + money(best.saves) : "It costs " + money(cheap.saves) + " more " + fill + ", with the fuel to get there" }
        if (other !== "") return { yes: false, to: best, head: "The cheapest saves " + money(cheap.saves) + ", another one " + money(best.saves), text: other }
        if (cheap.saves < 1000) return { yes: false, to: null, head: "Hardly worth driving to the cheapest", text: "It saves only " + money(cheap.saves) + " " + fill + ", after the fuel to get there" }
        return { yes: true, to: cheap, head: "The cheapest is worth the drive: saves " + money(cheap.saves), text: "Against the nearest, " + fill + ", after the fuel to get there and back" }
    }
    function reach() { return st ? distance(st.settings.radius * 1000) : "" }

    // ---- the service

    function request(method, path, done) {
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== 4) return
            var o = null
            try { o = JSON.parse(xhr.responseText) } catch (e) { o = null }
            if (done) done(o)
        }
        xhr.open(method, base + path)
        xhr.send()
    }
    function send(path, done) {
        request("POST", path, function (r) { if (r && !r.ok) app.say(r.error); poll(); if (done) done(r) })
    }
    function poll() {
        request("GET", "state", function (s) {
            if (!s) { silent++; return }
            silent = 0
            now = s.now
            st = s
            arrived()
            if (s.stamp !== stamp) fetch()
            if (refreshing && s.tries !== tries) { refreshing = false; if (s.error !== "") say(reason()) }
        })
    }
    function fetch() {
        request("GET", "stations", function (g) {
            if (!g) return
            var n = null, c = null, s = null, b = null, a = null, i
            for (i = 0; i < g.items.length; i++) { if (g.items[i].nearest) n = g.items[i]; if (g.items[i].cheapest) c = g.items[i]; if (g.items[i].sure) s = g.items[i]; if (g.items[i].best) b = g.items[i]; if (g.items[i].base) a = g.items[i] }
            got = g; near = n; cheap = c; sure = s; best = b; base_ = a; stamp = g.stamp; items = g.items
        })
    }
    function reason() {
        if (!st || st.error === "") return ""
        if (st.error.indexOf("clock") >= 0) return "The secure connection failed. Is the car's date right?"
        if (st.error.indexOf("Cannot reach") >= 0) return "No connection"
        return st.error
    }
    function refresh() { if (refreshing || !st) return; refreshing = true; tries = st.tries; send("refresh", function (r) { if (!r || !r.ok) refreshing = false }) }
    function say(text) { toast = text; toastTime.restart() }

    Timer { interval: app.ready_ && !app.going && !app.st.busy && !app.refreshing ? 2000 : 1000; repeat: true; triggeredOnStart: true; running: app.onScreen; onTriggered: app.poll() }
    Timer { id: toastTime; interval: 5000; onTriggered: app.toast = "" }

    // ---- the screens

    Loader { anchors.fill: parent; visible: app.page === ""; source: !app.st ? "" : !app.ready_ ? "Welcome.qml" : app.tile ? "Half.qml" : "Full.qml" }
    Loader { anchors.fill: parent; source: app.page === "search" ? "Search.qml" : app.page === "settings" ? "Settings.qml" : app.page === "key" ? "Key.qml" : app.page === "brands" ? "Brands.qml" : "" }

    Loader { anchors.fill: parent; source: app.chosen && app.page === "" ? "Go.qml" : "" }

    T {
        visible: !app.st; anchors.centerIn: parent; width: parent.width - 80; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: app.silent < 15 ? "Starting..." : "The app's service does not answer. Close the app and open it again."
    }
    Rectangle {
        visible: app.toast !== ""; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 20
        width: Math.min(parent.width - 40, said.implicitWidth + 56); height: said.height + 32; radius: 16; color: "#f0304050"
        T { id: said; anchors.centerIn: parent; width: Math.min(implicitWidth, app.width - 96); wrapMode: Text.Wrap; maximumLineCount: 3; horizontalAlignment: Text.AlignHCenter; text: app.toast }
        MouseArea { anchors.fill: parent; onClicked: app.toast = "" }
    }
}
