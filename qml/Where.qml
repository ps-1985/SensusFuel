// where it looks from, and how old the list is; leads to the search for another place
import QtQuick 2.0

Item {
    property int most: 400
    property bool late: app.got !== null && app.got.at > 0 && app.now - app.got.at > 7200 && app.priced
    width: Math.min(most, Math.max(name.implicitWidth, when.implicitWidth) + 92); height: 72
    Rectangle { anchors.fill: parent; radius: 16; color: "#30ffffff"; visible: touch.pressed }
    Ic { x: 10; name: app.st && app.st.car ? "my_location" : "place"; size: 34; anchors.verticalCenter: parent.verticalCenter }
    T { id: name; kind: "title"; font.pixelSize: 30; x: 54; y: 5; width: Math.min(implicitWidth, parent.most - 92); text: app.st && app.st.name !== "" ? app.st.name : "Where the car is" }
    Ic { x: 54 + name.width + 2; y: 13; name: "chevron_right"; size: 30 }
    T { id: when; kind: "small"; x: 54; y: 42; color: parent.late ? "#ffd98a" : "#d8ffffff"; width: Math.min(implicitWidth, parent.most - 60)
        text: !app.ready_ ? "" : app.fuelName + (app.oneBrand ? ", only " + app.st.brand : "") + ", updated " + app.ago(app.got.at) + (app.st.error !== "" ? ", no connection" : "") }
    MouseArea { id: touch; objectName: "place"; anchors.fill: parent; onClicked: app.page = "search" }
}
