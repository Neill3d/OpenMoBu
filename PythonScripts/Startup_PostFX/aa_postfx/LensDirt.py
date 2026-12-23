# -*- coding: utf-8 -*-

# Copyright (c) 2026 Les Androïds Associés
# SPDX-License-Identifier: BSD-3-Clause (see LICENSE)
#
# "Dirt on lens" for Sergei Solokhin's Post Processing plugin (User Effects with object slots:
# the 2026-10-18 build or later).
#
#   AA_LensGlow  (1/4 res)  bright pass + wide blur of the frame          GLSL/aa_lens_glow.glslf
#   AA_LensDirt             frame + dirt texture * (base + glow + light)  GLSL/aa_lens_dirt.glslf
#
# Light: AA_LensDirt has a "dirtLight" object slot, created by the plugin from the shader's
# dirtLight_object_* uniforms (the first scene light by default). The plugin feeds the light's
# screen position, colour and intensity to the shader every frame, like the lens flare's light.
#
# Scenes saved by the first version (relation constraints + hidden properties) are converted by
# upgradeScene(), run on every file open once watchLights() was called (e.g. from a startup script).
#
#   from aa_postfx import LensDirt
#   LensDirt.createLensDirt()                 # on the post-process of the current camera

import os

import pyfbsdk

# Absolute paths are saved in the scene: install the package at the same path on every machine.
SHADER_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "GLSL")
GLOW_SHADER = os.path.join(SHADER_DIR, "aa_lens_glow.glslf")
DIRT_SHADER = os.path.join(SHADER_DIR, "aa_lens_dirt.glslf")
DIRT_TEXTURE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures", "dirt", "dirt_bokeh.png")

GLOW_DEFAULTS = {"threshold": 0.6, "spread": 25.0}
DIRT_DEFAULTS = {"intensity": 100.0,
                 "tint": (1.0, 1.0, 1.0),
                 "dirtBlack": 0.0,
                 "baseLevel": 0.0,
                 "glowAmount": 15.0,
                 "lightRadius": 0.35,
                 "streakAmount": 0.5,
                 "variation": 0.5,
                 "seed": 0.0}

LIGHT_SLOT = "dirtLight"   # object slot made by the plugin from dirtLight_object_* in the shader
RESOLUTION_QUARTER = 2
WAIT_MS = 100
WAIT_TRIES = 300     # 30 s: the first redraws after a file open can be slow

_pending = []   # keeps the QTimer callbacks alive


def _findPostProcess():
    """Active post-process object drawn on the current pane camera (its own camera list, or a
    global one), else None. Effects on a post-process the viewer does not draw never load."""
    lRenderer = pyfbsdk.FBSystem().Renderer
    lCamera = lRenderer.GetCameraInPane(lRenderer.GetSelectedPaneIndex())
    lGlobal = None
    for lPP in pyfbsdk.FBSystem().Scene.UserObjects:
        if lPP.ClassName() != "PostPersistentData" or not lPP.PropertyList.Find("Active").Data:
            continue
        lCams = lPP.PropertyList.Find("Camera")
        # no camera in its list: it applies to every (non-producer) camera, like Use Camera Object off
        if not lPP.PropertyList.Find("Use Camera Object").Data or len(lCams) == 0:
            lGlobal = lGlobal or lPP
            continue
        if lCamera is not None and any(lCams[i] == lCamera for i in range(len(lCams))):
            return lPP
    return lGlobal


def reloadEffect(pEffect):
    """Press the effect's own "Reload Shader" button (only needed by plugins before 2026-10-14,
    which left a new effect unloaded until then; harmless after)."""
    pEffect.PropertyList.Find("Reload Shader").SetString("1")


def _makeEffect(pName, pShader):
    lEffect = pyfbsdk.FBCreateObject("Browsing/Templates/Shading Elements", "User Effect Shader", pName)
    if lEffect is None:
        raise RuntimeError("This Post Processing plugin has no User Effects (the 2027 build is still the old one).")
    lEffect.PropertyList.Find("Shader File").Data = pShader
    lEffect.PropertyList.Find("Active").Data = True
    return lEffect


def _setValues(pObject, pValues):
    for lName, lValue in pValues.items():
        lProp = pObject.PropertyList.Find(lName)
        if lProp is None:
            continue    # shader older than the setting
        lProp.Data = pyfbsdk.FBColor(*lValue) if isinstance(lValue, tuple) else lValue


def _isLensDirt(pObject):
    # by shader file: the slot only exists once the shader has loaded
    return (pObject is not None and pObject.ClassName() == "EffectShaderUserObject"
            and os.path.basename(pObject.PropertyList.Find("Shader File").Data or "").lower() == "aa_lens_dirt.glslf")


