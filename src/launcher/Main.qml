import QtQuick

Rectangle {
    id: root
    width: 1120; height: 720
    readonly property var themes: catalog.themesList()
    property int savedTheme: catalog.themeIndex()
    property int themeIndex: savedTheme
    readonly property var colors: themes[themeIndex]
    property bool settingsSelected: false
    function fade(alpha) { return Qt.rgba(color.r,color.g,color.b,alpha) }
    component ThemeBanner: Image {
        required property int theme
        source: theme ? "qrc:/seasons.png" : "qrc:/garden.png"
        sourceClipRect: Qt.rect(0,theme === 2 ? 514 : 0,1536,504)
        fillMode: Image.PreserveAspectCrop
        // Keep the orchard moon above the bridge when the header is shallow.
        verticalAlignment: theme === 1 ? Image.AlignTop : Image.AlignVCenter
        clip: true
    }
    // Keep palette previews atomic. Only ordinary navigation should fade.
    Timer { id: paletteChange; interval: 110 }
    onThemeIndexChanged: {
        if (paletteChange) paletteChange.restart()
        if (logo) logo.requestPaint()
        if (refreshIcon) refreshIcon.requestPaint()
    }
    color: root.colors.background
    focus: true
    readonly property color mint: root.colors.accent
    readonly property color quiet: root.colors.muted
    function playTime(minutes) {
        return minutes >= 60 ? Math.floor(minutes/60) + "h " + minutes%60 + "m" : minutes + "m"
    }
    property int section: 0
    property string collection: ""
    property int platform: 0
    property bool controller: false
    property bool hasTouchpad: true
    property string padLayout: "PlayStation"
    readonly property bool sony: padLayout === "PlayStation"
    readonly property bool nintendo: padLayout === "Nintendo"
    readonly property string centrePair: nintendo ? "Minus + Plus" : padLayout === "Xbox" ? "View + Menu" : "Back + Start"
    function buttonName(symbol) {
        if (sony) return symbol
        switch (symbol) {
        case "Cross": return "A"
        case "Circle": return "B"
        case "Square": return nintendo ? "Y" : "X"
        case "Triangle": return nintendo ? "X" : "Y"
        case "Options": return nintendo ? "+" : padLayout === "Xbox" ? "Menu" : "Start"
        case "Create": return nintendo ? "-" : padLayout === "Xbox" ? "View" : "Back"
        case "L2": return nintendo ? "ZL" : "LT"
        case "R2": return nintendo ? "ZR" : "RT"
        case "L3": return "LS"
        case "R3": return "RS"
        case "L1 / R1": return nintendo ? "L / R" : "LB / RB"
        default: return symbol
        }
    }
    property bool list: false
    property bool platformOpen: false
    property int highlighted: 0
    property int sortOrder: catalog.sortOrder()
    property bool sorting: false
    readonly property var orders: ["Recently played", "Title A–Z", "Title Z–A"]
    readonly property var choices: sorting ? orders : systems
    function menuLabel(sort, i) {
        if (width < 1010) return sort ? ["Recent", "A–Z", "Z–A"][i] : (i ? systems[i] : "All")
        return sort ? orders[i] : systems[i]
    }
    function selectUnderPointer(point) {
        if (themePanel.visible || details || importing || platformOpen || bin.visible || collectionsPanel.visible || grid.moving) return
        const local = grid.mapFromItem(root, point.x, point.y)
        settingsSelected = false
        if (!grid.contains(local)) return
        folderAction = -1
        const pos = grid.contentItem.mapFromItem(root, point.x, point.y)
        const card = grid.itemAt(pos.x, pos.y)
        if (card && card.containsTile(pos)) grid.currentIndex = card.index
    }
    function openPlatforms(sort = false) {
        sorting = sort
        highlighted = sort ? sortOrder : platform
        platformOpen = true
    }
    function applyChoice(i) {
        if (!sorting) { selectPlatform(i); return }
        platformOpen = false
        sortOrder = i
        catalog.setSortOrder(i)
        grid.currentIndex = grid.count ? 0 : -1
        grid.positionViewAtBeginning()
    }
    function selectPlatform(i) { platformOpen = false; platform = i; update() }
    property bool details: false
    property bool artwork: false
    property var history: null
    function duration(ms) {
        if (!ms) return "0m"
        if (ms < 1000) return "<1s"
        if (ms < 60000) return Math.floor(ms/1000) + "s"
        return playTime(Math.floor(ms/60000))
    }
    property var modMenu: null
    property int modPage: 0
    function back() {
        if (modMenu) { modMenu = null; choice = 3; return }
        if (artwork) { artwork = false; choice = Math.max(0,commands.findIndex(item => item[1] === "art")) }
        else dismiss()
    }
    property bool importing: false
    property real exitProgress: 0
    property string removalId: ""
    readonly property bool removing: removalId !== ""
    function dismiss() { removalId = ""; details = false; importing = false }
    property int choice: 0
    property bool managed: !!game && game.source === "Managed"
    property var commands: modMenu ? modMenu.slice(modPage*7,modPage*7+7).concat(
        modMenu.length > 7 ? [["Next page","modPage"]] : []) : removing ? [["Cancel","cancel"],["Move to Removed","remove"]] :
        importing ? [["Import ROM","import"],["Apply patch to a base ROM","patched"],["Scan folder","folder"]].concat(catalog.has3dsPreview() ? [["Install 3DS mod","mod"]] : []) :
        managed && game.platform === "3DS" ? [["Play","play"],["Play history","history"],["Show active ROM","show"],["Manage mods","mods"],
                   ["Rename","rename"],["Artwork","art"],["Toggle favourite","star"],["Remove from library","askRemove"]] :
        managed ? [["Play","play"],["Play history","history"],["Show active ROM","show"],["Update ROM","update"],["Apply patch","patch"],["Roll back","rollback"],
                   ["Rename","rename"],["Artwork","art"],["Toggle favourite","star"],["Remove from library","askRemove"]]
                   :
                  [["Play","play"],["Play history","history"],["Import a managed copy","import"],["Show ROM","show"],["Toggle favourite","star"],["Remove from library","askRemove"]]
    function perform(action, url) {
        if (action === "mods") {
            modPage = 0
            modMenu = actions.modChoices(game.id)
            choice = 0
            return
        }
        if (action === "modPage") {
            modPage = (modPage+1)%Math.ceil(modMenu.length/7)
            choice = 0
            return
        }
        if (action === "history") {
            history = catalog.history(game.id)
            recent.currentIndex = 0
            recent.positionViewAtBeginning()
            return
        }
        if (action === "cancel") { dismiss(); return }
        if (action === "art") { artPanel.begin(game.id); artwork = true; choice = 0; return }
        if (action === "back") { back(); return }
        let id = importing || action === "drop" || !game ? "" : game.id
        if (action === "askRemove") { removalId = id; choice = 0; return }
        if (action === "remove" && (!removing || id !== removalId)) { dismiss(); return }
        dismiss()
        if (action === "star") { star(); return }
        if (action === "play") {
            root.forceActiveFocus()
            sessions.play(id, root.controller)
            return
        }
        if (actions.run(action,id,url || "")) {
            search.clear()
            platform = 0
            choose(0)
        }
        root.forceActiveFocus()
    }
    onDetailsChanged: { choice = 0; if (!details) { modMenu = null; history = null; removalId = ""; artwork = false } }
    onGameChanged: if (removing && (!game || game.id !== removalId)) dismiss()
    onImportingChanged: choice = 0
    readonly property var systems: catalog.has3dsPreview() ? ["All platforms", "GB", "GBC", "GBA", "NDS", "3DS"] : ["All platforms", "GB", "GBC", "GBA", "NDS"]
    property var game: grid.currentItem ? grid.currentItem.modelData : null
    function selectId(id) {
        let i = catalog.games.findIndex(row => row.id === id)
        if (i >= 0) {
            grid.currentIndex = i
            grid.positionViewAtIndex(i,GridView.Contain)
        }
    }
    function update() {
        if (!grid) return
        details = false
        catalog.filter(search.text, platform ? systems[platform] : "", section, collection)
        grid.currentIndex = grid.count ? 0 : -1
    }
    function choose(i) { folderAction = -1; section = i; update() }
    function star() {
        if (!game) return
        let i = grid.currentIndex
        catalog.favourite(game.id)
        grid.currentIndex = Math.min(grid.count - 1, i)
        details = false
    }
    property string refreshText: ""
    function rebuild() {
        if (refreshDelay.running) return
        resetRefresh.stop()
        refreshText = "Refreshing…"
        refreshDelay.start()
    }
    Timer {
        id: refreshDelay
        interval: 60
        onTriggered: {
            let id = root.game ? root.game.id : ""
            root.refreshText = catalog.rebuild() ? "Refreshed" : "Refresh failed"
            root.selectId(id)
            resetRefresh.start()
        }
    }
    Timer { id: resetRefresh; interval: 1800; onTriggered: root.refreshText = "" }
    Keys.onPressed: event => {
        if (event.nativeScanCode) controller = false
        if (themePanel.visible) {
            event.accepted = true
            if (!event.isAutoRepeat) themePanel.navigate(event.key)
            return
        }
        if (settingsSelected) {
            if (event.key === Qt.Key_Up) { event.accepted = true; return }
            settingsSelected = false
            if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                themePanel.open()
                event.accepted = true
                return
            }
            if ([Qt.Key_Down,Qt.Key_Escape].includes(event.key)) {
                event.accepted = true
                return
            }
        }
        if (collectionsPanel.visible) {
            event.accepted = true
            if (!event.isAutoRepeat || event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                collectionsPanel.navigate(event.key)
            return
        }
        if (history) {
            event.accepted = true
            if (event.key === Qt.Key_Up) recent.decrementCurrentIndex()
            if (event.key === Qt.Key_Down) recent.incrementCurrentIndex()
            if (!event.isAutoRepeat && [Qt.Key_Escape,Qt.Key_Return,Qt.Key_Enter].includes(event.key))
                history = null
            return
        }
        if (bin.visible) {
            event.accepted = true
            if (!event.isAutoRepeat || event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                bin.navigate(event.key)
            return
        }
        if (platformOpen) {
            switch (event.key) {
            case Qt.Key_PageUp: case Qt.Key_Up: highlighted = (highlighted+choices.length-1)%choices.length; break
            case Qt.Key_PageDown: case Qt.Key_Down: highlighted = (highlighted+1)%choices.length; break
            case Qt.Key_Return: case Qt.Key_Enter: applyChoice(highlighted); break
            case Qt.Key_Left: case Qt.Key_Right: openPlatforms(!sorting); break
            case Qt.Key_Escape: case Qt.Key_T: case Qt.Key_P: platformOpen = false; break
            }
            event.accepted = true
            return
        }
        if (artwork) {
            event.accepted = true
            if (!event.isAutoRepeat) artPanel.navigate(event.key)
            return
        }
        if (details || importing) {
            let count = commands.length + (removing ? 0 : 1)
            switch (event.key) {
            case Qt.Key_Escape: back(); break
            case Qt.Key_Down: choice = (choice+1)%count; break
            case Qt.Key_Up: choice = (choice+count-1)%count; break
            case Qt.Key_Return: case Qt.Key_Enter:
                if (!event.isAutoRepeat) perform(choice === commands.length ? "back" : commands[choice][1])
                break
            case Qt.Key_F: if (details && !removing) star(); break
            }
            event.accepted = true
            return
        }
        switch (event.key) {
        case Qt.Key_Escape:
            if (section === 2) { choose(0); collectionsPanel.open(); break }
            if (details) details = false
            else { search.clear(); platform = 0; choose(0) }
            break
        case Qt.Key_Return: case Qt.Key_Enter:
            if (section === 2 && (folderAction >= 0 || !grid.count)) folderCommand(Math.max(0,folderAction))
            else if (game) details = !details
            break
        case Qt.Key_F: star(); break
        case Qt.Key_I: importing = true; break
        case Qt.Key_S: if (game && game.available) actions.run("screenshots",game.id,""); break
        case Qt.Key_B: bin.open(); break
        case Qt.Key_V: list = !list; break
        case Qt.Key_F1: themePanel.open(); break
        case Qt.Key_F5: rebuild(); break
        case Qt.Key_C: collectionsPanel.open(); break
        case Qt.Key_Q: case Qt.Key_E: {
            const tab = (section + (event.key === Qt.Key_E ? 1 : 2)) % 3
            if (tab === 2) collectionsPanel.open()
            else choose(tab)
            break
        }
        case Qt.Key_T: openPlatforms(true); break
        case Qt.Key_P: openPlatforms(); break
        case Qt.Key_PageUp: selectPlatform((platform+systems.length-1)%systems.length); break
        case Qt.Key_PageDown: selectPlatform((platform+1)%systems.length); break
        case Qt.Key_Slash: search.begin(); break
        case Qt.Key_Down:
            if (folderAction >= 0) folderAction = -1
            else grid.moveCurrentIndexDown()
            break
        case Qt.Key_Up:
            if (grid.currentIndex < Math.round(grid.width/grid.cellWidth)) {
                if (section === 2 && folderAction < 0) folderAction = 0
                else { folderAction = -1; settingsSelected = true }
            }
            else grid.moveCurrentIndexUp()
            break
        case Qt.Key_Right:
            if (folderAction >= 0) folderAction = (folderAction+1)%3
            else grid.moveCurrentIndexRight()
            break
        case Qt.Key_Left:
            if (folderAction >= 0) folderAction = (folderAction+2)%3
            else grid.moveCurrentIndexLeft()
            break
        default: return
        }
        event.accepted = true
    }
    component Rail: MouseArea {
        id: rail
        required property Flickable view
        readonly property real range: Math.max(0, view.contentHeight - view.height)
        property real grabOffset: 0
        x: view.x + view.width + 2; y: view.y
        width: 18; height: view.height
        visible: view.visible && range > 1 && height > 0
        hoverEnabled: true; cursorShape: Qt.PointingHandCursor
        function seek(position) {
            const fraction = (position - grabOffset) / Math.max(1, height - thumb.height)
            view.contentY = view.originY + range * Math.max(0, Math.min(1, fraction))
        }
        onPressed: mouse => {
            view.cancelFlick()
            grabOffset = mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height ? mouse.y - thumb.y : thumb.height / 2
            seek(mouse.y)
        }
        onPositionChanged: mouse => { if (pressed) seek(mouse.y) }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 4; height: parent.height; radius: 2; color: root.colors.edge; opacity: 0.45
        }
        Rectangle {
            id: thumb
            anchors.horizontalCenter: parent.horizontalCenter
            width: rail.containsMouse || rail.pressed ? 8 : 6; radius: 4
            height: Math.min(rail.height, Math.max(28, rail.height * rail.view.visibleArea.heightRatio))
            y: (rail.height - height) * Math.min(1, Math.max(0,
                (rail.view.contentY - rail.view.originY) / Math.max(1, rail.range)))
            color: rail.containsMouse || rail.pressed || rail.view.moving ? root.mint : root.quiet
            Behavior on color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 90 } }
        }
    }
    component Label: Text {
        color: root.colors.text
        font.family: "Segoe UI"
        font.pixelSize: 15
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
    component PadIcon: Canvas {
        required property string shape
        property color ink: root.quiet
        width: shape === "Touchpad" ? 30 : 22; height: 22
        Accessible.name: shape
        onShapeChanged: requestPaint()
        onInkChanged: requestPaint()
        onPaint: {
            let ctx = getContext("2d")
            ctx.clearRect(0,0,width,height)
            ctx.strokeStyle = ink
            ctx.lineWidth = 2
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            let cx = width/2, cy = height/2
            function line(x,y,u,v) { ctx.moveTo(cx+x,cy+y); ctx.lineTo(cx+u,cy+v) }
            switch (shape) {
            case "Cross":
                line(-7,-7,7,7); line(7,-7,-7,7); break
            case "Circle":
                ctx.arc(cx,cy,7,0,2*Math.PI); break
            case "Touchpad":
                ctx.moveTo(cx-12,cy-7); ctx.lineTo(cx+12,cy-7)
                ctx.lineTo(cx+10,cy+7); ctx.lineTo(cx-10,cy+7); ctx.closePath()
                line(0,-4,0,3); line(-3,0,0,3); line(3,0,0,3); break
            case "Triangle":
                ctx.moveTo(cx,cy-6); ctx.lineTo(cx+7,cy+5); ctx.lineTo(cx-7,cy+5); ctx.closePath(); break
            case "Square":
                ctx.rect(cx-5.5,cy-5.5,11,11); break
            case "Options":
                for (let y of [-5,0,5]) line(-6,y,6,y)
                break
            }
            ctx.stroke()
        }
    }
    component PadHint: Rectangle {
        required property string symbol
        readonly property bool drawn: root.sony && ["Square","Triangle","Options"].includes(symbol)
        visible: root.controller
        anchors.horizontalCenter: parent.horizontalCenter
        y: -15; z: 3; width: Math.max(28, padText.implicitWidth + 10); height: 20; radius: 6
        color: root.colors.panel; border.color: root.colors.edge
        Label {
            anchors.centerIn: parent; color: root.mint
            id: padText; text: drawn ? "" : root.buttonName(symbol)
            font.pixelSize: 12
            font.weight: Font.DemiBold
        }
        PadIcon { visible: drawn; anchors.centerIn: parent; shape: symbol; ink: root.mint; height: 18 }
    }
    component Keycap: Rectangle {
        required property string keyName
        height: 24; width: Math.max(24, keyText.implicitWidth + 14)
        radius: 5; color: root.colors.panel; border.color: root.colors.edge
        Label {
            id: keyText; anchors.centerIn: parent; text: keyName
            font.pixelSize: 14; font.weight: Font.DemiBold
        }
    }
    component Prompt: Row {
        id: prompt
        required property string action
        required property string keys
        property string pad: ""
        spacing: 8; height: 24
        Row {
            visible: !root.controller; spacing: 4
            Repeater {
                model: prompt.keys.split(" ")
                Keycap { required property string modelData; keyName: modelData }
            }
        }
        Item {
            visible: root.controller && (prompt.pad === "vertical" || prompt.pad === "horizontal")
            width: 24; height: 24
            Accessible.name: prompt.pad === "vertical" ? "D-pad up and down" : "D-pad left and right"
            Repeater {
                model: 5
                Rectangle {
                    required property int index
                    width: 7; height: 7; radius: 1
                    x: index === 1 ? 0 : index === 2 ? 16 : 8
                    y: index === 3 ? 0 : index === 4 ? 16 : 8
                    color: index && ((index > 2) === (prompt.pad === "vertical")) ? root.mint : root.colors.edge
                }
            }
        }
        PadIcon {
            visible: root.controller && (prompt.pad === "Touchpad" || (root.sony && ["Cross","Circle"].includes(prompt.pad)))
            shape: prompt.pad; y: 1
        }
        Keycap {
            visible: root.controller && !root.sony && ["Cross","Circle"].includes(prompt.pad)
            keyName: root.buttonName(prompt.pad)
        }
        Label {
            visible: root.controller && (prompt.pad === "L1 / R1" || prompt.pad === root.centrePair)
            height: 24; verticalAlignment: Text.AlignVCenter
            text: root.buttonName(prompt.pad); color: root.quiet
        }
        Label { text: prompt.action; height: 24; verticalAlignment: Text.AlignVCenter; color: root.quiet }
    }
    component Button: Rectangle {
        id: btn
        property string caption
        property string tip: ""
        property string shortcut: ""
        Accessible.role: Accessible.Button
        Accessible.name: caption || tip
        Timer {
            id: delay
            interval: 350
            property bool eligible: area.containsMouse && btn.tip.length > 0 && !area.pressed &&
                !root.controller && !root.details && !root.importing && !root.platformOpen && !bin.visible
            running: eligible
            onEligibleChanged: if (!eligible) hint.visible = false
            onTriggered: hint.visible = true
        }
        Rectangle {
            id: hint
            anchors.right: parent.right; y: parent.height+7
            visible: false; color: root.colors.edge; radius: 6
            width: helpText.implicitWidth+22; height: 36; z: 5
            Row {
                id: helpText; anchors.centerIn: parent; spacing: 10
                Keycap { keyName: btn.shortcut; visible: !!btn.shortcut }
                Label { text: btn.tip; font.pixelSize: 14; height: 24; verticalAlignment: Text.AlignVCenter }
            }
        }
        property bool selected: false
        property bool removal: false
        signal clicked()
        signal hovered()
        width: captionText.implicitWidth + 30; height: 36; radius: 8
        readonly property bool hot: !root.controller && area.containsMouse
        readonly property color warning: Qt.tint(root.colors.panel, Qt.rgba(root.colors.danger.r, root.colors.danger.g, root.colors.danger.b, 0.20))
        color: selected || hot ? (removal ? warning : root.colors.selection) : root.colors.panel
        Behavior on color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 95 } }
        Label {
            id: captionText
            anchors.centerIn: parent
            text: btn.caption; font.weight: Font.DemiBold
            color: btn.selected ? (btn.removal ? root.colors.danger : root.mint) : root.colors.text
        }
        MouseArea {
            id: area
            onPositionChanged: if (!root.controller) btn.hovered()
            onExited: hint.visible = false
            onPressed: hint.visible = false
            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { root.controller = false; root.forceActiveFocus(); btn.clicked() }
        }
    }
    component ViewButton: Button {
        id: viewButton
        required property bool rows
        width: 40; height: 34; radius: 7
        topLeftRadius: rows ? 0 : 7
        bottomLeftRadius: topLeftRadius
        topRightRadius: rows ? 7 : 0
        bottomRightRadius: topRightRadius
        selected: root.list === rows
        tip: rows ? "List view" : "Grid view"
        onClicked: root.list = rows
        Grid {
            anchors.centerIn: parent
            columns: 2; columnSpacing: 4; rowSpacing: viewButton.rows ? 2 : 4
            Repeater {
                model: viewButton.rows ? 6 : 4
                Rectangle {
                    required property int index
                    width: viewButton.rows ? (index%2 ? 10 : 4) : 7
                    height: viewButton.rows ? 4 : 7
                    radius: 1
                    color: viewButton.selected ? root.mint : root.colors.text
                }
            }
        }
    }
    component Sprout: Item {
        property color tint: root.mint
        implicitWidth: 36; implicitHeight: 36
        Repeater {
            model: ["        ###","       ####","      #### ","###   ##   ","##### #    "," ######    ","    ##     ","    ##     ","  ######   "]
            delegate: Row {
                id: leaves
                required property int index
                required property string modelData
                y: (index+1)*parent.width/11
                Repeater {
                    model: leaves.modelData.split("")
                    Rectangle {
                        required property string modelData
                        width: leaves.parent.width/11; height: width
                        color: modelData === "#" ? leaves.parent.tint : "transparent"
                    }
                }
            }
        }
    }
    readonly property int banner: Math.round(Math.min(width*0.16, 220, Math.max(86,height*0.30-76)))
    readonly property int barY: banner+17
    readonly property int actionY: Math.floor((banner-36)/2)
    Image {
        anchors.bottom: parent.bottom; anchors.bottomMargin: 66
        width: parent.width; height: Math.min(root.height*0.62,480)
        source: "qrc:/garden.png"; sourceClipRect: Qt.rect(770,510,766,512)
        opacity: 0.38
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: root.color }
                GradientStop { position: 1; color: root.fade(0) }
            }
        }
    }
    Rectangle {
        width: root.width; height: root.banner; color: root.colors.background; clip: true
        ThemeBanner {
            theme: root.themeIndex
            anchors.centerIn: parent
            height: parent.height
            width: Math.min(parent.width*0.66, height*4.05)
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: root.colors.background }
                    GradientStop { position: 0.19; color: root.fade(0.9) }
                    GradientStop { position: 0.36; color: root.fade(0) }
                    GradientStop { position: 0.78; color: root.fade(0) }
                    GradientStop { position: 1; color: root.colors.background }
                }
            }
        }
        Row {
            x: 32; anchors.verticalCenter: parent.verticalCenter; spacing: 14
            Sprout { width: logo.unit*12; height: width; tint: root.mint }
            Canvas {
                id: logo
                readonly property int unit: root.width < 1000 ? 3 : root.width < 1350 ? 4 : 5
                width: 57*unit; height: 7*unit
                anchors.verticalCenter: parent.verticalCenter
                Accessible.name: "ROMGarden"
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0,0,width,height)
                    ctx.fillStyle = root.colors.text
                    const letters = [[30,17,17,30,20,18,17],[14,17,17,17,17,17,14],
                        [17,27,21,21,17,17,17],[15,16,16,23,17,17,15],[0,0,14,1,15,17,15],
                        [0,0,22,25,16,16,16],[1,1,15,17,17,17,15],[0,0,14,17,31,16,15],[0,0,30,17,17,17,17]]
                    letters.forEach((glyph,i) => glyph.forEach((bits,y) => {
                        for (let x=0;x<5;x++) if (bits & (16 >> x))
                            ctx.fillRect((6*i+x)*unit,y*unit,unit,unit)
                    }))
                }
            }
        }
    }
    Rectangle {
        x: importButton.x-6; y: root.actionY-6; width: 260; height: 48
        color: root.fade(0.91); radius: 11; border.color: root.colors.edge
    }
    Rectangle {
        y: root.height-66; width: root.width; height: 66; color: root.colors.background
        Rectangle { width: parent.width; height: 1; color: root.colors.edge }
    }
    Button {
        id: importButton
        Accessible.name: "Import"
        tip: "Import"; shortcut: "I"; z: 2
        PadHint { symbol: "L2" }
        x: root.width-280; y: root.actionY; width: 40
        Rectangle { anchors.centerIn: parent; width: 20; height: 2; color: root.mint }
        Rectangle { anchors.centerIn: parent; width: 2; height: 20; color: root.mint }
        onClicked: root.importing = true
    }
    Button {
        x: root.width-228; y: root.actionY; width: 40; z: 2
        PadHint { symbol: "R3" }
        enabled: !!root.game && root.game.available
        opacity: enabled ? 1 : 0.45
        tip: "Open screenshots"; shortcut: "S"
        onClicked: actions.run("screenshots",root.game.id,"")
        Rectangle {
            anchors.centerIn: parent; anchors.verticalCenterOffset: 1; width: 22; height: 16; radius: 3
            color: "transparent"; border.width: 2; border.color: root.colors.text
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: -2; width: 10; height: 4; radius: 1; color: root.colors.text }
            Rectangle { anchors.centerIn: parent; width: 8; height: 8; radius: 4; color: "transparent"; border.width: 2; border.color: root.colors.text }
        }
    }
    component GameSearch: Rectangle {
        id: box
        property alias text: input.text
        function clear() { input.clear() }
        function begin() { input.forceActiveFocus(); input.selectAll() }
        height: 36; radius: 8; color: root.colors.panel
        border.color: input.activeFocus ? root.mint : searchHover.hovered && !root.controller ? root.quiet : root.colors.edge
        Behavior on border.color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 90 } }
        HoverHandler { id: searchHover }
        Label {
            x: 12; anchors.verticalCenter: parent.verticalCenter; color: root.quiet
            visible: !input.text && !input.activeFocus
            text: box.width < 154 ? "Search" : "Search games"
        }
        TextInput {
            id: input
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.right: reset.left
            anchors.verticalCenter: parent.verticalCenter
            color: root.colors.text; clip: true
            font.family: "Segoe UI"; selectionColor: root.mint; selectedTextColor: root.colors.background; font.pixelSize: 15; selectByMouse: true
            Keys.onEscapePressed: { clear(); root.forceActiveFocus() }
            Keys.onDownPressed: root.forceActiveFocus()
            Keys.onReturnPressed: event => { event.accepted = true; root.forceActiveFocus() }
            Keys.onEnterPressed: event => { event.accepted = true; root.forceActiveFocus() }
        }
        MouseArea {
            anchors.fill: parent; z: -1
            cursorShape: Qt.IBeamCursor
            onClicked: box.begin()
        }
        MouseArea {
            id: reset
            anchors.right: parent.right; width: parent.height; height: parent.height
            Label {
                anchors.centerIn: parent; visible: !input.text
                text: "/"; color: root.quiet
            }
            Repeater {
                model: input.text ? 2 : 0
                Rectangle {
                    required property int index
                    anchors.centerIn: parent
                    width: 14; height: 2; radius: 1; rotation: index ? 45 : -45
                    antialiasing: true
                    color: reset.containsMouse ? root.mint : root.quiet
                }
            }
            hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            onClicked: { if (input.text) input.clear(); else box.begin() }
        }
    }
    GameSearch {
        id: search
        anchors.left: libraryTabs.right; anchors.leftMargin: 10
        anchors.right: tools.left; anchors.rightMargin: 10
        y: root.barY
        onTextChanged: root.update()
    }
    Button {
        id: binButton
        PadHint { symbol: "L3" }
        anchors.right: refreshButton.left; anchors.rightMargin: 12
        y: root.actionY; z: 2; width: 40
        tip: "Recycle Bin"; shortcut: "B"
        onClicked: bin.open()
        Item {
            anchors.centerIn: parent; width: 18; height: 20
            Rectangle { x: 6; width: 6; height: 3; color: root.mint; radius: 1 }
            Rectangle { y: 3; width: 18; height: 2; color: root.mint; radius: 1 }
            Rectangle {
                x: 2; y: 6; width: 14; height: 14; radius: 2
                color: "transparent"; border.color: root.mint; border.width: 2
                Rectangle { x: 5; y: 3; width: 1; height: 8; color: root.mint }
                Rectangle { x: 8; y: 3; width: 1; height: 8; color: root.mint }
            }
        }
    }
    Button {
        id: settingsButton
        x: root.width-72; y: root.actionY; width: 40; z: 2
        selected: root.settingsSelected || themePanel.visible
        tip: "Library settings"; shortcut: "F1"
        PadHint { symbol: "↑"; visible: root.controller && !themePanel.visible }
        onClicked: themePanel.open()
        Canvas {
            anchors.centerIn: parent; width: 24; height: 24
            property color ink: settingsButton.selected ? root.mint : root.colors.text
            onInkChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0,0,24,24)
                ctx.strokeStyle = ink; ctx.lineWidth = 2
                for (let i=0; i<3; i++) {
                    const x = i === 1 ? 16 : 8, y = 5+i*7
                    ctx.beginPath(); ctx.moveTo(2,y); ctx.lineTo(x-2,y)
                    ctx.moveTo(x+2,y); ctx.lineTo(22,y); ctx.stroke()
                    ctx.beginPath(); ctx.arc(x,y,2,0,Math.PI*2); ctx.stroke()
                }
            }
        }
    }
    Button {
        id: refreshButton
        Accessible.name: "Refresh library"
        PadHint { symbol: "Options" }
        x: parent.width-width-84; y: root.actionY; z: 2
        width: 40
        Canvas {
            id: refreshIcon
            anchors.centerIn: parent; width: 24; height: 24
            onPaint: {
                const ctx = getContext("2d")
                ctx.lineWidth = 2; ctx.strokeStyle = root.colors.text
                ctx.beginPath(); ctx.arc(12,12,8,0.15,5.55); ctx.stroke()
                ctx.beginPath(); ctx.moveTo(12,7); ctx.lineTo(19,7); ctx.lineTo(19,0); ctx.stroke()
            }
        }
        Label { visible: !!root.refreshText; text: root.refreshText; anchors.right: parent.right; y: 43; color: root.mint }
        selected: root.refreshText !== ""
        tip: "Rescan local games and artwork"; shortcut: "F5"
        onClicked: root.rebuild()
    }
    Rectangle { y: root.banner; width: parent.width; height: 1; color: root.colors.edge }
    Rectangle { y: root.banner+69; width: parent.width; height: 1; color: root.colors.edge }
    component ActionIcon: Item {
        id: glyph
        required property string kind
        required property color ink
        width: 18; height: 18
        readonly property var pixels: {
            switch (kind) {
            case "play": return [".#",".###",".#####",".#######",".########",".#######",".#####",".###",".#"]
            case "history": return ["..#####",".#.....#","#...#...#","#...#...#","#...###.#","#.......#","#.......#",".#.....#","..#####"]
            case "folder": case "show": return ["","####","#...#####","#.......#","#########","#.......#","#.......#","#########"]
            case "update": return ["....#","...###","..#.#.#",".#..#..#","....#","....#","#.......#","#.......#","#########"]
            case "import": return ["....#","....#",".#..#..#","..#.#.#","...###","....#","#.......#","#.......#","#########"]
            case "mod": case "patched": case "patch": return [".....###","....#...#","...#.#..#","..#...##",".#..#.#","#.#..#","#..##","#..#",".##"]
            case "rollback": return ["","...#","..#",".#######","..#.....#","...#....#","........#","...#####"]
            case "rename": return ["......##",".....#.##","....#.#.#","...#...#","..#...#",".#...#",".##.#",".###","###..####"]
            case "art": return ["#########","#.......#","#.#.....#","#.....#.#","#....#.##","#..##...#","#.#.....#","##......#","#########"]
            case "search": return ["..###",".#...#","#.....#","#.....#","#.....#",".#...#","..###.#",".......#","........#"]
            case "star": return ["....#","...#.#","...#.#","###...###",".#.....#","..#...#","..#.#.#",".#.#.#.#",".##...##"]
            case "cancel": return ["#.......#",".#.....#","..#...#","...#.#","....#","...#.#","..#...#",".#.....#","#.......#"]
            default: return ["...###","#########",".#.....#",".#.#.#.#",".#.#.#.#",".#.#.#.#",".#.#.#.#",".#.....#","..#####"]
            }
        }
        Repeater {
            model: glyph.pixels
            Item {
                id: line
                required property int index
                required property string modelData
                y: index*2
                Repeater {
                    model: line.modelData.length
                    Rectangle {
                        required property int index
                        x: index*2; width: 2; height: 2
                        visible: line.modelData[index] === "#"
                        color: glyph.ink
                    }
                }
            }
        }
    }
    component LibraryTab: Button {
        color: "transparent"
        Rectangle {
            anchors.bottom: parent.bottom; anchors.bottomMargin: -4
            width: parent.width; height: 3; radius: 1
            color: root.mint; visible: parent.selected
        }
        HoverHandler { id: tabHover }
        Rectangle {
            anchors.fill: parent; radius: 6; color: Qt.rgba(root.mint.r,root.mint.g,root.mint.b,0.12)
            opacity: tabHover.hovered && !root.controller && !parent.selected ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 90 } }
        }
    }
    Row {
        id: libraryTabs
        x: 32; y: root.barY; spacing: 8
        LibraryTab { caption: "All games"; selected: root.section === 0; onClicked: root.choose(0) }
        LibraryTab { caption: "Favourites"; selected: root.section === 1; onClicked: root.choose(1) }
        Rectangle { width: 1; height: 24; y: 6; color: root.colors.edge }
        LibraryTab {
            caption: "      Collections"; tip: "Open collections"; shortcut: "C"
            selected: root.section === 2
            onClicked: collectionsPanel.open()
            Rectangle {
                x: 14; y: 13; width: 17; height: 12; radius: 2
                color: root.mint
                Rectangle { y: -3; width: 8; height: 5; radius: 1; color: root.mint }
            }
        }
    }
    property int folderAction: -1
    function folderCommand(i) {
        collectionsPanel.manage(["games","rename","delete"][i])
    }
    Rectangle {
        visible: root.section === 2
        x: 32; y: root.banner+74; width: root.width-64; height: root.height < 580 ? 48 : 60
        color: root.colors.panel; radius: 9
        Label {
            x: 18; anchors.verticalCenter: parent.verticalCenter; width: folderButtons.x-32
            text: root.collection; font.pixelSize: 20; font.weight: Font.DemiBold
        }
        Row {
            id: folderButtons
            anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Repeater {
                model: ["Add or remove games","Rename","Delete collection"]
                Button {
                    required property int index
                    required property string modelData
                    caption: modelData; removal: index === 2
                    selected: root.folderAction === index
                    onHovered: root.folderAction = index
                    onClicked: root.folderCommand(index)
                }
            }
        }
    }
    Row {
        id: tools
        readonly property int dropdownWidth: root.width < 1010 ? 100 : 172
        anchors.right: parent.right; anchors.rightMargin: 32; y: root.barY; spacing: 6; z: 1
        Button {
            id: sortButton
            PadHint { symbol: "R2" }
            width: tools.dropdownWidth
            tip: "Sort by last play or import, or by title"; shortcut: "T"
            caption: root.menuLabel(true, root.sortOrder) + "     "
            selected: root.platformOpen && root.sorting
            Label {
                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                text: sortButton.selected ? "▴" : "▾"; color: root.mint
            }
            onClicked: root.openPlatforms(true)
        }
        Button {
            id: platformButton
            PadHint { symbol: "Square" }
            tip: "Filter by platform"; shortcut: "P"
            width: tools.dropdownWidth; caption: root.menuLabel(false, root.platform) + "     "
            selected: (root.platformOpen && !root.sorting) || root.platform !== 0
            Label {
                anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                text: root.platformOpen && !root.sorting ? "▴" : "▾"; color: root.mint
            }
            onClicked: root.openPlatforms()
        }
        Rectangle {
            width: 82; height: 36; radius: 8; color: root.colors.edge
            Row {
                x: 1; y: 1
                ViewButton { rows: false }
                ViewButton { rows: true }
            }
            Rectangle { x: 40; y: 1; width: 1; height: 34; color: root.colors.edge }
            PadHint { symbol: "Triangle" }
        }
    }
    Item {
        visible: root.platformOpen; anchors.fill: parent; z: 4
        MouseArea { anchors.fill: parent; onClicked: root.platformOpen = false }
        Rectangle {
            x: tools.x+(root.sorting ? sortButton.x : platformButton.x); y: tools.y+42; width: tools.dropdownWidth; height: options.height+12
            radius: 10; color: root.colors.panel; border.color: root.colors.edge
            Column {
                id: options
                x: 6; y: 6; width: parent.width-12
                Repeater {
                    model: root.choices
                    Rectangle {
                        id: option
                        required property int index
                        required property string modelData
                        width: options.width; height: 36; radius: 6
                        readonly property bool active: root.highlighted === index
                        color: active ? root.colors.selection : "transparent"
                        Behavior on color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 80 } }
                        Rectangle { width: 3; height: 20; y: 8; radius: 1; color: root.mint; visible: option.active }
                        Label { x: 10; width: parent.width-32; color: option.active ? root.mint : root.colors.text; anchors.verticalCenter: parent.verticalCenter; text: root.menuLabel(root.sorting, option.index) }
                        Label { anchors.right: parent.right; anchors.rightMargin: 7; anchors.verticalCenter: parent.verticalCenter; text: "✓"; color: root.mint; visible: (root.sorting ? root.sortOrder : root.platform) === option.index }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            onPositionChanged: if (!root.controller) root.highlighted = option.index
                            onClicked: root.applyChoice(option.index)
                        }
                    }
                }
            }
        }
    }
    Rail { view: grid; objectName: "libraryRail" }
    GridView {
        id: grid
        objectName: "libraryGrid"
        x: 24; y: root.banner + (root.section === 2 ? (root.height < 580 ? 124 : 142) : 78); width: parent.width-48; height: parent.height-y-74
        clip: true; boundsBehavior: Flickable.StopAtBounds
        cellWidth: root.list ? width : Math.floor(width / Math.max(1,Math.floor(width/238)))
        cellHeight: root.list ? 76 : Math.min(Math.round(cellWidth*0.79)+84,Math.max(236,height))
        model: catalog.games
        delegate: Item {
            id: card
            required property var modelData
            required property int index
            width: grid.cellWidth; height: grid.cellHeight
            function containsTile(pos) {
                return tile.contains(tile.mapFromItem(grid.contentItem, pos.x, pos.y))
            }
            Rectangle {
                id: tile
                anchors.fill: parent; anchors.margins: 8; radius: 10
                readonly property bool highlighted: card.GridView.isCurrentItem && !root.settingsSelected && root.folderAction < 0
                color: highlighted ? root.colors.selection : root.colors.panel
                border.width: highlighted ? 3 : 1
                border.color: highlighted ? root.mint : root.colors.edge
                Behavior on color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 100 } }
                Behavior on border.color { enabled: !paletteChange.running && !themePanel.visible; ColorAnimation { duration: 85 } }
                Rectangle {
                    id: art
                    x: root.list ? 6 : 4; y: root.list ? 6 : 4; width: root.list ? 52 : parent.width-8; height: root.list ? 48 : parent.height-74
                    radius: 8
                    color: root.colors.background
                    Image {
                        anchors.fill: parent; opacity: root.themeIndex === 0 ? 0.68 : 0.28; visible: cover.status !== Image.Ready && !root.list
                        source: "qrc:/garden.png"; sourceClipRect: Qt.rect(1,510,764,512)
                    }
                    Sprout {
                        anchors.centerIn: parent; width: root.list ? 32 : Math.round(parent.height*0.42); height: width
                        visible: cover.status !== Image.Ready
                    }
                    Image {
                        id: cover
                        anchors.fill: parent; fillMode: Image.PreserveAspectFit
                        source: card.modelData.cover; asynchronous: true; cache: false
                        sourceSize: Qt.size(512,512)
                    }
                }
                Label {
                    x: root.list ? 76 : 16; y: root.list ? 7 : art.height+10; width: (root.list ? duration.x-12 : favourite.x)-x
                    text: card.modelData.title; font.pixelSize: root.list ? 17 : 19; font.weight: Font.DemiBold
                }
                Rectangle {
                    id: platformBadge
                    x: root.list ? 76 : 16; y: root.list ? 32 : art.height+38
                    height: 21; width: platformName.implicitWidth+14
                    radius: 5; border.color: root.colors.edge; color: root.colors.background
                    Label {
                        id: platformName; anchors.centerIn: parent
                        text: card.modelData.platform; font.pixelSize: 12; font.weight: Font.DemiBold
                    }
                }
                Label {
                    x: platformBadge.x+platformBadge.width+10; y: platformBadge.y+1; color: root.colors.info
                    width: (root.list ? duration.x-12 : favourite.x)-x; font.pixelSize: 13
                    text: !card.modelData.available ? "Missing ROM" : card.modelData.played || card.modelData.source
                }
                Canvas {
                    visible: tile.highlighted && !root.list
                    property color marker: root.mint
                    onMarkerChanged: requestPaint()
                    onVisibleChanged: if (visible) requestPaint()
                    x: 9; y: 9; width: 22; height: 22
                    onPaint: {
                        let ctx = getContext("2d")
                        ctx.fillStyle = root.mint
                        ctx.beginPath(); ctx.moveTo(0,0); ctx.lineTo(20,0); ctx.lineTo(0,20); ctx.fill()
                    }
                }
                Rectangle {
                    id: duration
                    objectName: "cardPlaytime"
                    width: timeLabel.implicitWidth + (root.list ? 0 : 14)
                    height: 24; radius: 6
                    x: (root.list ? favourite.x-12 : art.x+art.width-8)-width
                    y: root.list ? (parent.height-height)/2 : art.y+8
                    color: root.list ? "transparent" : root.fade(0.92)
                    Label {
                        id: timeLabel
                        color: root.colors.highlight
                        anchors.centerIn: parent
                        text: root.playTime(card.modelData.minutes)
                        font.pixelSize: root.list ? 15 : 13
                        font.weight: Font.DemiBold
                    }
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                    onClicked: { root.forceActiveFocus(); grid.currentIndex = card.index; root.details = true }
                }
                Item {
                    id: favourite
                    objectName: "favouriteButton"
                    width: 36; height: 36
                    anchors.right: parent.right; anchors.rightMargin: 8
                    y: root.list ? (parent.height-height)/2 : art.height+18
                    Rectangle {
                        anchors.centerIn: parent
                        width: 26; height: 26; radius: 6
                        visible: starArea.containsMouse
                        color: Qt.tint(root.colors.panel, Qt.rgba(root.colors.highlight.r, root.colors.highlight.g, root.colors.highlight.b, starArea.pressed ? 0.28 : 0.12))
                        border.color: root.colors.highlight
                    }
                    Canvas {
                        anchors.centerIn: parent
                        width: 20; height: 20
                        property bool filled: card.modelData.starred
                        property color ink: filled || starArea.containsMouse ? root.colors.highlight : root.quiet
                        onFilledChanged: requestPaint()
                        onInkChanged: requestPaint()
                        onPaint: {
                            const ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.beginPath()
                            ctx.moveTo(10, 2)
                            ctx.lineTo(12.5, 7.5)
                            ctx.lineTo(18.5, 8)
                            ctx.lineTo(14, 12)
                            ctx.lineTo(15.25, 18)
                            ctx.lineTo(10, 15)
                            ctx.lineTo(4.75, 18)
                            ctx.lineTo(6, 12)
                            ctx.lineTo(1.5, 8)
                            ctx.lineTo(7.5, 7.5)
                            ctx.closePath()
                            ctx.lineJoin = "round"
                            ctx.lineWidth = 1.5
                            ctx.strokeStyle = ink
                            ctx.stroke()
                            if (filled) { ctx.fillStyle = ink; ctx.fill() }
                        }
                    }
                    MouseArea {
                        id: starArea
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.forceActiveFocus(); grid.currentIndex = card.index; root.star() }
                    }
                }
            }
        }
        Column {
            id: emptyState
            objectName: "libraryEmpty"
            anchors.centerIn: parent
            width: parent.width; spacing: 6
            visible: !grid.count
            readonly property bool filtered: !!search.text || root.platform !== 0
            Item {
                width: 132; height: 92; anchors.horizontalCenter: parent.horizontalCenter
                Rectangle { x: 12; y: 78; width: 108; height: 4; color: root.colors.edge }
                Rectangle { x: 28; y: 82; width: 76; height: 4; color: root.colors.panel }
                Rectangle { x: 46; y: 58; width: 40; height: 20; color: root.colors.selection }
                Rectangle { x: 42; y: 50; width: 48; height: 8; color: root.mint }
                Rectangle { x: 50; y: 62; width: 4; height: 12; color: root.colors.edge }
                Sprout { x: 38; y: -1; width: 55; height: 55; visible: !emptyState.filtered && root.section === 0 }
                ActionIcon {
                    x: 57; y: 17; scale: 2
                    visible: emptyState.filtered || root.section !== 0
                    kind: emptyState.filtered ? "search" : root.section === 1 ? "star" : "folder"
                    ink: root.section === 1 && !emptyState.filtered ? root.colors.highlight : root.mint
                }
                Repeater {
                    model: [ [16,34], [100,12], [114,52] ]
                    Item {
                        required property var modelData
                        x: modelData[0]; y: modelData[1]
                        Rectangle { x: 4; width: 2; height: 10; color: root.colors.highlight }
                        Rectangle { y: 4; width: 10; height: 2; color: root.colors.highlight }
                    }
                }
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                font.pixelSize: 20; font.weight: Font.DemiBold
                text: emptyState.filtered ? "No matching games" : root.section === 1 ? "No favourites yet" :
                    root.section === 2 ? "This collection is empty" : "Your library is empty"
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter; color: root.quiet
                text: emptyState.filtered ? (root.platform ? "Try another platform or choose All platforms." : "Try another title or clear your search.") :
                    root.section === 1 ? "Star a game in All games to add it here." :
                    root.section === 2 ? "Choose Add or remove games to fill this collection." :
                    "Choose Import or drop a ROM, patch or folder here."
            }
        }
    }
    Label { x: 32; y: parent.height-48; text: catalog.status; color: root.mint; width: Math.max(0, prompts.x-48) }
    Row {
        id: prompts
        visible: root.exitProgress === 0
        anchors.right: parent.right; anchors.rightMargin: 32; y: parent.height-48
        spacing: 26
        Row {
            visible: root.platformOpen; spacing: 18
            Prompt { keys: "← →"; pad: "horizontal"; action: root.sorting ? "Platform" : "Sort" }
            Prompt { keys: "↑ ↓"; pad: "vertical"; action: "Choose" }
            Prompt { keys: "Enter"; pad: "Cross"; action: "Apply" }
            Prompt { keys: "Esc"; pad: "Circle"; action: "Cancel" }
        }
        Prompt { visible: !root.platformOpen && root.section === 2
            keys: root.folderAction < 0 ? "↑" : "← →"; pad: root.folderAction < 0 ? "vertical" : "horizontal"
            action: "Folder controls" }
        Prompt { visible: !root.platformOpen; keys: "Q E"; pad: "L1 / R1"; action: "Tabs" }
        Row {
            visible: root.section !== 2 && !root.controller && !root.platformOpen; spacing: 26
            Prompt { keys: "P"; action: "Platform" }
            Prompt { keys: "F"; action: "Favourite" }
        }
        Row {
            visible: root.section !== 2 && root.controller && !root.platformOpen
            spacing: 8
            Keycap { visible: !root.sony; keyName: root.buttonName("Create") }
            Item {
                visible: root.sony
                width: 20; height: 24
                Accessible.name: "Create"
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        x: 9; y: 2; width: 2; height: 9; radius: 1
                        color: root.quiet
                        transform: Rotation { origin.x: 1; origin.y: 13; angle: (index-1)*40 }
                    }
                }
                HoverHandler { id: createHover }
                Rectangle {
                    visible: createHover.hovered && !bin.visible && !root.details && !root.importing
                    anchors.bottom: parent.top; anchors.bottomMargin: 6
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: root.colors.edge; radius: 6; width: 174; height: 32
                    Row {
                        anchors.centerIn: parent; spacing: 8
                        Keycap { keyName: "F" }
                        Label { text: "Favourite"; height: 24; verticalAlignment: Text.AlignVCenter }
                    }
                }
            }
            Label { text: "Favourite"; height: 24; verticalAlignment: Text.AlignVCenter; color: root.quiet }
        }
        Prompt { visible: !root.platformOpen; keys: "Enter"; pad: "Cross"
            action: root.settingsSelected ? "Settings" : root.folderAction >= 0 ? "Select" : root.section === 2 && !grid.count ? "Edit games" : "Details" }
        Prompt {
            visible: root.controller && !root.platformOpen
            keys: ""; pad: root.hasTouchpad ? "Touchpad" : root.centrePair; action: "(Hold) Exit"
        }
    }
    Rectangle {
        z: 8
        visible: root.exitProgress > 0
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 18
        width: root.hasTouchpad ? 264 : 302; height: 64; radius: 12
        color: root.colors.background; border.color: root.colors.edge
        Canvas {
            id: exitRing
            x: 14; y: 10; width: 44; height: 44
            property real progress: root.exitProgress
            onProgressChanged: requestPaint()
            onPaint: {
                let ctx = getContext("2d")
                ctx.clearRect(0,0,width,height)
                ctx.lineWidth = 4
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.arc(22,22,18,0,2*Math.PI)
                ctx.strokeStyle = root.colors.edge
                ctx.stroke()
                ctx.beginPath()
                ctx.arc(22,22,18,-Math.PI/2,2*Math.PI*progress-Math.PI/2)
                ctx.strokeStyle = root.mint
                ctx.stroke()
            }
        }
        Row {
            x: 70; y: 8; spacing: 8
            PadIcon { visible: root.hasTouchpad; shape: "Touchpad"; ink: root.colors.text }
            Label { text: (root.hasTouchpad ? "" : root.centrePair + " ") + "(Hold) Exit"; height: 22; verticalAlignment: Text.AlignVCenter; font.weight: Font.DemiBold }
        }
        Label { x: 70; y: 34; text: "Release to cancel"; color: root.quiet; font.pixelSize: 13 }
    }
    Item {
        id: themePanel
        objectName: "themePanel"
        anchors.fill: parent; visible: false; z: 12
        property string error: ""
        function open() {
            root.settingsSelected = false
            root.folderAction = -1
            root.forceActiveFocus()
            error = ""
            visible = true
        }
        function cancel() {
            root.themeIndex = root.savedTheme
            visible = false
        }
        function applyTheme() {
            if (!catalog.saveTheme(root.themeIndex)) {
                error = "Cannot save theme. Check the Config folder."
                return
            }
            root.savedTheme = root.themeIndex
            visible = false
        }
        function navigate(key) {
            if (key === Qt.Key_Escape || key === Qt.Key_F1) cancel()
            else if (key === Qt.Key_Return || key === Qt.Key_Enter) applyTheme()
            else if (key === Qt.Key_Left || key === Qt.Key_Up || key === Qt.Key_Q)
                root.themeIndex = (root.themeIndex+root.themes.length-1)%root.themes.length
            else if (key === Qt.Key_Right || key === Qt.Key_Down || key === Qt.Key_E)
                root.themeIndex = (root.themeIndex+1)%root.themes.length
        }
        MouseArea { anchors.fill: parent; onClicked: themePanel.cancel(); onWheel: wheel => wheel.accepted = true }
        Rectangle {
            anchors.bottom: parent.bottom; width: parent.width; height: 262
            color: root.color
            Rectangle { width: parent.width; height: 1; color: root.colors.edge }
            MouseArea { anchors.fill: parent }
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(940,parent.width-64); height: parent.height
                Label { y: 18; text: "Library settings   /   Theme"; font.pixelSize: 19; font.weight: Font.DemiBold }
                Label { y: 22; anchors.right: parent.right; text: "Live preview"; color: root.colors.info }
                Row {
                    y: 58; width: parent.width; spacing: 14
                    Repeater {
                        model: root.themes
                        Rectangle {
                            required property int index
                            required property var modelData
                            readonly property bool chosen: root.themeIndex === index
                            width: (parent.width-28)/3; height: 126; radius: 10
                            color: modelData.panel
                            border.width: chosen ? 3 : 1
                            border.color: chosen || pick.containsMouse ? modelData.accent : modelData.edge
                            ThemeBanner {
                                theme: index
                                x: 5; y: 5; width: parent.width-10; height: 70
                            }
                            Label {
                                x: 14; y: 90; text: modelData.name; color: modelData.text
                                font.weight: Font.DemiBold
                            }
                            Row {
                                anchors.right: parent.right; anchors.rightMargin: 14; y: 94; spacing: 5
                                Repeater {
                                    model: [modelData.accent,modelData.highlight,modelData.info]
                                    Rectangle { required property string modelData; width: 12; height: 12; radius: 6; color: modelData }
                                }
                            }
                            MouseArea {
                                id: pick; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: root.themeIndex = index
                            }
                        }
                    }
                }
                Label {
                    y: 211; width: parent.width-258; text: themePanel.error || "The Player uses this theme next time you launch a game."
                    color: themePanel.error ? root.colors.danger : root.quiet
                    visible: !root.controller || !!themePanel.error
                }
                Row {
                    visible: root.controller && !themePanel.error
                    y: 209; spacing: 20
                    Prompt { keys: "Left Right"; pad: "horizontal"; action: "Theme" }
                    Prompt { keys: "Enter"; pad: "Cross"; action: "Apply" }
                    Prompt { keys: "Esc"; pad: "Circle"; action: "Cancel" }
                }
                Row {
                    anchors.right: parent.right; y: 204; spacing: 12
                    Button { width: 114; caption: "Cancel"; onClicked: themePanel.cancel() }
                    Button { width: 114; selected: true; caption: "Apply"; onClicked: themePanel.applyTheme() }
                }
            }
        }
    }
    DropArea {
        anchors.fill: parent
        enabled: !themePanel.visible && !root.details && !root.importing && !root.platformOpen && !bin.visible && !collectionsPanel.visible
        onDropped: drop => {
            if (drop.hasUrls && drop.urls.length === 1) {
                let file = drop.urls[0]
                drop.acceptProposedAction()
                Qt.callLater(function() { root.perform("drop", file) })
            }
        }
    }
    Rectangle {
        id: collectionsPanel
        objectName: "collectionsPanel"
        anchors.fill: parent; z: 8; visible: false; color: root.fade(0.78)
        property string stage: ""
        property string error: ""
        property var rows: []
        property var libraryRows: []
        function filterGames() {
            const term = pickerSearch.text.trim().toLowerCase()
            rows = libraryRows.filter(row => row[0].toLowerCase().includes(term)).concat([["Done","back"]])
            optionsList.currentIndex = 0
            optionsList.positionViewAtBeginning()
        }
        readonly property bool editing: stage === "create" || stage === "rename"
        function open() {
            visible = true
            error = ""
            stage = ""
            root.forceActiveFocus()
            const groups = catalog.collections()
            rows = groups.map(item => [item.name, "pick", item.size + (item.size === 1 ? " game" : " games")])
                .concat([["New collection","create"],["Back","back"]])
            optionsList.currentIndex = Math.max(0,groups.findIndex(item => item.name === root.collection))
            optionsList.positionViewAtIndex(optionsList.currentIndex,ListView.Contain)
        }
        function manage(mode) {
            visible = true
            stage = mode
            error = ""
            root.forceActiveFocus()
            if (mode === "games") {
                pickerSearch.clear()
                libraryRows = catalog.collectionGames(root.collection).map(item =>
                    [item.title + "   /   " + item.platform,"game",item.member ? "Remove" : "Add",item.id])
                filterGames()
            } else if (editing) {
                rows = [["Save","save"],["Cancel","back"]]
                field.text = mode === "rename" ? root.collection : ""
                field.forceActiveFocus()
                field.selectAll()
            } else {
                rows = [["Cancel","back"],["Delete collection","delete"]]
            }
            optionsList.currentIndex = 0
            optionsList.positionViewAtBeginning()
        }
        function closePanel() {
            visible = false
            root.forceActiveFocus()
            root.folderAction = -1
        }
        function back() {
            if (stage === "create") open()
            else closePanel()
        }
        function enterFolder(name) {
            closePanel()
            root.collection = name
            search.clear()
            root.platform = 0
            root.choose(2)
        }
        function act(i) {
            const row = rows[i]
            if (!row) return
            error = ""
            switch (row[1]) {
            case "back": back(); break
            case "pick": enterFolder(row[0]); break
            case "create": manage("create"); break
            case "game": {
                const selected = root.game ? root.game.id : ""
                error = catalog.editCollection("toggle",root.collection,row[3])
                if (error) return
                const updated = rows.slice()
                updated[i] = [row[0],"game",row[2] === "Add" ? "Remove" : "Add",row[3]]
                libraryRows[libraryRows.findIndex(item => item[3] === row[3])] = updated[i]
                rows = updated
                optionsList.currentIndex = i
                optionsList.positionViewAtIndex(i,ListView.Contain)
                root.update()
                root.selectId(selected)
                break
            }
            case "save": {
                const name = field.text.trim()
                error = catalog.editCollection(stage,stage === "create" ? "" : root.collection,name)
                if (error) { field.forceActiveFocus(); return }
                if (stage === "create") enterFolder(name)
                else { root.collection = name; root.update(); closePanel() }
                break
            }
            case "delete":
                error = catalog.editCollection("delete",root.collection,"")
                if (error) return
                root.collection = ""
                closePanel()
                root.choose(0)
                break
            }
        }
        function navigate(key) {
            if (key === Qt.Key_Escape) back()
            if (stage === "games" && key === Qt.Key_Slash) pickerSearch.begin()
            if (key === Qt.Key_Up) optionsList.decrementCurrentIndex()
            if (key === Qt.Key_Down) optionsList.incrementCurrentIndex()
            if (key === Qt.Key_Return || key === Qt.Key_Enter) act(optionsList.currentIndex)
        }
        MouseArea { anchors.fill: parent; onClicked: collectionsPanel.back() }
        Rectangle {
            anchors.centerIn: parent; width: 500
            height: Math.min(root.height-44, 154 + (collectionsPanel.stage === "games" ? 52 + (collectionsPanel.libraryRows.length+1)*42 : optionsList.count*42 + (collectionsPanel.editing ? 52 : 0)))
            radius: 14; color: root.colors.panel; border.color: root.colors.edge
            MouseArea { anchors.fill: parent }
            Label { x: 28; y: 22; color: root.mint
                text: collectionsPanel.stage === "delete" ? "DELETE COLLECTION?" :
                    collectionsPanel.stage === "games" ? "ADD OR REMOVE GAMES" :
                    collectionsPanel.editing ? (collectionsPanel.stage === "create" ? "NEW COLLECTION" : "RENAME COLLECTION") : "COLLECTIONS" }
            Label {
                x: 28; y: 50; width: 444; font.pixelSize: 20; font.weight: Font.DemiBold
                text: collectionsPanel.stage ? (collectionsPanel.stage === "create" ? "Collection name" : root.collection) :
                    (optionsList.count > 2 ? "View collection" : "Create your first collection")
            }
            Rectangle {
                x: 28; y: 90; width: 444; height: 40; radius: 7; color: root.colors.background; border.color: root.mint
                visible: collectionsPanel.editing
                TextInput {
                    id: field
                    anchors.fill: parent; anchors.margins: 10; color: root.colors.text; clip: true
                    font.family: "Segoe UI"; selectionColor: root.mint; selectedTextColor: root.colors.background
                    maximumLength: 40; font.pixelSize: 15; selectByMouse: true
                    Keys.onPressed: event => {
                        if ([Qt.Key_Return,Qt.Key_Enter,Qt.Key_Escape,Qt.Key_Down,Qt.Key_Up].includes(event.key)) {
                            event.accepted = true
                            if (!event.isAutoRepeat) collectionsPanel.navigate(event.key)
                        }
                    }
                }
            }
            GameSearch {
                id: pickerSearch
                visible: collectionsPanel.stage === "games"
                x: 28; y: 92; width: 444
                onTextChanged: if (visible) collectionsPanel.filterGames()
            }
            Rail { view: optionsList }
            ListView {
                id: optionsList
                x: 28; y: collectionsPanel.editing || pickerSearch.visible ? 144 : 92; width: 444; height: parent.height-y-54
                model: collectionsPanel.rows; clip: true; spacing: 6
                boundsBehavior: Flickable.StopAtBounds; keyNavigationWraps: true
                delegate: Button {
                    required property int index
                    required property var modelData
                    width: 444; selected: optionsList.currentIndex === index
                    removal: modelData[1] === "delete" || modelData[2] === "Remove"
                    caption: ["pick","game"].includes(modelData[1]) ? "" : modelData[0]
                    onHovered: optionsList.currentIndex = index
                    onClicked: collectionsPanel.act(index)
                    Label {
                        visible: ["pick","game"].includes(modelData[1]); text: modelData[0]
                        x: 14; width: 336; anchors.verticalCenter: parent.verticalCenter
                    }
                    Label {
                        text: modelData[2] || ""; color: text === "Add" ? root.mint : text === "Remove" ? root.colors.danger : root.quiet
                        anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                    }
                }
            }
            Label {
                x: 28; y: parent.height-41; width: 444; color: collectionsPanel.error ? root.colors.danger : root.quiet
                text: collectionsPanel.error || (collectionsPanel.stage === "delete" ? "All games and saves will be kept." :
                    collectionsPanel.editing ? "Type a name with the keyboard." :
                    collectionsPanel.stage === "games" ? (optionsList.count === 1 ? "No matching games." : "Changes apply immediately. Games stay in the library.") : "Select a collection to open it or create a new one.")
            }
        }
    }
    Rectangle {
        id: bin
        objectName: "recycleBin"
        anchors.fill: parent; z: 6; visible: false; color: root.fade(0.78)
        property var dataSet: ({})
        property string note: ""
        property string pending: ""
        property int actionIndex: 0
        property var entry: (dataSet.rows || [])[entries.currentIndex]
        readonly property var buttons: pending ? ["Cancel",pending === "empty" ? "Empty bin" : "Delete permanently"] :
            entry ? ["Restore","Delete permanently","Empty bin","Close"] : ["Close"]
        function open() {
            root.forceActiveFocus()
            pending = ""
            note = ""
            actionIndex = 0
            showRows(actions.recycleBin())
        }
        function showRows(rows) {
            dataSet = rows
            entries.currentIndex = entries.count ? 0 : -1
            visible = true
        }
        function back() {
            if (pending) { pending = ""; actionIndex = 0 }
            else visible = false
        }
        function act(index) {
            if (pending && index === 0) { back(); return }
            if (!pending && index === buttons.length-1) { back(); return }
            if (!entry) return
            if (!pending && index !== 0) {
                pending = index === 1 ? "delete" : "empty"
                actionIndex = 0
                return
            }
            let operation = pending || "restore"
            let result = actions.changeBin(operation,entry.slot)
            pending = ""
            actionIndex = 0
            showRows(result ? actions.recycleBin() : actions.binRows())
            note = result || (operation === "restore" ? "Game restored" :
                              operation === "empty" ? "Listed games deleted" : "Game deleted")
        }
        function navigate(key) {
            if (key === Qt.Key_Escape) back()
            else if (key === Qt.Key_Left) actionIndex = (actionIndex+buttons.length-1)%buttons.length
            else if (key === Qt.Key_Right) actionIndex = (actionIndex+1)%buttons.length
            else if (key === Qt.Key_Enter || key === Qt.Key_Return) act(actionIndex)
            else if (!pending && (key === Qt.Key_Up || key === Qt.Key_Down) && entries.count) {
                entries.currentIndex = (entries.currentIndex+entries.count+(key === Qt.Key_Up ? -1 : 1))%entries.count
                actionIndex = 0
            }
        }
        MouseArea { anchors.fill: parent; onClicked: bin.back() }
        Rectangle {
            anchors.centerIn: parent; width: 660; height: bin.pending ? 276 : Math.min(510,root.height-40)
            color: root.colors.panel; radius: 14; border.color: root.colors.edge
            MouseArea { anchors.fill: parent }
            Label {
                x: 26; y: 20; font.pixelSize: 22; font.weight: Font.DemiBold
                text: bin.pending === "empty" ? "Empty Recycle Bin?" : bin.pending ? "Delete permanently?" : "Recycle Bin"
            }
            Label {
                anchors.right: parent.right; anchors.rightMargin: 26; y: 26; color: root.mint
                text: bin.pending === "delete" && bin.entry ? bin.entry.size :
                    entries.count+(entries.count === 1 ? " game" : " games")+"   /   "+(bin.dataSet.size || "0 B")
            }
            Label {
                x: 26; y: 62; width: 608; color: root.quiet
                text: bin.pending === "empty" ? "All listed games" : bin.pending && bin.entry ? bin.entry.title :
                    bin.dataSet.error || (bin.dataSet.skipped ? bin.dataSet.skipped+" unverified entries excluded. Check Removed." : "")
            }
            Row {
                visible: !bin.pending && !bin.dataSet.error && !bin.dataSet.skipped
                x: 26; y: 60; spacing: 32
                Prompt { keys: "↑ ↓"; pad: "vertical"; action: "Game" }
                Prompt { keys: "← →"; pad: "horizontal"; action: "Action" }
                Prompt { keys: "Enter"; pad: "Cross"; action: "Select" }
                Prompt { keys: "Esc"; pad: "Circle"; action: "Back" }
            }
            Label {
                visible: !!bin.pending; x: 26; y: 102; width: 608; height: 90; wrapMode: Text.WordWrap
                color: root.colors.highlight
                text: (bin.pending === "empty" ? "All listed ROMs and managed folders, including their saves, states and backups, will be deleted. Loose-game progress stays in Data." :
                    bin.entry && bin.entry.managed ? "The entire managed folder will be deleted, including all ROM versions, saves, states and backups. The original import source stays in place." :
                    "This ROM file will be deleted. Saves and states stay in Data.") + " This cannot be undone."
            }
            Rectangle {
                visible: !bin.pending; x: 24; y: 98; width: 612; height: parent.height-210
                color: root.colors.background; radius: 8
            }
            Rail { view: entries }
            ListView {
                id: entries
                visible: !bin.pending
                x: 24; y: 98; width: 612; height: parent.height-210; clip: true
                model: bin.dataSet.rows || []
                spacing: 4
                delegate: Rectangle {
                    required property int index
                    required property var modelData
                    width: 612; height: 58; radius: 7
                    color: ListView.isCurrentItem ? root.colors.selection : root.colors.background
                    Label { x: 14; y: 7; width: 450; text: modelData.title; textFormat: Text.PlainText }
                    Label { x: 14; y: 30; color: root.quiet; font.pixelSize: 13
                        text: (modelData.managed ? "Managed folder" : "Loose ROM")+"   /   "+modelData.slot.slice(0,8) }
                    Label { anchors.right: parent.right; anchors.rightMargin: 16; y: 18; text: modelData.size; color: root.mint }
                    MouseArea { anchors.fill: parent; onClicked: { entries.currentIndex = index; bin.actionIndex = 0 } }
                }
                Label { anchors.centerIn: parent; visible: !entries.count
                    text: bin.dataSet.skipped || bin.dataSet.error ? "No verified games" : "Recycle Bin is empty" }
            }
            Label { x: 26; y: parent.height-108; width: 608; height: 44; wrapMode: Text.WordWrap
                visible: !bin.pending; color: root.mint; text: bin.note; textFormat: Text.PlainText }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; y: parent.height-58; spacing: 10
                Repeater {
                    model: bin.buttons
                    Button {
                        required property int index
                        required property string modelData
                        caption: modelData; selected: bin.actionIndex === index
                        color: selected ? (removal ? warning : root.colors.selection) : root.colors.background
                        removal: modelData === "Delete permanently" || modelData === "Empty bin"
                        border.color: selected ? (removal ? root.colors.danger : root.mint) : root.colors.edge
                        objectName: "binAction"+index
                        onHovered: bin.actionIndex = index
                        onClicked: bin.act(index)
                    }
                }
            }
        }
    }
    Rectangle {
        z: 5
        visible: !collectionsPanel.visible && (root.importing || (root.details && !!root.game))
        anchors.fill: parent; color: root.fade(0.78)
        MouseArea { anchors.fill: parent; onClicked: { if (root.history) root.history = null; else if (root.artwork) artPanel.back(); else root.dismiss() } }
        Rectangle {
            id: gameSheet
            visible: !root.artwork && !root.history
            readonly property bool split: !root.importing && !root.removing
            readonly property int step: split ? Math.min(44, Math.floor((root.height-132)/root.commands.length)) : 46
            readonly property int actionX: split ? 320 : 24
            readonly property int actionWidth: width-actionX-24
            anchors.centerIn: parent
            width: split ? 720 : 526
            height: split ? Math.max(418, 98 + step*root.commands.length) : root.removing ? 244 : 202 + step*root.commands.length
            radius: 16; color: root.colors.panel; border.color: root.colors.edge
            MouseArea { anchors.fill: parent }
            Rectangle {
                visible: gameSheet.split
                x: 1; y: 1; width: 294; height: parent.height-2; radius: 15
                color: root.colors.background
                Rectangle {
                    id: jacket
                    x: 23; y: 24; width: 248; height: Math.min(254,parent.height-190)
                    radius: 10; color: root.colors.panel
                    Image {
                        anchors.fill: parent; visible: sheetCover.status !== Image.Ready
                        source: "qrc:/garden.png"; sourceClipRect: Qt.rect(1,510,764,512)
                        opacity: root.themeIndex ? 0.32 : 0.65
                    }
                    Sprout { anchors.centerIn: parent; width: 88; height: 88; visible: sheetCover.status !== Image.Ready }
                    Image {
                        id: sheetCover
                        anchors.fill: parent; fillMode: Image.PreserveAspectFit
                        source: gameSheet.visible && gameSheet.split && root.game ? root.game.cover : ""
                        sourceSize: Qt.size(512,512); cache: false
                    }
                }
                Label {
                    x: 24; y: jacket.height+42; width: 246; color: root.mint
                    text: root.game ? root.game.platform + "    /    " + root.game.source : ""
                }
                Label {
                    x: 24; y: jacket.height+68; width: 246
                    wrapMode: Text.Wrap; maximumLineCount: 2; font.pixelSize: 22; font.weight: Font.DemiBold
                    text: root.game ? root.game.title : ""
                }
                Label {
                    x: 24; y: parent.height-53; color: root.colors.highlight
                    text: root.game ? root.playTime(root.game.minutes)+" played" : ""
                }
                Label {
                    x: 24; y: parent.height-31; color: root.game && !root.game.available ? root.colors.danger : root.quiet
                    font.pixelSize: 13
                    text: !root.game ? "" : !root.game.available ? "ROM file missing" :
                        root.game.played ? "Last played  " + root.game.played : "No recorded play date"
                }
            }
            Label {
                visible: !gameSheet.split
                x: 24; y: 19; width: parent.width-48; font.pixelSize: 21; font.weight: Font.DemiBold
                color: root.removing ? root.colors.danger : root.colors.text
                text: root.removing ? "Remove from library?" : "Add a game"
            }
            Label {
                visible: !gameSheet.split
                x: 24; y: 57; width: parent.width-48; color: root.quiet
                wrapMode: Text.Wrap; maximumLineCount: 3
                text: root.removing && root.game ? root.game.title + "\n" + (root.managed ?
                    (root.game.platform === "3DS" ? "The original, all mods and their saves will move to the Recycle Bin." :
                    "The game, saves and backups will move to the Recycle Bin.") :
                    "The ROM will move to the Recycle Bin. Saves stay in Data.") :
                    "Import a copy, apply a patch or scan a folder. Your original files stay where they are."
            }
            Column {
                objectName: "menuRows"
                x: gameSheet.actionX; y: gameSheet.split ? 22 : root.removing ? 126 : 116
                spacing: 4
                Repeater {
                    model: root.commands
                    Button {
                        id: command
                        required property int index
                        required property var modelData
                        readonly property string action: modelData[1]
                        readonly property string title: action === "star" ? (root.game && root.game.starred ?
                            "Remove favourite" : "Add favourite") : modelData[0]
                        Accessible.name: title
                        color: selected ? (removal ? warning : root.colors.selection) : root.colors.panel
                        width: gameSheet.actionWidth; height: gameSheet.step-4
                        selected: root.choice === index
                        removal: action === "askRemove" || action === "remove" || action === "removeMod"
                        onHovered: root.choice = index
                        onClicked: root.perform(action)
                        border.width: selected ? 1 : 0
                        border.color: removal ? root.colors.danger : root.mint
                        ActionIcon {
                            anchors.verticalCenter: parent.verticalCenter; x: 14
                            kind: root.modMenu || command.action === "mods" ? "mod" : command.action
                            ink: command.removal ? root.colors.danger : kind === "star" ? root.colors.highlight :
                                command.selected ? root.mint : root.colors.info
                        }
                        Label {
                            x: 50; anchors.verticalCenter: parent.verticalCenter
                            font.weight: command.selected ? Font.DemiBold : Font.Normal
                            color: command.removal ? root.colors.danger : command.selected ? root.mint : root.colors.text
                            width: parent.width-140; elide: Text.ElideRight
                            text: command.title
                        }
                        Prompt {
                            anchors.right: parent.right; anchors.rightMargin: 12; anchors.verticalCenter: parent.verticalCenter
                            visible: command.selected; keys: "Enter"; pad: "Cross"; action: ""
                        }
                    }
                }
            }
            Button {
                x: gameSheet.actionX; y: parent.height-58; width: gameSheet.actionWidth
                visible: !root.removing
                selected: root.choice === root.commands.length
                border.color: selected ? root.mint : root.colors.edge
                Accessible.name: "Close"
                Prompt { anchors.centerIn: parent; keys: "Esc"; pad: "Circle"; action: "Close" }
                onHovered: root.choice = root.commands.length
                onClicked: root.back()
            }
        }
        Rectangle {
            objectName: "historyPanel"
            visible: !!root.history
            anchors.centerIn: parent; width: 600; height: Math.min(620,root.height-32)
            radius: 14; color: root.colors.panel; border.color: root.colors.edge
            MouseArea { anchors.fill: parent }
            Label { x: 28; y: 20; color: root.mint; text: "PLAY HISTORY" }
            Label {
                x: 28; y: 46; width: 544; font.pixelSize: 22; font.weight: Font.DemiBold
                text: root.game ? root.game.title : ""
            }
            Row {
                x: 28; y: 92; spacing: 8
                Repeater {
                    model: root.history ? [["Total time",root.duration(root.history.total)],
                        ["Sessions",root.history.count],["Longest",root.duration(root.history.longest)]] : []
                    Rectangle {
                        required property var modelData
                        width: 176; height: 72; radius: 8; color: root.colors.background
                        Label { x: 16; y: 10; color: root.quiet; text: modelData[0] }
                        Label { x: 16; y: 32; color: root.mint; font.pixelSize: 20; text: modelData[1] }
                    }
                }
            }
            Label { x: 40; y: 186; color: root.quiet; text: "Last played" }
            Label { x: 244; y: 186; color: root.quiet; text: "Profile" }
            Label { anchors.right: parent.right; anchors.rightMargin: 40; y: 186; color: root.quiet; text: "Duration" }
            Rail { view: recent }
            ListView {
                id: recent
                objectName: "historyList"
                x: 28; y: 216; width: 544; height: parent.height-316
                clip: true; spacing: 3; boundsBehavior: Flickable.StopAtBounds
                model: root.history ? root.history.rows : []
                delegate: Rectangle {
                    required property var modelData
                    width: 544; height: 36; radius: 6
                    color: ListView.isCurrentItem ? root.colors.selection : root.colors.panel
                    Label { x: 12; anchors.verticalCenter: parent.verticalCenter; text: modelData.date }
                    Label { x: 216; width: 212; anchors.verticalCenter: parent.verticalCenter; text: modelData.profile }
                    Label {
                        anchors.right: parent.right; anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter; text: root.duration(modelData.ms)
                    }
                }
                Label { visible: !recent.count; anchors.centerIn: parent; text: "No sessions recorded yet" }
            }
            Label {
                x: 28; y: parent.height-86; color: root.quiet; font.pixelSize: 14
                text: "Showing up to 10 recent sessions. Session tracking began in v1.2.7."
            }
            Button {
                x: 28; y: parent.height-58; width: 544; caption: "Back"
                onClicked: root.history = null
            }
        }
        Rectangle {
            id: artPanel
            objectName: "artPanel"
            visible: root.artwork
            anchors.centerIn: parent
            width: 560; height: 438; radius: 14
            color: root.colors.panel; border.color: root.colors.edge
            property string gameId: ""
            property int tile: 0
            property int option: 0
            property int stage: 0 // previews, actions, reset confirmation
            readonly property bool icon: tile === 1
            readonly property string kind: icon ? "icon" : "cover"
            readonly property bool custom: !!root.game && !!root.game[kind].toString()
            readonly property var choices: stage === 2 ? ["Cancel","Use default"] :
                custom ? ["Change "+kind,"Use default","Back"] : ["Change "+kind,"Back"]
            function begin(id) {
                gameId = id
                tile = 0
                stage = option = 0
            }
            function back() {
                if (stage) { stage--; option = 0 }
                else root.back()
            }
            function activate(index) {
                if (!root.game || root.game.id !== gameId) { root.dismiss(); return }
                if (!stage) {
                    if (index === 2) { back(); return }
                    tile = index
                    option = 0
                    stage = 1
                    return
                }
                if (stage === 1 && index === choices.length-1 || stage === 2 && index === 0) {
                    back()
                    return
                }
                if (stage === 1 && index === 1) { stage = 2; option = 0; return }
                let action = stage === 2 ? (icon ? "clearIcon" : "clearCover") : kind
                if (actions.run(action,gameId,"")) {
                    root.selectId(gameId)
                    stage = 0
                } else stage = 1
                option = 0
                root.forceActiveFocus()
            }
            function navigate(key) {
                if (key === Qt.Key_Escape) back()
                else if (key === Qt.Key_Return || key === Qt.Key_Enter) activate(stage ? option : tile)
                else if (stage) {
                    if (key === Qt.Key_Up) option = (option+choices.length-1)%choices.length
                    if (key === Qt.Key_Down) option = (option+1)%choices.length
                } else if (key === Qt.Key_Left || key === Qt.Key_Right) tile = key === Qt.Key_Left ? 0 : 1
                else if (key === Qt.Key_Down) tile = 2
                else if (key === Qt.Key_Up && tile === 2) tile = 0
            }
            MouseArea { anchors.fill: parent }
            Label { x: 26; y: 20; color: root.mint; text: "ARTWORK" }
            Label {
                x: 26; y: 46; width: 508; font.pixelSize: 22; font.weight: Font.DemiBold
                text: root.game ? root.game.title : ""
            }
            Row {
                x: 26; y: 90; spacing: 16
                Repeater {
                    model: root.artwork ? ["Cover","Icon"] : []
                    Rectangle {
                        id: artTile
                        required property int index
                        required property string modelData
                        readonly property url own: !root.game ? "" : index ? root.game.icon : root.game.cover
                        width: 246; height: 264; radius: 10
                        color: root.colors.background; border.width: 2
                        border.color: artPanel.tile === index ? root.mint : root.colors.edge
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData
                        Item {
                            x: 14; y: 14; width: 218; height: 185
                            Image {
                                id: primaryArt
                                anchors.fill: parent; fillMode: Image.PreserveAspectFit
                                sourceSize: Qt.size(436,370); cache: false; source: artTile.own
                            }
                            Sprout {
                                anchors.centerIn: parent; width: 84; height: 84
                                visible: primaryArt.status !== Image.Ready
                            }
                        }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 207
                            text: artTile.modelData; font.pixelSize: 18; font.weight: Font.DemiBold }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; y: 235; color: root.quiet
                            text: primaryArt.status === Image.Ready ? "Custom" : "Default · Sprout" }
                        MouseArea {
                            anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                            enabled: artPanel.stage === 0
                            onPositionChanged: if (!root.controller) artPanel.tile = artTile.index
                            onClicked: { root.controller = false; artPanel.activate(artTile.index) }
                        }
                    }
                }
            }
            Button {
                x: 26; y: 378; width: 508; caption: "Back"
                enabled: artPanel.stage === 0
                selected: artPanel.tile === 2
                onHovered: artPanel.tile = 2
                onClicked: artPanel.back()
            }
            Rectangle {
                visible: artPanel.stage > 0
                anchors.fill: parent; radius: 14; color: root.fade(0.88)
                MouseArea { anchors.fill: parent; onClicked: artPanel.back() }
                Rectangle {
                    width: 396; height: 118 + artPanel.choices.length*44; radius: 12
                    color: root.colors.panel; border.color: root.colors.edge; anchors.centerIn: parent
                    MouseArea { anchors.fill: parent }
                    Label {
                        x: 20; y: 18; font.pixelSize: 19; font.weight: Font.DemiBold
                        text: artPanel.stage === 2 ? "Use default "+artPanel.kind+"?" : artPanel.icon ? "Icon" : "Cover"
                    }
                    Label {
                        x: 20; y: 48; width: 356; height: 46; color: root.quiet; wrapMode: Text.WordWrap
                        text: artPanel.stage === 2 ? "Remove the custom "+artPanel.kind+" from this game? Your image file will be kept." :
                            artPanel.icon ? "Shown in list view, the Player and new shortcuts." : "Shown on the game card in grid view."
                    }
                    Column {
                        x: 20; y: 98; spacing: 8
                        Repeater {
                            model: artPanel.choices
                            Button {
                                required property int index
                                required property string modelData
                                width: 356; caption: modelData
                                selected: artPanel.option === index
                                removal: artPanel.stage === 2 && index === 1
                                onHovered: if (artPanel.stage === 1) artPanel.option = index
                                onClicked: artPanel.activate(index)
                            }
                        }
                    }
                }
            }
        }
    }
}
