import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 560
    height: 720
    minimumWidth: 360
    minimumHeight: 420
    visible: true
    title: "Gambit"
    color: theme.background

    Material.theme: theme.mode === "light" ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool bookVisible: false
    onBookVisibleChanged: width = bookVisible ? Math.max(width, 1060) : 560
    property bool libraryVisible: false
    property bool saveVisible: false
    property int dragFrom: -1
    property bool dragging: false
    property real dragX: 0
    property real dragY: 0
    property var legalTargets: backend.fen.length ? backend.targetsFrom(dragFrom >= 0 ? dragFrom : backend.selected) : []
    readonly property color pieceLight: theme.mode === "light" ? theme.background : theme.foreground
    readonly property color pieceDark: theme.mode === "light" ? theme.foreground : theme.background
    readonly property color squareLight: theme.background
    readonly property color squareDark: theme.selection

    function glyph(piece) {
        const map = { p: "\u265F", n: "\u265E", b: "\u265D", r: "\u265C", q: "\u265B", k: "\u265A" };
        return map[piece.toLowerCase()] || "";
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && !backend.promoPending; onActivated: Qt.quit() }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.flip() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && !backend.promoPending; onActivated: backend.reset() }
    Shortcut { sequence: "C"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.clear() }
    Shortcut { sequence: "T"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.toggleSide() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.compactWindow() }
    Shortcut { sequence: "P"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.toggleMode() }
    Shortcut { sequence: "A"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.toggleAnalysis() }
    Shortcut { sequence: "M"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.toggleSound() }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: book.hasBook ? win.bookVisible = !win.bookVisible : bookDialog.open() }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play" && !backend.promoPending; onActivated: backend.newGame() }
    Shortcut { sequence: "1"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play"; onActivated: backend.setLevel(1) }
    Shortcut { sequence: "2"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play"; onActivated: backend.setLevel(2) }
    Shortcut { sequence: "3"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play"; onActivated: backend.setLevel(3) }
    Shortcut { sequence: "4"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play"; onActivated: backend.setLevel(4) }
    Shortcut { sequence: "5"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus && backend.mode === "play"; onActivated: backend.setLevel(5) }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; onActivated: backend.promoPending ? backend.choosePromo("Q") : (win.helpVisible ? win.helpVisible = false : (win.libraryVisible ? win.libraryVisible = false : (win.saveVisible ? win.saveVisible = false : backend.selectPalette(""))) ) }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.stepBack() }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.stepForward() }
    Shortcut { sequence: "Ctrl+Shift+C"; context: Qt.ApplicationShortcut; onActivated: backend.copyLine() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: win.libraryVisible = !win.libraryVisible }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: win.saveVisible = true }
    Shortcut { sequence: "Ctrl+O"; context: Qt.ApplicationShortcut; onActivated: openDialog.open() }
    Shortcut { sequence: "Ctrl+E"; context: Qt.ApplicationShortcut; onActivated: saveDialog.open() }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: backend.promoPending; onActivated: backend.choosePromo("Q") }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: backend.promoPending; onActivated: backend.choosePromo("R") }
    Shortcut { sequence: "B"; context: Qt.ApplicationShortcut; enabled: backend.promoPending; onActivated: backend.choosePromo("B") }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: backend.promoPending; onActivated: backend.choosePromo("N") }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; enabled: !fenField.activeFocus; onActivated: backend.redo() }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: rootItem
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            spacing: 0

            ColumnLayout {
                id: mainColumn
                Layout.fillWidth: true
                Layout.margins: 14
                spacing: 10

            Item {
                id: boardArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 160

                // The board is a square of the smaller available side, so fullscreen
                // and wide tiled windows keep the controls on screen.
                Item {
                    id: board
                    width: Math.min(boardArea.width, boardArea.height)
                    height: width
                    anchors.centerIn: boardArea

                    Grid {
                        anchors.fill: parent
                        rows: 8
                        columns: 8

                        Repeater {
                            model: 64

                            Rectangle {
                                required property int index
                                readonly property int row: Math.floor(index / 8)
                                readonly property int col: index % 8
                                readonly property int boardIndex: backend.flipped ? (7 - row) * 8 + (7 - col) : index
                                // Reading fen re-evaluates the piece lookup on every change.
                                readonly property string piece: backend.fen.length ? backend.pieceAt(boardIndex) : "."
                                readonly property bool isLast: boardIndex === backend.lastFrom || boardIndex === backend.lastTo
                                width: board.width / 8
                                height: board.height / 8
                                color: (row + col) % 2 === 0 ? win.squareLight : win.squareDark
                                border.width: boardIndex === backend.selected ? 2 : 0
                                border.color: theme.accent

                                Rectangle {
                                    anchors.fill: parent
                                    color: theme.accent
                                    opacity: parent.isLast ? 0.3 : 0
                                }

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: parent.width * 0.28
                                    height: width
                                    radius: width / 2
                                    color: theme.accent
                                    opacity: 0.35
                                    visible: backend.mode === "play" && win.legalTargets.indexOf(parent.boardIndex) >= 0
                                }

                                ChessPiece {
                                    anchors.fill: parent
                                    glyph: parent.piece === "." ? "" : win.glyph(parent.piece)
                                    pixelSize: Math.round(parent.height * 0.72)
                                    fill: parent.piece === parent.piece.toUpperCase() ? win.pieceLight : win.pieceDark
                                    rim: parent.piece === parent.piece.toUpperCase() ? win.pieceDark : win.pieceLight
                                    opacity: win.dragging && win.dragFrom === parent.boardIndex ? 0 : 1
                                }

                                Text {
                                    visible: parent.col === 0
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.margins: 3
                                    text: backend.flipped ? parent.row + 1 : 8 - parent.row
                                    font.pixelSize: 10
                                    color: (parent.row + parent.col) % 2 === 0 ? win.squareDark : win.squareLight
                                }

                                Text {
                                    visible: parent.row === 7
                                    anchors.bottom: parent.bottom
                                    anchors.right: parent.right
                                    anchors.margins: 3
                                    text: "abcdefgh".charAt(backend.flipped ? 7 - parent.col : parent.col)
                                    font.pixelSize: 10
                                    color: (parent.row + parent.col) % 2 === 0 ? win.squareDark : win.squareLight
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    cursorShape: Qt.PointingHandCursor
                                    onPressed: function(mouse) {
                                        if (mouse.button !== Qt.LeftButton)
                                            return;
                                        const movable = backend.mode === "edit" ||
                                            (!backend.thinking && backend.result === "" &&
                                             (parent.piece === parent.piece.toUpperCase()) === backend.humanWhite);
                                        if (parent.piece !== "." && movable) {
                                            win.dragFrom = parent.boardIndex;
                                            win.dragging = false;
                                            const p = mapToItem(rootItem, mouse.x, mouse.y);
                                            win.dragX = p.x;
                                            win.dragY = p.y;
                                        }
                                    }
                                    onPositionChanged: function(mouse) {
                                        if (win.dragFrom < 0)
                                            return;
                                        const p = mapToItem(rootItem, mouse.x, mouse.y);
                                        if (!win.dragging && Math.hypot(p.x - win.dragX, p.y - win.dragY) > 8)
                                            win.dragging = true;
                                        if (win.dragging) {
                                            win.dragX = p.x;
                                            win.dragY = p.y;
                                        }
                                    }
                                    onReleased: function(mouse) {
                                        if (mouse.button === Qt.LeftButton) {
                                            if (win.dragging) {
                                                const p = mapToItem(board, mouse.x, mouse.y);
                                                const col = Math.floor(p.x / (board.width / 8));
                                                const row = Math.floor(p.y / (board.height / 8));
                                                if (row >= 0 && row < 8 && col >= 0 && col < 8) {
                                                    const vr = backend.flipped ? 7 - row : row;
                                                    const vc = backend.flipped ? 7 - col : col;
                                                    backend.movePiece(win.dragFrom, vr * 8 + vc);
                                                }
                                            } else {
                                                backend.clickSquare(parent.boardIndex);
                                            }
                                        }
                                        win.dragFrom = -1;
                                        win.dragging = false;
                                    }
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton)
                                            backend.removePiece(parent.boardIndex);
                                    }
                                }
                            }
                        }
                    }

                    Canvas {
                        id: arrowCanvas
                        anchors.fill: parent
                        visible: backend.analyzing && backend.bestMove.length === 2
                        onPaint: {
                            const ctx = getContext("2d");
                            ctx.reset();
                            if (backend.bestMove.length !== 2)
                                return;
                            const sq = width / 8;
                            const center = function(idx) {
                                const row = Math.floor(idx / 8), col = idx % 8;
                                const vr = backend.flipped ? 7 - row : row;
                                const vc = backend.flipped ? 7 - col : col;
                                return Qt.point(vc * sq + sq / 2, vr * sq + sq / 2);
                            };
                            const a = center(backend.bestMove[0]);
                            const b = center(backend.bestMove[1]);
                            const ang = Math.atan2(b.y - a.y, b.x - a.x);
                            const head = sq * 0.34;
                            ctx.strokeStyle = theme.accent;
                            ctx.fillStyle = theme.accent;
                            ctx.globalAlpha = 0.55;
                            ctx.lineWidth = sq * 0.16;
                            ctx.lineCap = "round";
                            ctx.beginPath();
                            ctx.moveTo(a.x, a.y);
                            ctx.lineTo(b.x - Math.cos(ang) * head * 0.6, b.y - Math.sin(ang) * head * 0.6);
                            ctx.stroke();
                            ctx.beginPath();
                            ctx.moveTo(b.x, b.y);
                            ctx.lineTo(b.x - Math.cos(ang - 0.5) * head, b.y - Math.sin(ang - 0.5) * head);
                            ctx.lineTo(b.x - Math.cos(ang + 0.5) * head, b.y - Math.sin(ang + 0.5) * head);
                            ctx.closePath();
                            ctx.fill();
                        }
                        onWidthChanged: requestPaint()
                        Connections {
                            target: backend
                            function onChanged() { arrowCanvas.requestPaint(); }
                        }
                    }
                }

                Rectangle {
                    anchors.centerIn: parent
                    visible: backend.promoPending
                    width: promoColumn.width + 24
                    height: promoColumn.height + 20
                    color: theme.background
                    radius: theme.radius
                    border.width: 1
                    border.color: theme.muted

                    ColumnLayout {
                        id: promoColumn
                        anchors.centerIn: parent
                        spacing: 6

                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            text: qsTr("Promote to:")
                            color: theme.foreground
                            font.pixelSize: 12
                        }

                        RowLayout {
                            spacing: 4

                            Repeater {
                                model: ["Q", "R", "B", "N"]

                                Button {
                                    required property string modelData
                                    flat: true
                                    onClicked: backend.choosePromo(modelData)
                                    contentItem: ChessPiece {
                                        glyph: win.glyph(modelData)
                                        pixelSize: 28
                                        fill: backend.humanWhite ? win.pieceLight : win.pieceDark
                                        rim: backend.humanWhite ? win.pieceDark : win.pieceLight
                                    }
                                }
                            }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                visible: backend.capturedWhite.length > 0 || backend.capturedBlack.length > 0

                Row {
                    spacing: 1
                    Repeater {
                        model: backend.capturedWhite
                        ChessPiece {
                            required property string modelData
                            glyph: win.glyph(modelData)
                            pixelSize: 16
                            fill: win.pieceLight
                            rim: win.pieceDark
                        }
                    }
                }
                Item { Layout.fillWidth: true }
                Label {
                    visible: backend.materialDiff !== 0
                    text: backend.materialDiff > 0 ? "+" + backend.materialDiff : String(backend.materialDiff)
                    color: theme.muted
                    font.pixelSize: 11
                    font.family: "JetBrainsMono Nerd Font"
                }
                Row {
                    spacing: 1
                    Repeater {
                        model: backend.capturedBlack
                        ChessPiece {
                            required property string modelData
                            glyph: win.glyph(modelData)
                            pixelSize: 16
                            fill: win.pieceDark
                            rim: win.pieceLight
                        }
                    }
                }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 6
                visible: backend.line !== ""

                Repeater {
                    model: backend.lineTokens

                    Text {
                        required property var modelData
                        text: modelData.text
                        font.family: "JetBrainsMono Nerd Font"
                        font.pixelSize: 11
                        color: modelData.ply < 0 ? theme.muted
                             : modelData.ply === backend.cursor - 1 ? theme.accent : theme.foreground

                        MouseArea {
                            anchors.fill: parent
                            enabled: modelData.ply >= 0
                            cursorShape: Qt.PointingHandCursor
                            onClicked: backend.jumpTo(modelData.ply + 1)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                TextField {
                    id: fenField
                    Layout.fillWidth: true
                    font.family: "JetBrainsMono Nerd Font"
                    font.pixelSize: 12
                    text: backend.fen
                    placeholderText: qsTr("FEN or move (e4, Nf3)")
                    selectByMouse: true
                    onAccepted: backend.input(text)
                    Material.roundedScale: Math.min(4, theme.radius)
                }

                ToolButton {
                    text: "\u29C9"
                    font.pixelSize: 16
                    onClicked: backend.copyFen()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Copy FEN")
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.error !== ""
                text: backend.error
                color: theme.red
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 2
                visible: backend.mode === "edit"

                Repeater {
                    model: ["P", "N", "B", "R", "Q", "K", "p", "n", "b", "r", "q", "k", "erase"]

                    Button {
                        required property string modelData
                        Layout.fillWidth: true
                        Layout.preferredHeight: 34
                        flat: true
                        checkable: true
                        checked: backend.palette === modelData
                        onClicked: backend.selectPalette(checked ? modelData : "")
                        ToolTip.visible: hovered
                        ToolTip.text: modelData === "erase" ? qsTr("Remove piece (right-click)") : ""

                        contentItem: Item {
                            ChessPiece {
                                anchors.fill: parent
                                glyph: modelData === "erase" ? "" : win.glyph(modelData)
                                pixelSize: 20
                                fill: modelData === modelData.toUpperCase() ? win.pieceLight : win.pieceDark
                                rim: modelData === modelData.toUpperCase() ? win.pieceDark : win.pieceLight
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: modelData === "erase"
                                text: "\u2715"
                                font.pixelSize: 14
                                color: theme.foreground
                            }
                        }

                        background: Rectangle {
                            color: parent.checked ? theme.accent : "transparent"
                            opacity: parent.checked ? 0.3 : 1
                            radius: Math.min(4, theme.radius)
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                visible: backend.mode === "play"

                Button {
                    flat: true
                    text: qsTr("Level %1").arg(backend.level)
                    font.pixelSize: 12
                    onClicked: backend.setLevel(backend.level % 5 + 1)
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Engine level (keys 1-5)")
                }
                Button {
                    flat: true
                    text: backend.humanWhite ? qsTr("You: White") : qsTr("You: Black")
                    font.pixelSize: 12
                    onClicked: backend.swapSide()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Swap side (starts a new game)")
                }
                Item { Layout.fillWidth: true }
                Button {
                    flat: true
                    text: qsTr("New game")
                    font.pixelSize: 12
                    onClicked: backend.newGame()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 2

                Rectangle {
                    width: 12
                    height: 12
                    radius: 6
                    color: backend.whiteToMove ? win.pieceLight : win.pieceDark
                    border.width: 1
                    border.color: theme.muted
                }

                Label {
                    Layout.fillWidth: true
                    text: backend.status
                    color: theme.foreground
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }

                Label {
                    visible: backend.eval !== "" || backend.evalThinking
                    text: backend.evalThinking && backend.eval === "" ? "\u2026" : backend.eval
                    color: theme.foreground
                    font.family: "JetBrainsMono Nerd Font"
                    font.pixelSize: 12
                }

                ToolButton {
                    visible: backend.engineDown
                    text: "\u21BB"
                    font.pixelSize: 16
                    onClicked: backend.restartEngine()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Restart engine")
                }

                ToolButton {
                    text: backend.mode === "edit" ? qsTr("Play") : qsTr("Edit")
                    font.pixelSize: 12
                    onClicked: backend.toggleMode()
                    ToolTip.visible: hovered
                    ToolTip.text: backend.mode === "edit" ? qsTr("Play against Stockfish") : qsTr("Free position editor")
                }

                ToolButton {
                    text: "\u21B6"
                    font.pixelSize: 16
                    enabled: backend.canUndo
                    onClicked: backend.undo()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Undo")
                }
                ToolButton {
                    text: "\u21B7"
                    font.pixelSize: 16
                    enabled: backend.canRedo
                    onClicked: backend.redo()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Redo")
                }
                ToolButton {
                    text: "\u21C5"
                    font.pixelSize: 16
                    onClicked: backend.flip()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Flip board")
                }
                ToolButton {
                    text: "\u21BA"
                    font.pixelSize: 16
                    onClicked: backend.reset()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Reset position")
                }
                ToolButton {
                    text: "\u2298"
                    font.pixelSize: 16
                    visible: backend.mode === "edit"
                    onClicked: backend.clear()
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Clear board")
                }
                ToolButton {
                    text: "?"
                    onClicked: win.helpVisible = !win.helpVisible
                }
            }
        }

            ColumnLayout {
                id: bookPane
                visible: win.bookVisible
                Layout.preferredWidth: 460
                Layout.margins: 14
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    ToolButton {
                        text: qsTr("Open book")
                        font.pixelSize: 12
                        onClicked: bookDialog.open()
                    }
                    ToolButton {
                        text: "\u2039"
                        font.pixelSize: 16
                        enabled: book.chapterIndex > 0
                        onClicked: book.prevChapter()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Previous chapter")
                    }
                    ToolButton {
                        text: "\u203A"
                        font.pixelSize: 16
                        enabled: book.chapterIndex < book.chapterCount - 1
                        onClicked: book.nextChapter()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Next chapter")
                    }
                    Label {
                        Layout.fillWidth: true
                        text: book.chapterTitle
                        color: theme.foreground
                        font.pixelSize: 12
                        elide: Text.ElideRight
                    }
                    ToolButton {
                        text: "\u2715"
                        font.pixelSize: 12
                        onClicked: win.bookVisible = false
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Close book")
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: book.bookTitle
                    color: theme.muted
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }

                ScrollView {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    TextEdit {
                        id: bookView
                        readOnly: true
                        textFormat: TextEdit.RichText
                        text: book.bookHtml
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        color: theme.foreground
                        font.pixelSize: 13
                        onLinkActivated: function(link) {
                            if (link.startsWith("diagram:"))
                                backend.loadDiagram(book.diagramPath(parseInt(link.substring(8))));
                        }
                    }
                }

                Row {
                    Layout.fillWidth: true
                    spacing: 6
                    visible: book.diagrams.length > 0

                    Repeater {
                        model: book.diagrams

                        Image {
                            required property string modelData
                            source: "file://" + modelData
                            width: 84
                            height: 84
                            fillMode: Image.PreserveAspectFit
                            smooth: true

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: backend.loadDiagram(parent.modelData)
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    text: qsTr("Click a diagram to put it on the board")
                    color: theme.muted
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                }
            }
        }

        ChessPiece {
            id: dragGhost
            z: 10
            visible: win.dragging && win.dragFrom >= 0
            glyph: win.dragFrom >= 0 ? win.glyph(backend.pieceAt(win.dragFrom)) : ""
            pixelSize: Math.round(board.width / 8 * 0.72)
            fill: backend.pieceAt(win.dragFrom) === backend.pieceAt(win.dragFrom).toUpperCase() ? win.pieceLight : win.pieceDark
            rim: backend.pieceAt(win.dragFrom) === backend.pieceAt(win.dragFrom).toUpperCase() ? win.pieceDark : win.pieceLight
            x: win.dragX - width / 2
            y: win.dragY - height / 2
        }

        Rectangle {
            anchors.fill: parent
            visible: win.libraryVisible
            color: Qt.rgba(0, 0, 0, 0.5)

            MouseArea {
                anchors.fill: parent
                onClicked: win.libraryVisible = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 440)
                height: Math.min(parent.height - 80, libraryColumn.height + 32)
                color: theme.background
                radius: theme.radius
                border.width: 1
                border.color: theme.muted

                ColumnLayout {
                    id: libraryColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 8

                    Label {
                        text: qsTr("Library")
                        color: theme.foreground
                        font.bold: true
                        font.pixelSize: 14
                    }

                    ListView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(300, contentHeight)
                        clip: true
                        model: backend.library
                        spacing: 4

                        delegate: Item {
                            id: libRow
                            required property var modelData
                            required property int index
                            width: ListView.view.width
                            height: libInner.height

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    backend.loadFromLibrary(libRow.index);
                                    win.libraryVisible = false;
                                }
                            }

                            RowLayout {
                                id: libInner
                                anchors.left: parent.left
                                anchors.right: parent.right
                                spacing: 6

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    Label {
                                        text: libRow.modelData.name
                                        color: theme.foreground
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: libRow.modelData.line || libRow.modelData.fen
                                        color: theme.muted
                                        font.pixelSize: 10
                                        font.family: "JetBrainsMono Nerd Font"
                                        elide: Text.ElideRight
                                        Layout.fillWidth: true
                                    }
                                }

                                ToolButton {
                                    text: "\u2715"
                                    font.pixelSize: 12
                                    onClicked: backend.deleteFromLibrary(libRow.index)
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Delete")
                                }
                            }
                        }
                    }

                    Label {
                        text: backend.library.length === 0 ? qsTr("Empty — save with Ctrl+S") : qsTr("Click to load, Ctrl+S saves current")
                        color: theme.muted
                        font.pixelSize: 11
                    }
                }
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: win.saveVisible
            color: Qt.rgba(0, 0, 0, 0.5)

            MouseArea {
                anchors.fill: parent
                onClicked: win.saveVisible = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 360)
                height: saveColumn.height + 32
                color: theme.background
                radius: theme.radius
                border.width: 1
                border.color: theme.muted

                ColumnLayout {
                    id: saveColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 8

                    Label {
                        text: qsTr("Save position")
                        color: theme.foreground
                        font.bold: true
                        font.pixelSize: 14
                    }

                    TextField {
                        id: nameField
                        Layout.fillWidth: true
                        placeholderText: qsTr("Name (chapter, variation)")
                        font.pixelSize: 12
                        onAccepted: saveButton.clicked()
                    }

                    Button {
                        id: saveButton
                        Layout.alignment: Qt.AlignRight
                        text: qsTr("Save")
                        onClicked: {
                            backend.saveToLibrary(nameField.text);
                            nameField.text = "";
                            win.saveVisible = false;
                        }
                    }
                }
            }
        }

        FileDialog {
            id: openDialog
            fileMode: FileDialog.OpenFile
            nameFilters: ["PGN (*.pgn)", "All files (*)"]
            onAccepted: backend.importPgn(selectedFile.toLocalFile())
        }

        FileDialog {
            id: saveDialog
            fileMode: FileDialog.SaveFile
            nameFilters: ["PGN (*.pgn)"]
            defaultSuffix: "pgn"
            onAccepted: backend.exportPgn(selectedFile.toLocalFile())
        }

        FileDialog {
            id: bookDialog
            fileMode: FileDialog.OpenFile
            nameFilters: ["Books (*.epub *.fb2 *.zip *.html *.xhtml)", "All files (*)"]
            onAccepted: {
                if (book.openBook(selectedFile.toLocalFile()))
                    win.bookVisible = true;
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: win.helpVisible
            color: Qt.rgba(0, 0, 0, 0.5)

            MouseArea {
                anchors.fill: parent
                onClicked: win.helpVisible = false
            }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 400)
                height: helpColumn.height + 32
                color: theme.background
                radius: theme.radius
                border.width: 1
                border.color: theme.muted

                ColumnLayout {
                    id: helpColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 6

                    Label {
                        text: qsTr("Shortcuts")
                        color: theme.foreground
                        font.bold: true
                        font.pixelSize: 14
                    }

                    Repeater {
                        model: [
                            ["?", qsTr("This help")],
                            ["Q", qsTr("Quit")],
                            ["F", qsTr("Flip board")],
                            ["R", qsTr("Reset position")],
                            ["C", qsTr("Clear board")],
                            ["T", qsTr("Side to move")],
                            ["S", qsTr("Compact floating window")],
                            ["P", qsTr("Play / edit mode")],
                            ["A", qsTr("Analyze position (edit)")],
                            ["M", qsTr("Move sound on/off")],
                            ["B", qsTr("Book pane")],
                            ["N", qsTr("New game (play)")],
                            ["1-5", qsTr("Engine level (play)")],
                            ["\u2190/\u2192", qsTr("Step through the line")],
                            ["Ctrl+Shift+C", qsTr("Copy move line")],
                            ["Q/R/B/N", qsTr("Promotion choice")],
                            ["L", qsTr("Library")],
                            ["Ctrl+S", qsTr("Save to library")],
                            ["Ctrl+O", qsTr("Open PGN")],
                            ["Ctrl+E", qsTr("Export PGN")],
                            ["", qsTr("Drag or click-click to move")],
                            ["Esc", qsTr("Cancel selection")],
                            ["Ctrl+Z", qsTr("Undo")],
                            ["Ctrl+Shift+Z", qsTr("Redo")],
                            ["", qsTr("Move: click piece, then target")],
                            ["", qsTr("Place: pick a piece, then click squares")],
                            ["", qsTr("Remove piece (right-click)")]
                        ]

                        RowLayout {
                            required property var modelData
                            spacing: 10
                            Layout.fillWidth: true

                            Label {
                                Layout.preferredWidth: 84
                                text: parent.modelData[0]
                                color: theme.accent
                                font.family: "JetBrainsMono Nerd Font"
                                font.pixelSize: 12
                            }
                            Label {
                                Layout.fillWidth: true
                                text: parent.modelData[1]
                                color: theme.foreground
                                font.pixelSize: 12
                                wrapMode: Text.Wrap
                            }
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: backend
        function onChanged() {
            if (!fenField.activeFocus)
                fenField.text = backend.fen
        }
    }
}