def copySettings(pSrc, pDst, pNames):
    """Copy property values AND animation curves from one effect to another."""
    def _copyCurves(pFrom, pTo):
        # empty source: KeyReplaceBy leaves a MinusInfinity key (crashes kfcurve)
        if pFrom.FCurve is not None and pTo.FCurve is not None and len(pFrom.FCurve.Keys):
            pTo.FCurve.KeyReplaceBy(pFrom.FCurve)
        for lFrom, lTo in zip(pFrom.Nodes, pTo.Nodes):
            _copyCurves(lFrom, lTo)

    for lName in pNames:
        lSrc = pSrc.PropertyList.Find(lName)
        lDst = pDst.PropertyList.Find(lName)
        if lSrc is None or lDst is None:
            continue
        lDst.Data = lSrc.Data
        if lSrc.IsAnimatable() and lSrc.IsAnimated():
            lDst.SetAnimated(True)
            _copyCurves(lSrc.GetAnimationNode(), lDst.GetAnimationNode())


def first(pObject, pPropName):
    """First object connected to an object-list property, or None."""
    lProp = pObject.PropertyList.Find(pPropName)
    return lProp[0] if lProp is not None and len(lProp) else None


def postProcessOf(pEffect):
    """The post-process whose User Effects list holds pEffect."""
    for lPP in pyfbsdk.FBSystem().Scene.UserObjects:
        if lPP.ClassName() == "PostPersistentData":
            lList = lPP.PropertyList.Find("User Effects")
            if any(lList[i] == pEffect for i in range(len(lList))):
                return lPP
    return None


def deleteConstraint(pName):
    for lCon in list(pyfbsdk.FBSystem().Scene.Constraints):
        if lCon.Name == pName:
            lCon.FBDelete()


def upgradeScene():
    """Replace effects saved by the first version (relation constraints + hidden properties, before
    the plugin had object slots and camera uniforms) by new ones with the same settings, animation,
    light, dirt map and bokeh shape. An effect loaded from a scene never gains properties for the
    new uniforms of its shader, so converting in place is not possible. Needs the 2026-10-18 plugin
    or later (recognised by "Remove Unused Properties"); does nothing otherwise."""
    from aa_postfx import LensDOF

    lStarted = []
    for lUO in list(pyfbsdk.FBSystem().Scene.UserObjects):
        if lUO.ClassName() != "EffectShaderUserObject" or lUO.PropertyList.Find("Remove Unused Properties") is None:
            continue
        if _isLensDirt(lUO) and lUO.PropertyList.Find("Dirt Light") is not None:
            lPP = postProcessOf(lUO)
            if lPP is not None:
                createLensDirt(lPP, pReplace=lUO)
                lStarted.append(lUO.Name)
        elif LensDOF._isBokehDOF(lUO) and lUO.PropertyList.Find("cam0Pos") is not None:
            lComp = LensDOF.compositeOf(lUO)
            lPP = postProcessOf(lComp) if lComp is not None else None
            if lPP is not None:
                LensDOF.createLensDOF(lPP, pReplace=lUO)
                lStarted.append(lUO.Name)
    return lStarted


_watching = False


def _onFileOpenCompleted(pControl, pEvent):
    upgradeScene()
    try:
        from aa_postfx import Glow, LensDOF
        Glow.upgradeScene()
        LensDOF.enableTemporalInScene()
    except Exception:
        import traceback
        traceback.print_exc()


def watchLights():
    """Replace first-version effects whenever a scene is opened. Called once at MoBu startup
    (e.g. from a startup script); the name is kept from the first version, which watched light slots."""
    global _watching
    if not _watching:
        pyfbsdk.FBApplication().OnFileOpenCompleted.Add(_onFileOpenCompleted)
        _watching = True


def removeLensDirt():
    """Delete the lens dirt and its glow pass. The dirt is first taken off its post-process list; the
    dirt maps stay in the scene (deleting a texture a live effect samples has crashed MoBu).
    Returns the names removed."""
    lEffects = [lUO for lUO in pyfbsdk.FBSystem().Scene.UserObjects if _isLensDirt(lUO)]
    for lDirt in lEffects:
        lPP = postProcessOf(lDirt)
        if lPP is not None:
            lPP.PropertyList.Find("User Effects").DisconnectSrc(lDirt)
    # glows by shader file, so one whose dirt never finished loading goes too; after the dirt that samples it
    lEffects += [lUO for lUO in pyfbsdk.FBSystem().Scene.UserObjects
                 if lUO.ClassName() == "EffectShaderUserObject"
                 and os.path.basename(lUO.PropertyList.Find("Shader File").Data or "").lower() == "aa_lens_glow.glslf"]
    lGone = []
    for lEffect in lEffects:
        lGone.append(lEffect.Name)
        lEffect.FBDelete()
    return lGone


