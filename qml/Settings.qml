import QtQuick 2.0

Item {
    id: pg
    Head { id: head; title: "Settings"; onBack: app.page = "" }
    Flickable {
        y: head.height; width: parent.width; height: parent.height - y; clip: true; boundsBehavior: Flickable.StopAtBounds
        contentWidth: width; contentHeight: col.height + 30; flickableDirection: Flickable.VerticalFlick
        Column {
            id: col
            x: 24; width: parent.width - 48; spacing: 12
            Choice { key: "radius"; title: "Look for the cheapest within"; values: ["5", "10", "25"]; names: app.miles ? ["3 miles", "6 miles", "16 miles"] : ["5 km", "10 km", "25 km"] }
            Item {
                width: parent.width; height: 72
                T { x: 4; y: 8; width: parent.width - 180; text: "Favourite brand: " + (app.st ? app.st.brand : "") }
                T { x: 4; y: 42; width: parent.width - 180; kind: "small"; text: "In Italy, where the brands are known" }
                Btn { objectName: "brand"; anchors.right: parent.right; label: "Change"; onClicked: app.page = "brands" }
            }
            Tick { objectName: "brandonly"; width: parent.width; height: 60; label: "Show only my favourite brand"; on: app.st !== null && app.st.brand_only; onClicked: app.send("brandonly?on=" + (on ? 0 : 1)) }
            Choice { key: "unit"; title: "Distance"; values: ["auto", "km", "mi"]; names: ["As the car", "km", "miles"] }
            Stepper { key: "use"; title: "Your car uses"; unit: "L/100 km"; own: app.st && app.st.car_use ? app.st.car_use / 10 : 8; note: !app.st || !auto_ ? "Set by you" : app.st.car_use ? "From the trip computer" : "The car does not say"; values: ["4", "4.5", "5", "5.5", "6", "6.5", "7", "7.5", "8", "8.5", "9", "9.5", "10", "10.5", "11", "11.5", "12", "12.5", "13", "13.5", "14", "14.5", "15", "15.5", "16", "16.5", "17", "17.5", "18", "18.5", "19", "19.5", "20"] }
            Btn { visible: app.st !== null && app.st.settings.use !== "auto"; objectName: "use:auto"; label: app.st && app.st.car_use ? "Take it from the car: " + (app.st.car_use / 10) + " L/100 km" : "Take it from the car"; onClicked: app.send("set?key=use&value=auto") }
            Stepper { key: "fill"; title: "You usually fill"; unit: "L"; values: ["10", "15", "20", "25", "30", "35", "40", "45", "50", "55", "60", "65", "70"] }
            T { x: 4; width: parent.width - 8; kind: "small"; wrapMode: Text.Wrap; text: "To work out whether a cheaper station is worth the drive. The trip computer's average is taken when the car gives it. Counts the way there and back, with roads 1.3 times as long as the straight line." }
            Item {
                width: parent.width; height: 96
                T { x: 4; y: 8; text: "Go online" }
                T { x: 4; y: 42; kind: "small"; width: parent.width - 200; wrapMode: Text.Wrap; text: "Uses the car's internet connection" }
                Rectangle {
                    property bool on: app.st !== null && app.st.online
                    anchors.right: parent.right; y: 16; width: 116; height: 60; radius: 30; color: on ? "#ffffff" : "#40000000"; border.width: 2; border.color: "#b0ffffff"
                    Rectangle { width: 44; height: 44; radius: 22; y: 8; x: parent.on ? parent.width - 52 : 8; color: parent.on ? "#1f6db3" : "#ffffff"; Behavior on x { NumberAnimation { duration: 120 } } }
                    MouseArea { objectName: "online"; anchors.fill: parent; onClicked: app.send("online?on=" + (parent.on ? 0 : 1)) }
                }
            }
            T { x: 4; text: "Free keys for prices" }
            Repeater {
                model: app.st ? app.st.keys.length : 0
                Item {
                    property var k: app.st.keys[index]
                    width: col.width; height: 72
                    T { x: 4; y: 8; text: parent.k.where; width: parent.width - 220 }
                    T { x: 4; y: 40; kind: "small"; width: parent.width - 220; color: parent.k.have ? "#7fe7a8" : "#d8ffffff"; text: parent.k.have ? "Key saved" : "No key yet" }
                    Btn { objectName: "key:" + parent.k.where; anchors.right: parent.right; label: parent.k.have ? "Change" : "Enter key"; onClicked: app.askKey(parent.k.key, "settings") }
                }
            }
            T { visible: app.st !== null && app.st.error !== ""; width: parent.width; kind: "small"; wrapMode: Text.Wrap; color: "#ffe3a6"; text: app.st ? "Last problem: " + app.st.error : "" }
            T {
                width: parent.width; kind: "small"; wrapMode: Text.Wrap; lineHeight: 1.15
                text: "Fuel " + (app.st ? app.st.version : "") + "\nPetrol is premium only: 95 octane (RON) or more, 91 (AKI) or more in North America. Diesel includes premium diesel. Check the pump and your car's manual. Distances are in a straight line."
                    + (app.got && app.got.credit !== "" ? "\nStations: " + app.got.credit + "." : "") + "\nPlace names: GeoNames (CC BY 4.0). The services get the area you look in, rounded to about 1 km, and nothing else about you or the car."
            }
        }
    }
}
