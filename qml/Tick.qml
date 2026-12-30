// a box to tick, with what it is for
import QtQuick 2.0

Rectangle {
    id: k
    property string label: ""
    property bool on: false
    signal clicked()
    height: 50; radius: 14; color: touch.pressed ? "#48ffffff" : on ? "#3035c46f" : "#22ffffff"
    Rectangle {
        x: 12; width: 30; height: 30; radius: 7; anchors.verticalCenter: parent.verticalCenter; color: k.on ? "#35c46f" : "#40000000"; border.width: 2; border.color: k.on ? "#35c46f" : "#b0ffffff"
        Rectangle { visible: k.on; x: 6; y: 15; width: 11; height: 4; radius: 1; rotation: 45; color: "#07131c" }
        Rectangle { visible: k.on; x: 10; y: 12; width: 17; height: 4; radius: 1; rotation: -50; color: "#07131c" }
    }
    T { x: 54; width: parent.width - 66; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 23; font.bold: true; text: k.label }
    MouseArea { id: touch; anchors.fill: parent; onClicked: k.clicked() }
}
