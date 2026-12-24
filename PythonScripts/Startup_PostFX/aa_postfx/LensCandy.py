# -*- coding: utf-8 -*-

# Copyright (c) 2026 Les Androïds Associés
# SPDX-License-Identifier: BSD-3-Clause (see LICENSE)
#
# AA_LensCandy: one window for the lens post effects, a tab per family, each a picture picker.
#
#   Lens Dirt   dirt maps of textures/dirt LensDirt.py
#   Bokeh DOF   bokeh shapes of PostFX\bokeh            LensDOF.py
#   Glow        selected meshes glow (else the frame's highlights)  Glow.py
#   Flares      the lens presets of Flares.py, previews\<preset>.jpg (25 frames from the preset
#               renders, 2 s to 18.6 s): click to see it play, move the mouse over it to scrub
#
#   from aa_postfx import LensCandy
#   LensCandy.show()

import os

import pyfbsdk
from PySide6 import QtCore, QtGui, QtWidgets

from aa_postfx import Flares, Glow, LensDirt, LensDOF

PREVIEW_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "previews")
PREVIEW_ASPECT = 2.4      # width / height of one preview frame
PREVIEW_THUMB = 9         # frame shown in the grid: 8 s, the light well inside the frame
IMAGE_TYPES = (".png", ".jpg", ".jpeg", ".tif", ".tga")


def _images(pFolder):
    return sorted(os.path.join(pFolder, f) for f in os.listdir(pFolder) if f.lower().endswith(IMAGE_TYPES))


def _thumb(pPath, pSize):
    lReader = QtGui.QImageReader(pPath)
    lSize = lReader.size()
    if lSize.isValid():
        lReader.setScaledSize(lSize.scaled(pSize, QtCore.Qt.KeepAspectRatio))
    return QtGui.QPixmap.fromImage(lReader.read())


def _sceneEffect(pTest):
    return next((lUO for lUO in pyfbsdk.FBSystem().Scene.UserObjects if pTest(lUO)), None)


def _dirtLights(pDirt):
    lProp = pDirt.PropertyList.Find(LensDirt.LIGHT_SLOT)
    return [lProp[i] for i in range(len(lProp))] if lProp is not None else []


def _swapTexture(pEffect, pSlot, pPath, pPrefix):
    # the old texture stays in the scene: deleting a texture a live effect samples has crashed MoBu
    lProp = pEffect.PropertyList.Find(pSlot)
    lProp.DisconnectAllSrc()
    lProp.ConnectSrc(Flares._texture(pPath, pPrefix))


class Picker(QtWidgets.QListWidget):
    def __init__(self, pIconSize):
        super(Picker, self).__init__()
        self.setViewMode(QtWidgets.QListView.IconMode)
        self.setResizeMode(QtWidgets.QListView.Adjust)
        self.setMovement(QtWidgets.QListView.Static)
        self.setIconSize(pIconSize)
        self.setSpacing(6)
        self.setWordWrap(True)

    def add(self, pLabel, pPixmap, pData):
        lItem = QtWidgets.QListWidgetItem(QtGui.QIcon(pPixmap), pLabel)
        lItem.setData(QtCore.Qt.UserRole, pData)
        lItem.setToolTip(pData)
        self.addItem(lItem)

    def select(self, pData):
        for i in range(self.count()):
            if os.path.normcase(self.item(i).data(QtCore.Qt.UserRole)) == os.path.normcase(pData):
                self.setCurrentRow(i)

    def current(self):
        lItem = self.currentItem()
        return lItem.data(QtCore.Qt.UserRole) if lItem else None


