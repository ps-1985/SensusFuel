// full screen: what to look for, the cheapest and the nearest, and all the others below
import QtQuick 2.0

Item {
    id: full
    property bool byPrice: app.priced && app.st !== null && app.st.settings.sort === "price"
    property int below: worth.visible ? worth.y + worth.height : picks.y + picks.height
    property string note: app.noPrices()
    Where { x: 10; y: 8; most: parent.width - 180 }
    Row {
        anchors.right: parent.right; anchors.rightMargin: 12; y: 8
        Btn { objectName: "refresh"; kind: "icon"; icon: "refresh"; busy: app.refreshing || (app.st !== null && app.st.busy); onClicked: app.refresh() }
        Btn { objectName: "settings"; kind: "icon"; icon: "settings"; onClicked: app.page = "settings" }
    }
    Fuels { x: 20; y: 90; width: parent.width - 40 }
    T { id: said; visible: text !== "" && !ask.visible; x: 24; y: 160; width: parent.width - 48; kind: "small"; color: "#ffd98a"; text: full.note }
    Rectangle {
        id: ask
        visible: app.keyWanted(); x: 20; y: 162; width: parent.width - 40; height: 60; radius: 16; color: touch.pressed ? "#70ffd98a" : "#40ffd98a"; border.width: 2; border.color: "#ffd98a"
        T { x: 18; width: parent.width - 70; anchors.verticalCenter: parent.verticalCenter; text: full.note }
        Ic { name: "chevron_right"; size: 34; anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter }
        MouseArea { id: touch; objectName: "key:open"; anchors.fill: parent; onClicked: app.askKey(app.st.key_here, "") }
    }
    Picks { id: picks; x: 20; y: ask.visible ? 236 : full.note === "" ? 164 : 194; width: parent.width - 40 }
    Verdict { id: worth; objectName: "verdict"; x: 20; y: picks.y + picks.height + 12; width: parent.width - 40; height: 74 }
    Tick {
        objectName: "brandonly"; visible: app.priced && app.st !== null && app.st.brands_here; x: 20; y: full.below + 12; width: parent.width - 356
        label: app.st ? "Only " + app.st.brand : ""; on: app.st !== null && app.st.brand_only; onClicked: app.send("brandonly?on=" + (on ? 0 : 1))
    }
    T { id: others; visible: !app.priced || !app.st || !app.st.brands_here; x: 24; y: full.below + 24; kind: "small"; font.bold: true; text: "Within " + app.reach() + " in a straight line" }
    Bar {
        visible: app.priced; anchors.right: parent.right; anchors.rightMargin: 20; y: full.below + 12; width: 300; high: 50
        names: ["Price", "Distance"]; chosen: full.byPrice ? 0 : 1
        onPicked: app.send("set?key=sort&value=" + (which === 0 ? "price" : "near"))
    }
    ListView {
        id: list
        x: 20; y: full.below + 72; width: parent.width - 40; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds; spacing: 8
        model: app.items
        footer: T { width: list.width; height: 56; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter; kind: "small"; text: app.got ? "Data: " + app.got.credit : "" }
        delegate: Rectangle {
            property bool marked: modelData.cheapest || modelData.nearest || modelData.best
            width: list.width; height: 78; radius: 16; color: tap.pressed ? "#48ffffff" : "#1cffffff"
            MouseArea { id: tap; objectName: "row:" + index; anchors.fill: parent; onClicked: app.chosen = modelData }
            Rectangle { visible: parent.marked; width: 8; height: parent.height - 24; x: 8; y: 12; radius: 4; color: modelData.cheapest ? "#35c46f" : modelData.nearest ? "#4aa3ff" : "#ffc85a" }
            T { id: title; x: 28; y: 11; kind: "head"; width: Math.min(implicitWidth, parent.width - 28 - 250 - chips.width); text: modelData.name }
            Row {
                id: chips
                x: title.x + title.width + 10; y: 13; spacing: 6
                Repeater {
                    model: (modelData.cheapest ? ["CHEAPEST"] : []).concat(modelData.nearest ? ["NEAREST"] : []).concat(modelData.best ? ["BEST VALUE"] : [])
                    Rectangle { width: tag.implicitWidth + 16; height: 28; radius: 8; color: modelData === "CHEAPEST" ? "#35c46f" : modelData === "NEAREST" ? "#4aa3ff" : "#ffc85a"; Text { id: tag; anchors.centerIn: parent; text: modelData; font.pixelSize: 17; font.bold: true; color: "#07131c" } }
                }
            }
            T { x: 28; y: 44; kind: "small"; width: parent.width - 28 - 240; text: app.about(modelData) + (modelData.addr !== "" ? "  -  " + modelData.addr : "") }
            T { visible: modelData.price > 0; anchors.right: parent.right; anchors.rightMargin: 130; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 32; font.bold: true; text: app.price(modelData.price) }
            T { anchors.right: parent.right; anchors.rightMargin: 18; anchors.verticalCenter: parent.verticalCenter; text: app.distance(modelData.m) }
        }
    }
}
