// which brand is the favourite: the large ones, and what else there is around
import QtQuick 2.0

Item {
    id: pg
    property var brands: []
    Component.onCompleted: app.request("GET", "brands", function (r) { if (r) pg.brands = r.brands })
    Head { id: head; title: "Favourite brand"; sub: "How many are in the list now"; onBack: app.page = "settings" }
    ListView {
        id: list
        x: 24; y: head.height; width: parent.width - 48; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds; spacing: 8
        model: pg.brands
        delegate: Rectangle {
            property bool on: app.st !== null && app.st.brand === modelData.name
            width: list.width; height: 68; radius: 16; color: on ? "#ffffff" : tap.pressed ? "#48ffffff" : "#1cffffff"
            T { x: 20; width: parent.width - 120; anchors.verticalCenter: parent.verticalCenter; kind: "head"; color: parent.on ? "#12304f" : "#ffffff"; text: modelData.name }
            T { anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter; color: parent.on ? "#12304f" : "#d8ffffff"; text: modelData.n > 0 ? modelData.n : "-" }
            MouseArea { id: tap; objectName: "brand:" + modelData.name; anchors.fill: parent; onClicked: app.send("brand?name=" + encodeURIComponent(modelData.name), function (r) { if (r && r.ok) app.page = "settings" }) }
        }
    }
}