class Scrub(QtWidgets.QLabel):
    """Plays a preview strip; the mouse over it scrubs through the frames."""

    def __init__(self):
        super(Scrub, self).__init__()
        self.setMouseTracking(True)
        self.setAlignment(QtCore.Qt.AlignCenter)
        self.setSizePolicy(QtWidgets.QSizePolicy.Ignored, QtWidgets.QSizePolicy.Ignored)
        self.setMinimumHeight(160)
        self.setStyleSheet("background: black")
        self._frames, self._i = [], 0
        self._timer = QtCore.QTimer(self)
        self._timer.setInterval(120)
        self._timer.timeout.connect(lambda: self._show(self._i + 1))

    def load(self, pPath):
        self._frames = splitStrip(QtGui.QPixmap(pPath))
        self._show(PREVIEW_THUMB)
        self._timer.start()

    def _show(self, pIndex):
        if not self._frames:
            self.clear()
            return
        self._i = pIndex % len(self._frames)
        self.setPixmap(self._frames[self._i].scaled(self.size(), QtCore.Qt.KeepAspectRatio, QtCore.Qt.SmoothTransformation))

    def mouseMoveEvent(self, pEvent):
        self._timer.stop()
        self._show(int(pEvent.position().x() * len(self._frames) / max(1, self.width())))

    def leaveEvent(self, pEvent):
        if self._frames:
            self._timer.start()

    def resizeEvent(self, pEvent):
        self._show(self._i)

    def hideEvent(self, pEvent):
        self._timer.stop()


