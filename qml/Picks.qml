// the cheapest and the nearest side by side; one card over the whole width when they are the same station
import QtQuick 2.0

Item {
    id: p
    property bool same: app.cheap !== null && app.near !== null && app.cheap.nearest
    property bool confirmed: app.sure !== null && !app.sure.nearest      // the nearest may not have the fuel, this one has
    property real half: (width - 14) / 2
    height: 226
    Pick {
        objectName: "cheapest"; height: parent.height; width: p.same ? parent.width : p.half
        visible: app.priced
        s: app.cheap; kind: p.same ? "both" : app.cheap ? "cheap" : "none"
        label: p.same ? "CHEAPEST AND NEAREST" : "CHEAPEST"
        empty: "No current price " + (app.oneBrand ? "at " + app.st.brand + " " : "") + "within " + app.reach() + ". Choose a wider area in Settings."
    }
    Pick {
        objectName: "nearest"; height: parent.height; visible: !p.same
        x: app.priced ? p.half + 14 : 0; width: app.priced || p.confirmed ? p.half : parent.width
        s: app.near; kind: app.near ? "near" : "none"; label: "NEAREST"
        empty: app.charging ? "No charger found around here." : app.oneBrand ? "No " + app.st.brand + " found around here." : "No station found around here."
    }
    Pick {
        objectName: "confirmed"; height: parent.height; visible: !app.priced && p.confirmed
        x: p.half + 14; width: p.half
        s: app.sure; kind: "near"; label: app.diesel ? "NEAREST WITH DIESEL" : "NEAREST WITH PREMIUM"
    }
}
