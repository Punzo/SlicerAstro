"""Export tab of the inspector: the views as pictures and movies, the mask as
a 3D model. Everything is in the page (no dialog): the options, the progress
in the button that runs, and the last file."""

import os

import qt

import slicer

from . import Sections


def theme():
    return slicer.app.property("SlicerAstroTheme")


class ViewPicker(qt.QWidget):
    """The views of the layout, one of them chosen: the active view (its amber
    frame tells which one is exported)."""

    IN_A_ROW = 5

    def __init__(self, workbench, changed):
        qt.QWidget.__init__(self)
        self.workbench = workbench
        self.changed = changed
        self.setObjectName("ExportViews")
        self.rowsLayout = qt.QVBoxLayout(self)
        self.rowsLayout.setContentsMargins(0, 0, 0, 0)
        self.rowsLayout.setSpacing(6)
        self.rows = []
        self.keys = []
        self.key = None
        # the size of the chosen view: that of the files made as on the
        # screen, and the proportions of the others
        self.viewWindow = None
        self.sizeTimer = qt.QTimer(self)
        self.sizeTimer.setSingleShot(True)
        self.sizeTimer.setInterval(100)
        self.sizeTimer.connect("timeout()", changed)

    def followSize(self):
        view = self.view()
        self.observeWindow(view.renderWindow() if view is not None else None)

    def observeWindow(self, window):
        if window is self.viewWindow:
            return
        if self.viewWindow is not None:
            self.viewWindow.RemoveObserver(self.sizeObservation)
        self.viewWindow = window
        if window is not None:
            self.sizeObservation = window.AddObserver("WindowResizeEvent", lambda *_: self.sizeTimer.start())

    def viewName(self, key):
        """The name of a view: its plane for a cube, else as in its bar"""
        if key.startswith("3D"):
            return "3D"
        orientation = slicer.app.layoutManager().sliceWidget(key).mrmlSliceNode().GetOrientation()
        bar = self.workbench.views.bars.get(key)
        return orientation if orientation in ("XY", "XZ", "ZY") or bar is None else bar.tag.text

    def updateViews(self):
        """The buttons of the views shown now, with their names."""
        mapped = self.workbench.mappedViewKeys()
        order = ("Red", "Green", "Yellow")
        keys = sorted((key for key in slicer.app.layoutManager().sliceViewNames() if key in mapped),
                      key=lambda key: (order.index(key) if key in order else len(order), key))
        keys += self.workbench.threeDKeys()
        if keys != self.keys:
            for row in self.rows:
                self.rowsLayout.removeWidget(row)
                row.hide()
                row.deleteLater()
            self.keys = keys
            self.rows = []
            for first in range(0, len(keys), self.IN_A_ROW):
                row = slicer.qSlicerAstroSegmentedButton()
                for key in keys[first:first + self.IN_A_ROW]:
                    row.button(row.addButton(key)).setObjectName(f"ExportView_{key}")
                row.connect("currentIndexChanged(int)",
                            lambda index, first=first: self.onChosen(first + index) if index >= 0 else None)
                self.rowsLayout.addWidget(row)
                self.rows.append(row)
        names = [self.viewName(key) for key in keys]
        for index, key in enumerate(keys):
            name = names[index]
            if names.count(name) > 1:
                name = f"{name} {names[:index + 1].count(name)}"
            button = self.button(index)
            button.text = name
            button.toolTip = f"The {'3D' if key.startswith('3D') else '2D'} view {name}: the one with the amber frame"
        self.choose(self.key if self.key in keys else keys[0] if keys else None)

    def button(self, index):
        return self.rows[index // self.IN_A_ROW].button(index % self.IN_A_ROW)

    def choose(self, key):
        self.key = key
        index = self.keys.index(key) if key in self.keys else -1
        for number, row in enumerate(self.rows):
            row.blockSignals(True)
            if index // self.IN_A_ROW == number:
                row.setCurrentIndex(index % self.IN_A_ROW)
            else:
                row.clearSelection()
            row.blockSignals(False)
        self.followSize()
        self.changed()

    def onChosen(self, index):
        # (the active view: comes back in ExportPanel.onActiveViewChanged)
        self.workbench.setActiveView(self.keys[index])

    def isThreeD(self):
        return self.key is not None and self.key.startswith("3D")

    def view(self):
        """The widget of the chosen view (None: no view)"""
        layoutManager = slicer.app.layoutManager()
        if self.key is None:
            return None
        if self.isThreeD():
            widget = layoutManager.threeDWidget(int(self.key[2:]))
            return widget.threeDView() if widget is not None else None
        widget = layoutManager.sliceWidget(self.key)
        return widget.sliceView() if widget is not None else None


class ResultRow(qt.QFrame):
    """The last file: its picture or an icon, its name, and its folder."""

    def __init__(self, openFolder):
        qt.QFrame.__init__(self)
        self.setObjectName("ExportResult")
        self.setProperty("astroRole", "result")
        layout = qt.QHBoxLayout(self)
        layout.setContentsMargins(10, 10, 10, 10)
        layout.setSpacing(10)
        self.picture = qt.QLabel()
        self.picture.setFixedSize(72, 48)
        self.picture.setAlignment(qt.Qt.AlignCenter)
        layout.addWidget(self.picture)
        texts = qt.QVBoxLayout()
        texts.setSpacing(2)
        self.titleLabel = qt.QLabel()
        self.titleLabel.setStyleSheet("font-weight: 600;")
        self.nameLabel = qt.QLabel()
        self.nameLabel.setObjectName("ExportResultName")
        self.nameLabel.setProperty("astroRole", "label")
        # (a long name does not widen the panel: its end is what differs)
        self.nameLabel.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)
        texts.addWidget(self.titleLabel)
        texts.addWidget(self.nameLabel)
        layout.addLayout(texts, 1)
        self.folderButton = qt.QPushButton("Open folder")
        self.folderButton.setObjectName("ExportOpenFolder")
        self.folderButton.toolTip = "Show the folder of the file in the file manager"
        self.folderButton.connect("clicked()", openFolder)
        layout.addWidget(self.folderButton)
        self.path = ""
        self.visible = False

    @staticmethod
    def sizeText(path):
        size = os.path.getsize(path) if os.path.isfile(path) else 0
        return f"{size / 1e6:.1f} MB" if size >= 1e5 else f"{max(1, round(size / 1e3))} kB"

    def showFile(self, title, path, icon, thumbnail=None):
        self.path = path
        self.titleLabel.text = f"{title} · {self.sizeText(path)}" if os.path.isfile(path) else title
        self.nameLabel.toolTip = path
        if thumbnail is not None and not thumbnail.isNull():
            ratio = self.devicePixelRatioF()
            thumbnail = Sections.roundedPixmap(thumbnail.scaled(
                self.picture.size * ratio, qt.Qt.KeepAspectRatio, qt.Qt.SmoothTransformation))
            thumbnail.setDevicePixelRatio(ratio)
            self.picture.setPixmap(thumbnail)
        else:
            self.picture.setPixmap(theme().icon(icon, "accent").pixmap(28, 28))
        self.visible = True
        self.elide()

    def elide(self):
        metrics = qt.QFontMetrics(self.nameLabel.font)
        self.nameLabel.text = metrics.elidedText(os.path.basename(self.path), qt.Qt.ElideMiddle, max(60, self.nameLabel.width))

    def resizeEvent(self, event):
        qt.QFrame.resizeEvent(self, event)
        self.elide()


