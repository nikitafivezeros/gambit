import QtQuick

// A chess glyph with a solid rim: eight offset under-copies approximate a
// stroke, because font outlines (Text.Outline) are too thin at board size and
// symbol fonts have no bold face to embolden.
Item {
    id: root
    property string glyph: ""
    property color fill: "#FFFFFF"
    property color rim: "#000000"
    property int pixelSize: 40
    visible: glyph !== ""
    implicitWidth: pixelSize
    implicitHeight: pixelSize

    Repeater {
        model: [[-1.2, 0], [1.2, 0], [0, -1.2], [0, 1.2], [-0.9, -0.9], [0.9, -0.9], [-0.9, 0.9], [0.9, 0.9]]

        Text {
            required property var modelData
            x: (root.width - width) / 2 + modelData[0]
            y: (root.height - height) / 2 + modelData[1]
            text: root.glyph
            font.family: "DejaVu Sans"
            font.pixelSize: root.pixelSize
            color: root.rim
        }
    }

    Text {
        x: (root.width - width) / 2
        y: (root.height - height) / 2
        text: root.glyph
        font.family: "DejaVu Sans"
        font.pixelSize: root.pixelSize
        color: root.fill
    }
}