def createLensDirt(pPostProcess=None, pOnDone=None, pReplace=None):
    """Create AA_LensGlow + AA_LensDirt on a post-process object. Returns (glow, dirt).

    The effects finish setting up a few redraws later; pOnDone(glow, dirt) is called then.
    pReplace: an existing lens dirt to take over (upgradeScene): its settings, animation, glow
    settings, dirt map and light are copied, then it is deleted with its glow and constraint.
    """
    from PySide6.QtCore import QTimer

    if pReplace is None and any(_isLensDirt(lUO) for lUO in pyfbsdk.FBSystem().Scene.UserObjects):
        raise RuntimeError("This scene already has a lens dirt effect")
    lPP = pPostProcess or _findPostProcess()
    if lPP is None:
        lRenderer = pyfbsdk.FBSystem().Renderer
        lCamera = lRenderer.GetCameraInPane(lRenderer.GetSelectedPaneIndex())
        raise RuntimeError("No active Post Processing is applied to the current camera (%s).\n"
                           "Look through a camera that has one, then try again."
                           % (lCamera.Name if lCamera else "none"))

    lGlow = _makeEffect("AA_LensGlow", GLOW_SHADER)
    lGlow.PropertyList.Find("Resolution").Data = RESOLUTION_QUARTER
    lDirt = _makeEffect("AA_LensDirt", DIRT_SHADER)
    lPP.PropertyList.Find("Use User Effects").Data = True
    lPP.PropertyList.Find("User Effects").ConnectSrc(lDirt)
    reloadEffect(lDirt)

    lTexture = pyfbsdk.FBTexture(DIRT_TEXTURE)
    lTexture.Name = "AA_LensDirt_Texture"

    lState = {"tries": 0, "dirt": False}

    lOldGlow = first(pReplace, "glowSampler") if pReplace is not None else None

    def _finish(pOk):
        _pending.remove(lTimer)
        lTimer.stop()
        if not pOk:
            print("LensDirt: effects did not load. Look through a camera using %s, and check the shader files:\n  %s\n  %s"
                  % (lPP.Name, DIRT_SHADER, GLOW_SHADER))
            if pReplace is not None:
                # leave the scene as it was; the next file open tries again
                for lObj in (lDirt, lGlow, lTexture):
                    lObj.FBDelete()
            return
        if pReplace is not None:
            lName = pReplace.Name
            deleteConstraint(lName + "_Light")
            for lOld in (pReplace, lOldGlow):
                if lOld is not None:
                    lOld.FBDelete()
            lDirt.Name = lName
            lGlow.Name = "AA_LensGlow"
            print("LensDirt: upgraded %s" % lName)
        if pOnDone:
            pOnDone(lGlow, lDirt)

    def _step():
        # the glow is only loaded once the dirt effect samples it, hence two stages
        if not lState["dirt"] and lDirt.PropertyList.Find(LIGHT_SLOT) is not None:
            lDirt.PropertyList.Find("glowSampler").ConnectSrc(lGlow)
            _setValues(lDirt, DIRT_DEFAULTS)
            lMap, lLight = lTexture, None
            if len(pyfbsdk.FBSystem().Scene.Lights):
                lLight = pyfbsdk.FBSystem().Scene.Lights[0]
            if pReplace is not None:
                copySettings(pReplace, lDirt, DIRT_DEFAULTS)
                lMap = first(pReplace, "dirtSampler") or lTexture
                lLight = first(pReplace, "Dirt Light")
            lDirt.PropertyList.Find("dirtSampler").ConnectSrc(lMap)
            if lLight is not None:
                lDirt.PropertyList.Find(LIGHT_SLOT).ConnectSrc(lLight)
            reloadEffect(lGlow)
            lState["dirt"] = True
        if lState["dirt"] and lGlow.PropertyList.Find("threshold") is not None:
            _setValues(lGlow, GLOW_DEFAULTS)
            if lOldGlow is not None:
                copySettings(lOldGlow, lGlow, GLOW_DEFAULTS)
            if pReplace is not None and lTexture != first(lDirt, "dirtSampler"):
                lTexture.FBDelete()    # the old dirt map was kept
            print("LensDirt: ready on %s" % lPP.Name)
            _finish(True)
            return
        lState["tries"] += 1
        if lState["tries"] > WAIT_TRIES:
            _finish(False)
            return
        pyfbsdk.FBApplication().UpdateAllWidgets()   # a redraw is what loads the shaders

    def _safeStep():
        try:
            lDirt.Name
        except Exception:   # removed by removeLensDirt() while loading: stop quietly
            _pending.remove(lTimer)
            lTimer.stop()
            return
        # an error must not repeat every tick: stop, and for an upgrade remove the new effects
        try:
            _step()
        except Exception:
            import traceback
            traceback.print_exc()
            if lTimer in _pending:
                _finish(False)

    lTimer = QTimer()
    lTimer.timeout.connect(_safeStep)
    _pending.append(lTimer)
    lTimer.start(WAIT_MS)
    pyfbsdk.FBApplication().UpdateAllWidgets()
    return lGlow, lDirt