def splitStrip(pStrip):
    lH = pStrip.height()
    lW = int(round(lH * PREVIEW_ASPECT))
    return [pStrip.copy(i * lW, 0, lW, lH) for i in range(pStrip.width() // max(1, lW))]


def _presetOf(pEffectName):
    """Preset name of an effect named AA_Flare_<tag>_<n>_<type> (the tag for single flares)."""
    lTag = pEffectName[len("AA_Flare_"):].rsplit("_", 2)[0]
    return next((n for n in Flares.PRESETS if "".join(c for c in n if c.isalnum()) == lTag), lTag)


def previewPath(pPreset):
    return os.path.join(PREVIEW_DIR, "".join(c for c in pPreset if c.isalnum()) + ".jpg")


class LensCandy(QtWidgets.QWidget):

    def __init__(self, pParent=None):
        super(LensCandy, self).__init__(pParent)
        self.setWindowTitle("AA_LensCandy")
        self.setWindowFlags(QtCore.Qt.Window)
        self.resize(760, 640)

        lTabs = QtWidgets.QTabWidget()
        self.status = QtWidgets.QLabel("")
        self.status.setWordWrap(True)
        lLayout = QtWidgets.QVBoxLayout(self)
        lLayout.addWidget(lTabs)
        lLayout.addWidget(self.status)

        # lens dirt
        self.dirtPicker = Picker(QtCore.QSize(160, 90))
        for lPath in _images(os.path.dirname(LensDirt.DIRT_TEXTURE)):
            self.dirtPicker.add(os.path.basename(lPath), _thumb(lPath, QtCore.QSize(160, 90)), lPath)
        self.dirtPicker.select(LensDirt.DIRT_TEXTURE)
        self.dirtPicker.itemClicked.connect(self._pickDirt)
        self.dirtButton = QtWidgets.QPushButton()
        self.dirtButton.clicked.connect(self._addDirt)
        self.dirtRemoveButton = QtWidgets.QPushButton("Remove Lens Dirt")
        self.dirtRemoveButton.clicked.connect(self._removeDirt)
        lTabs.addTab(self._tab(self.dirtPicker, self.dirtButton, self.dirtRemoveButton), "Lens Dirt")

        # bokeh DOF
        self.dofPicker = Picker(QtCore.QSize(80, 80))
        for lPath in _images(LensDOF.SHAPE_DIR):
            self.dofPicker.add(os.path.splitext(os.path.basename(lPath))[0].replace("bokeh_", ""),
                               _thumb(lPath, QtCore.QSize(80, 80)), lPath)
        self.dofPicker.select(LensDOF.DEFAULT_SHAPE)
        self.dofPicker.itemClicked.connect(self._pickShape)
        self.dofButton = QtWidgets.QPushButton()
        self.dofButton.clicked.connect(self._addDOF)
        self.lookBox = QtWidgets.QComboBox()
        self.lookBox.addItems(list(LensDOF.LOOKS))
        self.lookBox.setToolTip("Lens look: bokeh shape, squeeze, cat's eye, outline and side gradient")
        self.lookBox.activated.connect(self._pickLook)
        self.dofRemoveButton = QtWidgets.QPushButton("Remove Bokeh DOF")
        self.dofRemoveButton.setToolTip("Delete the bokeh DOF; the post-process's built-in Depth Of Field is switched back on")
        self.dofRemoveButton.clicked.connect(self._removeDOF)
        lTabs.addTab(self._tab(self.dofPicker, self.lookBox, self.dofButton, self.dofRemoveButton), "Bokeh DOF")

        # glow: nothing to pick, the selection says what glows
        self.glowInfo = QtWidgets.QLabel()
        self.glowInfo.setWordWrap(True)
        self.glowInfo.setAlignment(QtCore.Qt.AlignTop | QtCore.Qt.AlignLeft)
        self.glowButton = QtWidgets.QPushButton("Add Glow")
        self.glowButton.setToolTip("Selected meshes glow with their own colour, scaled by their materials' Emissive Factor;\n"
                                   "nothing selected: the frame's highlights glow")
        self.glowButton.clicked.connect(self._addGlow)
        self.glowMeshButton = QtWidgets.QPushButton("Glow Selected Meshes")
        self.glowMeshButton.setToolTip("Make exactly the selected meshes glow (nothing selected: the highlights)")
        self.glowMeshButton.clicked.connect(self._glowSelected)
        self.glowRemoveButton = QtWidgets.QPushButton("Remove Glow")
        self.glowRemoveButton.clicked.connect(self._removeGlow)
        lGlowPage = self._tab(self.glowInfo, self.glowButton, self.glowMeshButton, self.glowRemoveButton)
        # AA_Glow "intensity" (100 = full strength), on top of the meshes' emissive
        self.glowSpin = QtWidgets.QSpinBox()
        self.glowSpin.setRange(0, 1000)
        self.glowSpin.setSuffix(" %")
        self.glowSlider = QtWidgets.QSlider(QtCore.Qt.Horizontal)
        self.glowSlider.setRange(0, 300)
        self.glowSlider.valueChanged.connect(self.glowSpin.setValue)
        self.glowSpin.valueChanged.connect(lambda v: (self.glowSlider.blockSignals(True), self.glowSlider.setValue(v),
                                                      self.glowSlider.blockSignals(False), self._setGlowLevel(v)))
        lLevel = QtWidgets.QHBoxLayout()
        lLevel.addWidget(QtWidgets.QLabel("Intensity"))
        lLevel.addWidget(self.glowSlider, 1)
        lLevel.addWidget(self.glowSpin)
        lGlowPage.layout().addLayout(lLevel)
        lTabs.addTab(lGlowPage, "Glow")

        # flare presets
        self.flarePicker = Picker(QtCore.QSize(192, 80))
        for lName in Flares.PRESETS:
            lFrames = splitStrip(QtGui.QPixmap(previewPath(lName)))
            lIcon = lFrames[min(PREVIEW_THUMB, len(lFrames) - 1)].scaled(192, 80) if lFrames else QtGui.QPixmap()
            self.flarePicker.add(lName, lIcon, lName)
        self.flarePicker.currentItemChanged.connect(lambda *_: self.scrub.load(previewPath(self.flarePicker.current())))
        self.scrub = Scrub()
        self.lightList = QtWidgets.QListWidget()
        self.lightList.setToolTip("Tick the lights to add, replace or remove flares on")
        self.lightList.setMaximumHeight(90)
        self.flareButton = QtWidgets.QPushButton("Add Flare Preset")
        self.flareButton.clicked.connect(self._addFlare)
        self.replaceButton = QtWidgets.QPushButton("Replace")
        self.replaceButton.setToolTip("Remove the flares on the ticked lights, then add the picked preset")
        self.replaceButton.clicked.connect(lambda: self._addFlare(True))
        self.removeButton = QtWidgets.QPushButton("Remove")
        self.removeButton.setToolTip("Remove the flares on the ticked lights")
        self.removeButton.clicked.connect(self._removeFlares)
        self.removeAllButton = QtWidgets.QPushButton("Remove All Flares")
        self.removeAllButton.setToolTip("Remove every flare in the scene, ticked or not")
        self.removeAllButton.clicked.connect(self._removeAllFlares)
        self.dirtLightsButton = QtWidgets.QPushButton("Dirt Follows Ticked")
        self.dirtLightsButton.setToolTip("Light the lens dirt with exactly the ticked lights (none ticked: only its base level and glow)")
        self.dirtLightsButton.clicked.connect(self._dirtFollowsTicked)
        lButtons = QtWidgets.QVBoxLayout()
        for lButton in (self.flareButton, self.replaceButton, self.removeButton, self.removeAllButton, self.dirtLightsButton):
            lButtons.addWidget(lButton)
        lButtons.addStretch()
        lRow = QtWidgets.QHBoxLayout()
        lLabel = QtWidgets.QLabel("Lights")
        lRow.addWidget(lLabel, 0, QtCore.Qt.AlignTop)
        lRow.addWidget(self.lightList, 1)
        lRow.addLayout(lButtons)
        lSplit = QtWidgets.QSplitter(QtCore.Qt.Vertical)
        lSplit.addWidget(self.flarePicker)
        lSplit.addWidget(self.scrub)
        lSplit.setSizes([380, 220])
        lPage = QtWidgets.QWidget()
        lBox = QtWidgets.QVBoxLayout(lPage)
        lBox.addWidget(lSplit, 1)
        lBox.addLayout(lRow)
        # master level: every layer of the ticked lights' flares gets the same Intensity (presets are designed at 100)
        self.levelSpin = QtWidgets.QSpinBox()
        self.levelSpin.setRange(0, 400)
        self.levelSpin.setSuffix(" %")
        self.levelSlider = QtWidgets.QSlider(QtCore.Qt.Horizontal)
        self.levelSlider.setRange(0, 200)
        self.levelSlider.valueChanged.connect(self.levelSpin.setValue)
        self.levelSpin.valueChanged.connect(lambda v: (self.levelSlider.blockSignals(True), self.levelSlider.setValue(v),
                                                       self.levelSlider.blockSignals(False), self._setLevel(v)))
        lLevel = QtWidgets.QHBoxLayout()
        lLevel.addWidget(QtWidgets.QLabel("Intensity"))
        lLevel.addWidget(self.levelSlider, 1)
        lLevel.addWidget(self.levelSpin)
        lBox.addLayout(lLevel)
        self.lightList.itemChanged.connect(lambda *_: self._showLevel())
        lTabs.addTab(lPage, "Flares")

        self.refresh()

    def _tab(self, pPicker, *pButtons):
        lPage = QtWidgets.QWidget()
        lBox = QtWidgets.QVBoxLayout(lPage)
        lBox.addWidget(pPicker, 1)
        lRow = QtWidgets.QHBoxLayout()
        for lButton in pButtons:
            lRow.addWidget(lButton, 1)
        lBox.addLayout(lRow)
        return lPage

    # scene state, re-read whenever the window is activated (the scene may have changed)

    def event(self, pEvent):
        if pEvent.type() == QtCore.QEvent.WindowActivate:
            self.refresh()
        return super(LensCandy, self).event(pEvent)

    def refresh(self):
        lDirt = _sceneEffect(LensDirt._isLensDirt)
        self.dirtButton.setEnabled(lDirt is None)
        self.dirtRemoveButton.setEnabled(lDirt is not None)
        self.dirtButton.setText("Add Lens Dirt" if lDirt is None else "Lens dirt in the scene: click a map to change it")
        self.dirtLightsButton.setEnabled(lDirt is not None)
        lDOF = _sceneEffect(LensDOF._isBokehDOF)
        self.dofButton.setEnabled(lDOF is None)
        self.dofRemoveButton.setEnabled(lDOF is not None)
        self.removeAllButton.setEnabled(any(e.Name.startswith("AA_Flare_") for e in pyfbsdk.FBSystem().Scene.UserObjects))
        self.dofButton.setText("Add Bokeh DOF" if lDOF is None else "Bokeh DOF in the scene: click a shape to change it")
        lGlow = Glow.findGlow()
        self.glowButton.setEnabled(lGlow is None)
        self.glowMeshButton.setEnabled(lGlow is not None)
        self.glowRemoveButton.setEnabled(lGlow is not None)
        lMeshes = [m.Name for m in Glow.glowMeshes()]
        self.glowInfo.setText(("No glow in the scene. Select the meshes to glow (none: the frame's highlights), then Add Glow."
                               if lGlow is None else "Glowing: " + (", ".join(lMeshes) if lMeshes else "the frame's highlights")))
        lLevel = lGlow.PropertyList.Find("intensity") if lGlow is not None else None
        for lWidget in (self.glowSpin, self.glowSlider):
            lWidget.setEnabled(lLevel is not None)
            lWidget.blockSignals(True)
            lWidget.setValue(int(round(lLevel.Data)) if lLevel is not None else 100)
            lWidget.blockSignals(False)

        # ticks are kept by light name; the first time, the selected lights (else the first one)
        lTicked = {lItem.data(QtCore.Qt.UserRole) for lItem in self._lightItems() if lItem.checkState() == QtCore.Qt.Checked}
        if not self.lightList.count():
            lPicked = Flares._pickLight()
            lTicked = {l.Name for l in pyfbsdk.FBSystem().Scene.Lights if l.Selected} or ({lPicked.Name} if lPicked else set())
        lPresets = {}
        for lEffect in pyfbsdk.FBSystem().Scene.UserObjects:
            for lLight in (Flares.lightsOf(lEffect) if lEffect.Name.startswith("AA_Flare_") else ()):
                lPresets.setdefault(lLight.Name, set()).add(_presetOf(lEffect.Name))
        for lLight in (_dirtLights(lDirt) if lDirt is not None else ()):
            lPresets.setdefault(lLight.Name, set()).add("lens dirt")
        self.lightList.clear()
        for lLight in pyfbsdk.FBSystem().Scene.Lights:
            lFlares = ", ".join(sorted(lPresets.get(lLight.Name, ())))
            lItem = QtWidgets.QListWidgetItem(lLight.Name + ("    (%s)" % lFlares if lFlares else ""))
            lItem.setData(QtCore.Qt.UserRole, lLight.Name)
            lItem.setCheckState(QtCore.Qt.Checked if lLight.Name in lTicked else QtCore.Qt.Unchecked)
            self.lightList.addItem(lItem)
        self._showLevel()

    def _tickedFlares(self):
        lNames = {lItem.data(QtCore.Qt.UserRole) for lItem in self._lightItems() if lItem.checkState() == QtCore.Qt.Checked}
        # an effect still loading its shader has no "intensity" yet
        return [e for e in pyfbsdk.FBSystem().Scene.UserObjects if e.Name.startswith("AA_Flare_")
                and e.PropertyList.Find("intensity") is not None and any(l.Name in lNames for l in Flares.lightsOf(e))]

    def _showLevel(self):
        lFlares = self._tickedFlares()
        self.levelSpin.blockSignals(True)
        self.levelSpin.setValue(int(round(lFlares[0].PropertyList.Find("intensity").Data)) if lFlares else 100)
        self.levelSpin.blockSignals(False)
        self.levelSlider.blockSignals(True)
        self.levelSlider.setValue(self.levelSpin.value())
        self.levelSlider.blockSignals(False)

    def _setLevel(self, pValue):
        lFlares = self._tickedFlares()
        for lEffect in lFlares:
            lEffect.PropertyList.Find("intensity").Data = float(pValue)
        self.status.setText("Intensity %d %% on %d flare layers" % (pValue, len(lFlares)))

    def _lightItems(self):
        return [self.lightList.item(i) for i in range(self.lightList.count())]

    def _run(self, pCall, *pArgs):
        try:
            return pCall(*pArgs)
        except RuntimeError as e:
            self.status.setText(str(e))

    # lens dirt

    def _addDirt(self):
        lMap = self.dirtPicker.current()

        def _done(pGlow, pDirt):
            if lMap:
                _swapTexture(pDirt, "dirtSampler", lMap, "AA_LensDirt_")
            self.status.setText("Lens dirt ready" + (": " + os.path.basename(lMap) if lMap else ""))
            self.refresh()

        if self._run(LensDirt.createLensDirt, None, _done):
            self.status.setText("Adding lens dirt...")

    def _removeDirt(self):
        lGone = LensDirt.removeLensDirt()
        self.status.setText("Removed " + ", ".join(lGone) if lGone else "No lens dirt in the scene")
        self.refresh()

    def _dirtFollowsTicked(self):
        lDirt = _sceneEffect(LensDirt._isLensDirt)
        lProp = lDirt.PropertyList.Find(LensDirt.LIGHT_SLOT) if lDirt is not None else None
        if lProp is None:
            self.status.setText("No lens dirt in the scene (or it is still loading)")
            return
        lNames = {lItem.data(QtCore.Qt.UserRole) for lItem in self._lightItems() if lItem.checkState() == QtCore.Qt.Checked}
        lLights = [l for l in pyfbsdk.FBSystem().Scene.Lights if l.Name in lNames]
        lProp.DisconnectAllSrc()
        for lLight in lLights:
            lProp.ConnectSrc(lLight)
        self.status.setText("Lens dirt lit by " + (", ".join(l.Name for l in lLights) or "no light: base level and glow only"))
        self.refresh()

    def _pickDirt(self, pItem):
        lDirt = _sceneEffect(LensDirt._isLensDirt)
        if lDirt is not None and lDirt.PropertyList.Find("dirtSampler") is not None:
            _swapTexture(lDirt, "dirtSampler", self.dirtPicker.current(), "AA_LensDirt_")
            self.status.setText("Lens dirt map: " + pItem.text())

    # bokeh DOF

    def _addDOF(self):
        lShape = self.dofPicker.current()

        def _done(pGather, pComp):
            LensDirt._setValues(pGather, LensDOF.lookValues(self.lookBox.currentText()))
            if lShape:
                _swapTexture(pGather, "shapeSampler", lShape, "AA_BokehDOF_")
            self.status.setText("Bokeh DOF ready")
            self.refresh()

        if self._run(LensDOF.createLensDOF, None, _done):
            self.status.setText("Adding bokeh DOF...")

    def _removeDOF(self):
        lGone = LensDOF.removeLensDOF()
        self.status.setText("Removed " + ", ".join(lGone) + " (built-in Depth Of Field back on)" if lGone
                            else "No bokeh DOF in the scene")
        self.refresh()

    def _pickLook(self):
        lName = self.lookBox.currentText()
        self.dofPicker.select(LensDOF.LOOKS[lName][0])
        lDOF = _sceneEffect(LensDOF._isBokehDOF)
        if lDOF is None or lDOF.PropertyList.Find("shapeSampler") is None:
            return

        def _apply(pGather, pComp=None):
            LensDirt._setValues(pGather, LensDOF.lookValues(lName))
            _swapTexture(pGather, "shapeSampler", self.dofPicker.current(), "AA_BokehDOF_")
            self.status.setText("Bokeh look: " + lName)

        if lDOF.PropertyList.Find("rim") is not None:
            _apply(lDOF)
        elif self._run(LensDOF.createLensDOF, LensDirt._findPostProcess(), _apply, lDOF):
            # saved before the look settings existed: a loaded effect never gains new uniforms
            self.status.setText("Upgrading the bokeh DOF...")

    def _pickShape(self, pItem):
        lDOF = _sceneEffect(LensDOF._isBokehDOF)
        if lDOF is not None and lDOF.PropertyList.Find("shapeSampler") is not None:
            _swapTexture(lDOF, "shapeSampler", self.dofPicker.current(), "AA_BokehDOF_")
            self.status.setText("Bokeh shape: " + pItem.text())

    # glow

    def _addGlow(self):
        def _done(pSource, pGlow):
            self.status.setText("Glow ready")
            self.refresh()

        if self._run(Glow.createGlow, None, None, _done):
            self.status.setText("Adding glow...")

    def _glowSelected(self):
        lMeshes = Glow.selectedMeshes()
        lNames = self._run(Glow.setMeshes, lMeshes)
        if lNames is not None:
            self.status.setText("Glowing: " + (", ".join(lNames) or "the frame's highlights"))
        self.refresh()

    def _setGlowLevel(self, pValue):
        lGlow = Glow.findGlow()
        lLevel = lGlow.PropertyList.Find("intensity") if lGlow is not None else None
        if lLevel is not None:
            lLevel.Data = float(pValue)
            self.status.setText("Glow intensity %d %%" % pValue)

    def _removeGlow(self):
        lGone = Glow.removeGlow()
        self.status.setText("Removed " + ", ".join(lGone) if lGone else "No glow in the scene")
        self.refresh()

    # flares

    def _lights(self):
        lNames = {lItem.data(QtCore.Qt.UserRole) for lItem in self._lightItems() if lItem.checkState() == QtCore.Qt.Checked}
        lLights = [l for l in pyfbsdk.FBSystem().Scene.Lights if l.Name in lNames]
        if not lLights:
            self.status.setText("Tick at least one light: a flare follows a light")
        return lLights

    def _removeFlares(self):
        lLights = self._lights()
        if lLights:
            lGone = len(set(sum((Flares.removeFlares(l) for l in lLights), [])))
            self.status.setText("Removed %s from %d flare layers" % (", ".join(l.Name for l in lLights), lGone))
            self.refresh()

    def _removeAllFlares(self):
        lGone = len(set(sum((Flares.removeFlares(l) for l in pyfbsdk.FBSystem().Scene.Lights), [])))
        self.status.setText("Removed all flares (%d layers)" % lGone if lGone else "No flares in the scene")
        self.refresh()

    def _addFlare(self, pReplace=False):
        lName = self.flarePicker.current()
        if not lName:
            self.status.setText("Pick a flare preset first")
            return
        lLights = self._lights()
        if not lLights:
            return
        lGone = len(set(sum((Flares.removeFlares(l) for l in lLights), []))) if pReplace else 0
        # one set of layers for every ticked light (and any light already using this preset)
        if self._run(Flares.createPreset, lName, None, lLights):
            self.status.setText("%s %s on %s (its layers load over the next redraws)"
                                % (lName, "replaced %d layers" % lGone if pReplace else "added",
                                   ", ".join(l.Name for l in lLights)))
        QtCore.QTimer.singleShot(3000, self.refresh)   # lights get their preset names once the layers are connected


def _mainWindow():
    for lWidget in QtWidgets.QApplication.topLevelWidgets():
        if lWidget.inherits("QMainWindow") and lWidget.parent() is None:
            return lWidget
    return None


_TOOL = None


def show():
    global _TOOL
    if _TOOL is None:
        _TOOL = LensCandy(_mainWindow())
    _TOOL.show()
    _TOOL.raise_()
    return _TOOL