class ExportPanel(qt.QWidget):

    PICTURE, MOVIE, MASK = range(3)
    MOVIE_FORMATS = ("mp4", "gif", "png")
    MOVIE_WIDTHS = (1280, 1920, 3840, 0)
    CAMERA_PATHS = ("horizontal", "vertical", "cinematic")
    FRAME_RATES = (24, 30, 60)
    NO_VIEW = "No 2D or 3D view in this layout"

    def __init__(self, workbench):
        qt.QWidget.__init__(self)
        self.workbench = workbench
        self.inspector = None
        self.setObjectName("ExportPanel")
        layout = qt.QVBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setSpacing(14)
        # the engines (C++): figures, movies, 3D models
        self.figureMaker = slicer.qSlicerAstroFigureMaker(self)
        self.movieMaker = slicer.qSlicerAstroMovieMaker(self)
        self.modelExporter = slicer.qSlicerAstroModelExporter(self)
        self.options = slicer.qSlicerAstroFigureOptions(self)
        # (the same options: a control is in one page only; those that no page
        # shows are in a hidden widget)
        self.unused = qt.QWidget(self)
        self.unused.hide()
        self.movieOptions = slicer.qSlicerAstroFigureOptions(self.unused)

        self.kind = slicer.qSlicerAstroSegmentedButton()
        self.kind.setObjectName("ExportKind")
        for text, toolTip in (
                ("Picture", "A view as a figure for articles and slides"),
                ("Movie", "The channels of a 2D view, or a turn around the data of a 3D view"),
                ("Mask", "The mask as a 3D model, for Blender, PowerPoint, web pages, 3D printing...")):
            button = self.kind.button(self.kind.addButton(text, toolTip))
            button.setIconSize(qt.QSize(16, 16))
            button.toolButtonStyle = qt.Qt.ToolButtonTextBesideIcon
        self.updateIcons()
        theme().connect("themeChanged()", self.updateIcons)
        layout.addWidget(self.kind)

        self.viewSection = qt.QWidget()
        viewLayout = qt.QVBoxLayout(self.viewSection)
        viewLayout.setContentsMargins(0, 0, 0, 0)
        viewLayout.setSpacing(8)
        viewLayout.addWidget(self.overline("View"))
        self.views = ViewPicker(workbench, self.updateState)
        viewLayout.addWidget(self.views)
        layout.addWidget(self.viewSection)

        self.pages = [self.buildPicture(), self.buildMovie(), self.buildMask()]
        for page in self.pages:
            layout.addWidget(page)

        # what cannot be done, or what went wrong: in the page
        self.message = slicer.qSlicerAstroMessageWidget()
        self.message.setObjectName("ExportMessage")
        layout.addWidget(self.message)

        folder = qt.QWidget()
        folderLayout = qt.QVBoxLayout(folder)
        folderLayout.setContentsMargins(0, 0, 0, 0)
        folderLayout.setSpacing(8)
        folderLayout.addWidget(self.overline("Folder"))
        folderControl = self.options.control("Folder")
        folderLayout.addWidget(folderControl)
        layout.addWidget(folder)

        self.result = ResultRow(self.figureMaker.openDirectory)
        layout.addWidget(self.result)

        self.figureMaker.connect("saved(QString)", self.onPictureSaved)
        self.figureMaker.connect("failed(QString, QString)", lambda path, reason: self.onFailed(reason))
        self.figureMaker.connect("optionsChanged()", self.updateState)
        self.movieMaker.connect("progress(int)", self.movieButton.setProgress)
        self.movieMaker.connect("finished(QString)", self.onMovieFinished)
        self.movieMaker.connect("failed(QString)", self.onMovieFailed)
        self.movieMaker.connect("cancelled()", self.onMovieCancelled)
        self.modelExporter.connect("finished(QString)", self.onMaskExported)
        self.modelExporter.connect("failed(QString)", self.onFailed)
        self.kind.connect("currentIndexChanged(int)", lambda index: self.onKindChanged())
        self.ready = True
        self.kind.setCurrentIndex(self.PICTURE)
        self.onKindChanged()

    # ------------------------------------------------------------------
    def updateIcons(self):
        for index, icon in enumerate(("camera", "film", "layers")):
            self.kind.button(index).setIcon(theme().icon(icon, "text"))

    @staticmethod
    def overline(text):
        label = qt.QLabel(text.upper())
        label.setProperty("astroRole", "overline")
        font = label.font
        font.setLetterSpacing(qt.QFont.AbsoluteSpacing, 0.9)
        label.setFont(font)
        return label

    def page(self):
        """A page of options: rows of a name and its control."""
        page = qt.QWidget()
        layout = qt.QGridLayout(page)
        layout.setContentsMargins(0, 0, 0, 0)
        layout.setHorizontalSpacing(12)
        layout.setVerticalSpacing(10)
        layout.setColumnStretch(1, 1)
        page.visible = False
        return page, layout

    @staticmethod
    def addRow(layout, name, control, toolTip=""):
        """A row; returns its widgets, to be shown or hidden together."""
        label = Sections.label(name, toolTip)
        row = layout.rowCount()
        layout.addWidget(label, row, 0)
        if toolTip and not control.toolTip:
            control.toolTip = toolTip
        layout.addWidget(control, row, 1)
        return label, control

    @staticmethod
    def segmented(name, choices):
        control = slicer.qSlicerAstroSegmentedButton()
        control.setObjectName(name)
        for text, toolTip in choices:
            control.addButton(text, toolTip)
        return control

    @staticmethod
    def field(name, unit, low, high, step=1., decimals=0):
        control = slicer.qSlicerAstroValueField()
        control.setObjectName(name)
        control.unit = unit
        control.decimals = decimals
        control.setRange(low, high)
        control.setSingleStep(step)
        return control

    @staticmethod
    def runButton(name, text, icon, toolTip):
        button = slicer.qSlicerAstroRunButton()
        button.setObjectName(name)
        button.text = text
        button.toolTip = toolTip
        button.pushButton().setIcon(theme().icon(icon, "on-accent"))
        return button

    def summaryLabel(self, name):
        label = Sections.label("")
        label.setObjectName(name)
        label.setAlignment(qt.Qt.AlignCenter)
        return label

    def buildPicture(self):
        page, layout = self.page()
        self.rows = {}
        for name in ("Format", "Width", "Resolution", "Quality", "Background"):
            text = "Background" if name == "Background" else "Quality" if name == "Quality" else self.options.title(name)
            self.rows[name] = self.addRow(layout, text, self.options.control(name), self.options.description(name))
        self.pictureSummary = self.summaryLabel("ExportPictureSummary")
        self.pictureButton = self.runButton("ExportPictureButton", "Save picture", "camera",
                                            "The chosen view as a file in the folder below")
        self.pictureButton.connect("clicked()", self.savePicture)
        layout.addWidget(self.pictureButton, layout.rowCount(), 0, 1, 2)
        layout.addWidget(self.pictureSummary, layout.rowCount(), 0, 1, 2)
        return page

    def buildMovie(self):
        page, layout = self.page()
        self.movieFormat = self.segmented("ExportMovieFormat", (
            ("MP4", "H.264 video: for slides, web pages and messages"),
            ("GIF", "Plays in a loop everywhere; fewer colours and larger files"),
            ("Images", "A folder with a PNG picture for each frame: for other video programs")))
        self.addRow(layout, "Format", self.movieFormat)
        # MP4 and GIF without the program that writes them: how to get it
        self.ffmpeg = slicer.qSlicerAstroFFmpegMessage()
        self.ffmpeg.setObjectName("ExportFFmpegMessage")
        self.ffmpeg.connect("programChanged()", self.updateState)
        layout.addWidget(self.ffmpeg, layout.rowCount(), 0, 1, 2)
        self.movieWidth = self.segmented("ExportMovieWidth", (
            ("HD", "1280 pixels"), ("Full HD", "1920 pixels"), ("4K", "3840 pixels"),
            ("Screen", "The pixels of the view on the screen")))
        self.addRow(layout, "Width", self.movieWidth)
        # a 2D view: its slices
        slices = qt.QWidget()
        slicesLayout = qt.QHBoxLayout(slices)
        slicesLayout.setContentsMargins(0, 0, 0, 0)
        slicesLayout.setSpacing(6)
        self.firstSlice = self.field("ExportFirstSlice", "", 1, 1)
        self.lastSlice = self.field("ExportLastSlice", "", 1, 1)
        for control in (self.firstSlice, self.lastSlice):
            control.connect("valueChanged(double)", lambda value: self.updateState())
        slicesLayout.addWidget(self.firstSlice, 1)
        slicesLayout.addWidget(Sections.label("to"))
        slicesLayout.addWidget(self.lastSlice, 1)
        self.speed = self.field("ExportSpeed", "per second", 1, 30)
        self.sliceRows = [self.addRow(layout, "Slices", slices, "First and last slice (channel) of the movie"),
                          self.addRow(layout, "Speed", self.speed, "Slices shown in a second")]
        # a 3D view: a path of its camera
        self.cameraPath = self.segmented("ExportCameraPath", (
            ("Left to right", "One turn around the vertical direction of the view"),
            ("Up and down", "One turn around the horizontal direction of the view"),
            ("Cinematic", "A turn that sees the data from above and from below, then a close-up")))
        self.cameraTime = self.field("ExportCameraTime", "s", 2, 120)
        self.frameRate = self.segmented("ExportFrameRate", (
            ("24 fps", "As in the cinema: fewer frames, made sooner"),
            ("30 fps", "As most of the videos"),
            ("60 fps", "The smoothest: twice the frames to draw (50 in a GIF)")))
        self.cameraRows = [self.addRow(layout, "Camera", self.cameraPath,
                                       "The movement of the camera: it ends where it starts, so the movie can loop"),
                           self.addRow(layout, "Duration", self.cameraTime,
                                       "Seconds of the movie: with more, the camera moves slower"),
                           self.addRow(layout, "Frame rate", self.frameRate,
                                       "Frames in a second: with more, the movement is smoother"),
                           self.addRow(layout, "Background", self.movieOptions.control("Background"),
                                       self.movieOptions.description("Background"))]
        maker = self.movieMaker
        self.movieFormat.currentIndex = self.saved("Format", 0, len(self.MOVIE_FORMATS) - 1)
        self.movieWidth.currentIndex = self.saved("Width", 1, len(self.MOVIE_WIDTHS) - 1)
        self.cameraPath.currentIndex = self.saved("CameraPath", 0, len(self.CAMERA_PATHS) - 1)
        self.speed.value = self.saved("Speed", int(maker.slicesPerSecond), 30)
        self.frameRate.currentIndex = self.saved("FrameRate", 1, len(self.FRAME_RATES) - 1)
        self.showCameraTime()
        for name, control in (("Format", self.movieFormat), ("Width", self.movieWidth), ("FrameRate", self.frameRate)):
            control.connect("currentIndexChanged(int)", lambda index, name=name: self.onMovieOption(name, index))
        self.cameraPath.connect("currentIndexChanged(int)", self.onCameraPath)
        self.speed.connect("valueChanged(double)", lambda value: self.onMovieOption("Speed", int(value)))
        self.cameraTime.connect("valueChanged(double)",
                                lambda value: self.onMovieOption(f"CameraTime/{self.path()}", int(value)))
        self.movieButton = self.runButton("ExportMovieButton", "Make movie", "film",
                                          "The movie of the chosen view as a file in the folder below")
        self.movieButton.connect("clicked()", self.makeMovie)
        self.movieButton.connect("cancelRequested()", self.movieMaker.cancel)
        layout.addWidget(self.movieButton, layout.rowCount(), 0, 1, 2)
        self.movieSummary = self.summaryLabel("ExportMovieSummary")
        layout.addWidget(self.movieSummary, layout.rowCount(), 0, 1, 2)
        self.slicesOf = None
        return page

    def buildMask(self):
        page, layout = self.page()
        self.maskName = qt.QLabel()
        self.maskName.setObjectName("ExportMaskName")
        self.maskName.setStyleSheet("font-weight: 600;")
        self.maskName.setSizePolicy(qt.QSizePolicy.Ignored, qt.QSizePolicy.Preferred)
        self.addRow(layout, "Mask", self.maskName)
        self.maskFormat = self.segmented("ExportMaskFormat", (
            ("GLB", "One file with the colours (glTF 2.0): PowerPoint, Blender, web pages"),
            ("OBJ", "With an MTL file of the colours: read by nearly all the 3D programs")))
        self.maskFormat.currentIndex = self.saved("MaskFormat", 0, 1)
        self.maskFormat.connect("currentIndexChanged(int)", lambda index: self.save("MaskFormat", index))
        self.addRow(layout, "Format", self.maskFormat)
        self.maskSegments = self.segmented("ExportMaskSegments", (
            ("Shown", "The segments shown in the 3D views"), ("All", "Also the hidden segments")))
        self.maskSegments.currentIndex = 0
        self.maskSegments.connect("currentIndexChanged(int)", lambda index: self.updateState())
        self.addRow(layout, "Segments", self.maskSegments)
        self.maskButton = self.runButton("ExportMaskButton", "Export mask", "layers",
                                         "The segments as a 3D model in the folder below")
        self.maskButton.connect("clicked()", self.exportMask)
        layout.addWidget(self.maskButton, layout.rowCount(), 0, 1, 2)
        self.maskSummary = self.summaryLabel("ExportMaskSummary")
        layout.addWidget(self.maskSummary, layout.rowCount(), 0, 1, 2)
        return page

    # ------------------------------------------------------------------
    @staticmethod
    def saved(name, default, maximum):
        """An option of the movies and of the masks, kept for the next time."""
        try:
            value = int(slicer.app.userSettings().value(f"SlicerAstro/Export/{name}", default))
        except (TypeError, ValueError):
            value = default
        return max(0, min(maximum, value))

    @staticmethod
    def save(name, value):
        slicer.app.userSettings().setValue(f"SlicerAstro/Export/{name}", value)

    def onMovieOption(self, name, value):
        self.save(name, value)
        self.updateState()

    def path(self):
        """The chosen path of the camera."""
        return self.CAMERA_PATHS[max(0, self.cameraPath.currentIndex)]

    def showCameraTime(self):
        """Each path of the camera has its duration."""
        self.cameraTime.blockSignals(True)
        self.cameraTime.value = self.saved(f"CameraTime/{self.path()}",
                                           int(self.movieMaker.suggestedDuration(self.path())), 120)
        self.cameraTime.blockSignals(False)

    def onCameraPath(self, index):
        self.showCameraTime()
        self.onMovieOption("CameraPath", index)

    def onKindChanged(self):
        self.message.clearMessage()
        kind = self.kind.currentIndex
        for index, page in enumerate(self.pages):
            page.visible = index == kind
        self.viewSection.visible = kind != self.MASK
        self.refresh()

    def maskNode(self):
        return self.inspector.masksWidget.maskNode() if self.inspector is not None else None

    def refresh(self):
        """The views and the mask of now (the tab opened, a new layout, data
        or active view)."""
        if self.ready and (self.visible or not self.views.keys):
            self.views.updateViews()

    def onActiveViewChanged(self, key):
        """The view clicked last is the one of the pictures and movies (not
        while a movie is made)."""
        if not self.movieMaker.running:
            self.views.key = key
        self.refresh()

    def updateState(self):
        """The options that make sense for the chosen view, and what will be
        written."""
        if not getattr(self, "ready", False):
            return
        view = self.views.view()
        threeD = self.views.isThreeD()
        for name in ("Resolution", "Quality", "Background"):
            shown = (name == "Resolution" and self.figureMaker.widthMillimeters > 0 or
                     name == "Quality" and self.figureMaker.format == "jpg" or name == "Background" and threeD)
            for widget in self.rows[name]:
                widget.visible = shown
        self.pictureButton.enabled = view is not None
        if view is not None:
            size = self.figureMaker.figureSize(view)
            self.pictureSummary.text = f"{size.width()} × {size.height()} pixels"
        else:
            self.pictureSummary.text = self.NO_VIEW
        for rows, shown in ((self.sliceRows, not threeD), (self.cameraRows, threeD)):
            for row in rows:
                for widget in row:
                    widget.visible = shown
        self.updateMovie(view, threeD)
        node = self.maskNode()
        self.maskName.text = node.GetName() if node is not None else "None"
        self.modelExporter.visibleOnly = self.maskSegments.currentIndex == 0
        count = self.modelExporter.numberOfSegments(node) if node is not None else 0
        self.maskButton.enabled = count > 0
        self.maskSummary.text = (f"{count} segment{'s' if count != 1 else ''}, with names and colours" if count else
                                 "Make or load a mask in the Mask tab" if node is None else
                                 "The mask is empty" if self.segmentsOf(node) == 0 else
                                 "The mask is hidden: show it, or choose All")

    @staticmethod
    def segmentsOf(node):
        return node.GetSegmentation().GetNumberOfSegments() if node.GetSegmentation() is not None else 0

    def shownData(self):
        """The ID of the data of the chosen 2D view."""
        logic = slicer.app.layoutManager().sliceWidget(self.views.key).sliceLogic()
        volume = logic.GetBackgroundLayer().GetVolumeNode() if logic.GetBackgroundLayer() is not None else None
        return volume.GetID() if volume is not None else None

    def updateMovie(self, view, threeD):
        maker = self.movieMaker
        if maker.running:
            return
        slices = maker.numberOfSlices(view) if view is not None and not threeD else 0
        # another view or other data: all its slices
        shown = (self.views.key, self.shownData(), slices) if view is not None and not threeD else None
        if shown is not None and self.slicesOf != shown:
            self.slicesOf = shown
            for control, value in ((self.firstSlice, 1), (self.lastSlice, slices)):
                control.blockSignals(True)
                control.setRange(1, max(1, slices))
                control.value = value
                control.blockSignals(False)
        maker.format = self.MOVIE_FORMATS[max(0, self.movieFormat.currentIndex)]
        maker.width = self.MOVIE_WIDTHS[max(0, self.movieWidth.currentIndex)]
        maker.firstSlice = int(self.firstSlice.value) - 1
        maker.lastSlice = int(self.lastSlice.value) - 1
        maker.slicesPerSecond = max(1., self.speed.value)
        maker.cameraDuration = max(2., self.cameraTime.value)
        maker.cameraPath = self.path()
        maker.cameraFrameRate = self.FRAME_RATES[max(0, self.frameRate.currentIndex)]
        frames = maker.numberOfFrames(view) if view is not None else 0
        self.ffmpeg.wanted = maker.format != "png"
        # (it may have been installed or removed outside meanwhile)
        self.ffmpeg.updateState()
        self.movieButton.enabled = frames > 1 and (maker.format == "png" or bool(self.ffmpeg.program()))
        size = maker.frameSize(view) if view is not None else None
        if view is None:
            self.movieSummary.text = self.NO_VIEW
        elif frames > 1 and threeD:
            self.movieSummary.text = (f"{frames} frames, {self.cameraTime.value:.0f} s, "
                                      f"{size.width()} × {size.height()} pixels")
        elif frames > 1:
            self.movieSummary.text = (f"{frames} slices in {frames / maker.slicesPerSecond:.1f} s, "
                                      f"{size.width()} × {size.height()} pixels")
        elif threeD or slices == 0:
            self.movieSummary.text = "No data in this view"
        elif slices > 1:
            self.movieSummary.text = "The first slice must be before the last one"
        else:
            self.movieSummary.text = "This view has a single slice: choose a view of a cube"

    # ------------------------------------------------------------------
    def savePicture(self):
        self.message.clearMessage()
        view = self.views.view()
        if view is not None:
            self.figureMaker.saveView(view)

    def onPictureSaved(self, path):
        self.result.showFile("Picture", path, "camera", qt.QPixmap.fromImage(self.figureMaker.thumbnail()))

    def makeMovie(self):
        self.message.clearMessage()
        view = self.views.view()
        if view is None:
            return
        self.updateState()
        self.movieButton.setProgressText("Making the movie")
        self.movieButton.setRunning(True)
        self.setOptionsEnabled(False)
        if not self.movieMaker.start(view):
            self.endMovie()

    def setOptionsEnabled(self, enabled):
        """The options of a movie do not change while it is made."""
        self.kind.enabled = enabled
        self.views.enabled = enabled
        for control in (self.movieFormat, self.movieWidth, self.speed, self.cameraPath, self.cameraTime,
                        self.frameRate, self.firstSlice, self.lastSlice, self.options.control("Folder"),
                        self.movieOptions.control("Background")):
            control.enabled = enabled

    def endMovie(self):
        self.movieButton.setRunning(False)
        self.setOptionsEnabled(True)
        # (another view clicked meanwhile)
        self.onActiveViewChanged(self.workbench.activeViewKey)
        self.updateState()

    def onMovieFinished(self, path):
        self.endMovie()
        self.result.showFile("Movie" if os.path.isfile(path) else "Images of the movie", path, "film")
        if path.endswith(".mp4") and self.movieMaker.encoder == "mpeg4":
            self.message.showMessage(
                "warning", "The FFmpeg of this computer has no H.264: the movie is in the older MPEG-4 format, "
                "which web browsers do not play. Another FFmpeg can be chosen in the settings.")

    def onMovieFailed(self, reason):
        self.endMovie()
        self.onFailed(reason)

    def onMovieCancelled(self):
        self.endMovie()

    def exportMask(self):
        self.message.clearMessage()
        self.modelExporter.format = "obj" if self.maskFormat.currentIndex == 1 else "glb"
        self.updateState()
        self.modelExporter.exportMask(self.maskNode())

    def onMaskExported(self, path):
        self.result.showFile("3D model", path, "layers")

    def onFailed(self, reason):
        self.message.showMessage("error", reason)

    def cleanup(self):
        # (first: what is cleaned up after this panel does not wake it again)
        self.ready = False
        self.views.observeWindow(None)
        theme().disconnect("themeChanged()", self.updateIcons)
        if self.movieMaker.running:
            self.movieMaker.cancel()
