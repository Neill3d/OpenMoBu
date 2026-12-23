# -*- coding: utf-8 -*-

# Copyright (c) 2026 Les Androïds Associés
# SPDX-License-Identifier: BSD-3-Clause (see LICENSE)
#
# Bokeh depth of field with a shape image, for Sergei Solokhin's Post Processing plugin
# (User Effects, 2026-10 build). Replaces the built-in DOF on its post-process.
#
#   AA_BokehDOF_Highlights (1/8 res)  brightest pixel per block + its position   GLSL/aa_bokeh_highlights.glslf
#   AA_BokehDOF            (1/2 res)  focus + shaped bokeh gather, all settings  GLSL/aa_bokeh_gather.glslf
#   AA_BokehDOF_Composite  (full res) sharp/blurred blend, in the post chain     GLSL/aa_bokeh_composite.glslf
#
# Focus follows the rendering camera through the plugin's camera uniforms (2026-10-18 build or
# later): its focus distance (specific distance, interest or focus model) and its FocusAngle as
# the half-width of the sharp zone, like the built-in "Legacy Camera Focus Angle".
#
# Temporal smoothing (plugin beta_23 or later): the highlight pass blends each glint with the
# previous frame, so glints that blink in the aliased render stop popping whole bokeh sprites.
# Its "temporal" setting (0 = off) is switched on by enableTemporal(), for new bokeh and, on file
# open, for scenes that never had it (LensDirt._onFileOpenCompleted).
#
#   from aa_postfx import LensDOF
#   LensDOF.createLensDOF()

import os

import pyfbsdk

from aa_postfx.LensDirt import (
    SHADER_DIR, RESOLUTION_QUARTER, WAIT_MS, WAIT_TRIES, _findPostProcess, _makeEffect, _setValues,
    reloadEffect, copySettings, first, deleteConstraint)

GATHER_SHADER = os.path.join(SHADER_DIR, "aa_bokeh_gather.glslf")
COMPOSITE_SHADER = os.path.join(SHADER_DIR, "aa_bokeh_composite.glslf")
HIGHLIGHT_SHADER = os.path.join(SHADER_DIR, "aa_bokeh_highlights.glslf")
SHAPE_DIR = os.path.join(os.path.dirname(SHADER_DIR), "bokeh")
DEFAULT_SHAPE = os.path.join(SHAPE_DIR, "bokeh_hexagon.png")

RESOLUTION_HALF = RESOLUTION_QUARTER - 1

DEFAULTS = {"blurSize": 28.0,
            "aperture": 1.0,
            "focusRangeScale": 1.0,
            "blurForeground": True,
            "anamorphic": 2.0,
            "catEye": 0.3,
            "catEyeSize": 0.0,
            "catEyeRound": 0.0,
            "rim": 0.0,
            "gradient": 0.0,
            "highlightThreshold": 0.9,
            "highlightGain": 0.4,
            "quality": 9}

# lens looks: bokeh shape + the shape settings (blur amount and highlights stay the scene's), and the
# gather resolution: the Cat's Eye Rim look's thin outlines need full res (about 4x the gather cost of half res).
LOOK_KEYS = ("anamorphic", "catEye", "catEyeSize", "catEyeRound", "rim", "gradient")
LOOKS = {"Default": (DEFAULT_SHAPE, {}),
         "Cat's Eye Rim": (os.path.join(SHAPE_DIR, "bokeh_circle.png"),
                                    {"anamorphic": 1.8, "catEye": 2.06, "catEyeSize": 0.27, "catEyeRound": 1.0,
                                     "rim": 1.5, "gradient": 1.2, "Resolution": 0}),
         # light cat's eye only: the cat's-eye clip also shrinks the blur kernel itself, which is what makes
         # the Cat's Eye Rim look lose blur at the frame sides. 2x-squeeze oval, near-full blur everywhere.
         # Unlike the other looks it also sets the blur amount (tuned values).
         "Classic Anamorphic": (os.path.join(SHAPE_DIR, "bokeh_circle.png"),
                                {"anamorphic": 2.0, "catEye": 0.3, "catEyeSize": 0.0, "catEyeRound": 0.0,
                                 "rim": 0.5, "gradient": 0.0, "blurSize": 28.0, "aperture": 1.0})}


def lookValues(pName):
    lValues = {k: DEFAULTS[k] for k in LOOK_KEYS}
    lValues["Resolution"] = RESOLUTION_HALF
    lValues.update(LOOKS[pName][1])
    return lValues


TEMPORAL = 70.0          # highlight pass: 70 keeps 63 % of the previous frame per animation frame
BUFFER_RGBA16F = 1       # "Buffer Format": the blended history loses its low bits in RGBA8

_pending = []   # keeps the QTimer callbacks alive


def enableTemporal(pHighlights):
    """Switch the highlight pass's temporal smoothing on, once its shader has loaded (the setting
    only exists then). Only a pass that never had it (temporal 0 and RGBA8): a user's 0 stays."""
    from PySide6.QtCore import QTimer

    lState = {"tries": 0}

    def _step():
        try:
            lTemporal = pHighlights.PropertyList.Find("temporal")
        except Exception:      # deleted meanwhile
            lTemporal, lState["tries"] = None, WAIT_TRIES
        if lTemporal is not None:
            lFormat = pHighlights.PropertyList.Find("Buffer Format")
            if lTemporal.Data == 0.0 and lFormat is not None and lFormat.Data == 0:
                lTemporal.Data = TEMPORAL
                lFormat.Data = BUFFER_RGBA16F
        lState["tries"] += 1
        if lTemporal is not None or lState["tries"] > WAIT_TRIES:
            _pending.remove(lTimer)
            lTimer.stop()

    lTimer = QTimer()
    lTimer.timeout.connect(_step)
    _pending.append(lTimer)
    lTimer.start(WAIT_MS)


def enableTemporalInScene():
    for lUO in pyfbsdk.FBSystem().Scene.UserObjects:
        if _isBokehDOF(lUO):
            lHighlights = first(lUO, "highlightSampler")
            if lHighlights is not None:
                enableTemporal(lHighlights)


def _isBokehDOF(pObject):
    return (pObject is not None and pObject.ClassName() == "EffectShaderUserObject"
            and os.path.basename(pObject.PropertyList.Find("Shader File").Data or "").lower()
            == os.path.basename(GATHER_SHADER))


def compositeOf(pGather):
    """The composite effect that samples pGather."""
    for lUO in pyfbsdk.FBSystem().Scene.UserObjects:
        if lUO.ClassName() == "EffectShaderUserObject" and first(lUO, "gatherSampler") == pGather:
            return lUO
    return None


def _putFirst(pList, pEffect):
    """User effects run in list order: the DOF goes first (lens dirt sits on top of it)."""
    lOthers = [pList[i] for i in range(len(pList)) if pList[i] != pEffect]
    for lOther in lOthers:
        pList.DisconnectSrc(lOther)
    pList.ConnectSrc(pEffect)
    for lOther in lOthers:
        pList.ConnectSrc(lOther)


def removeLensDOF():
    """Delete the bokeh DOF: composite (taken off its post-process list first), gather and highlight
    passes, and a first-version camera constraint. The post-process's built-in Depth Of Field, which
    createLensDOF switched off, is switched back on. Bokeh shape textures stay in the scene (deleting
    a texture a live effect samples has crashed MoBu). Returns the names removed."""
    from aa_postfx.LensDirt import postProcessOf
    lGone = []
    for lGather in [o for o in pyfbsdk.FBSystem().Scene.UserObjects if _isBokehDOF(o)]:
        lComp = compositeOf(lGather)
        lHighlights = first(lGather, "highlightSampler")
        lPP = postProcessOf(lComp) if lComp is not None else None
        if lPP is not None:
            lPP.PropertyList.Find("User Effects").DisconnectSrc(lComp)
            lPP.PropertyList.Find("Depth Of Field").Data = True
        deleteConstraint(lGather.Name + "_Cameras")
        # each after the effect that samples it
        for lEffect in (lComp, lGather, lHighlights):
            if lEffect is not None:
                lGone.append(lEffect.Name)
                lEffect.FBDelete()
    return lGone


def createLensDOF(pPostProcess=None, pOnDone=None, pReplace=None):
    """Create AA_BokehDOF + AA_BokehDOF_Composite on the current camera's post-process and switch
    its built-in DOF off. Returns (gather, composite); pOnDone(gather, composite) when set up.
    pReplace: an existing bokeh DOF to take over (LensDirt.upgradeScene): its settings, animation
    and bokeh shape are copied, then it is deleted with its composite, highlights and constraint."""
    from PySide6.QtCore import QTimer

    if pReplace is None and any(_isBokehDOF(lUO) for lUO in pyfbsdk.FBSystem().Scene.UserObjects):
        raise RuntimeError("This scene already has a bokeh DOF effect")
    lPP = pPostProcess or _findPostProcess()
    if lPP is None:
        raise RuntimeError("No active Post Processing is applied to the current camera.\n"
                           "Look through a camera that has one, then try again.")

    lGather = _makeEffect("AA_BokehDOF", GATHER_SHADER)
    lGather.PropertyList.Find("Resolution").Data = RESOLUTION_HALF
    lComp = _makeEffect("AA_BokehDOF_Composite", COMPOSITE_SHADER)
    lHighlights = _makeEffect("AA_BokehDOF_Highlights", HIGHLIGHT_SHADER)
    lHighlights.PropertyList.Find("Resolution").Data = RESOLUTION_QUARTER
    lPP.PropertyList.Find("Use User Effects").Data = True
    lPP.PropertyList.Find("Depth Of Field").Data = False
    _putFirst(lPP.PropertyList.Find("User Effects"), lComp)
    reloadEffect(lComp)

    lShape = pyfbsdk.FBTexture(DEFAULT_SHAPE)
    lShape.Name = "AA_BokehDOF_Shape"

    lState = {"tries": 0, "comp": False}

    lOldComp = compositeOf(pReplace) if pReplace is not None else None
    lOldHighlights = first(pReplace, "highlightSampler") if pReplace is not None else None

    def _finish(pOk):
        _pending.remove(lTimer)
        lTimer.stop()
        if not pOk:
            print("LensDOF: effects did not load. Look through a camera using %s, and check the shader files:\n  %s\n  %s"
                  % (lPP.Name, GATHER_SHADER, COMPOSITE_SHADER))
            if pReplace is not None:
                # leave the scene as it was; the next file open tries again
                for lObj in (lGather, lComp, lHighlights, lShape):
                    lObj.FBDelete()
            return
        if pReplace is not None:
            lName = pReplace.Name
            deleteConstraint(lName + "_Cameras")
            for lOld in (pReplace, lOldComp, lOldHighlights):
                if lOld is not None:
                    lOld.FBDelete()
            lGather.Name = lName
            lComp.Name = "AA_BokehDOF_Composite"
            lHighlights.Name = "AA_BokehDOF_Highlights"
            print("LensDOF: upgraded %s" % lName)
        if pOnDone:
            pOnDone(lGather, lComp)

    def _step():
        # the gather pass is only loaded once the composite samples it, hence two stages
        if not lState["comp"] and lComp.PropertyList.Find("gatherSampler") is not None:
            lComp.PropertyList.Find("gatherSampler").ConnectSrc(lGather)
            reloadEffect(lGather)
            lState["comp"] = True
        if lState["comp"] and lGather.PropertyList.Find("shapeSampler") is not None:
            lShapeUsed = (first(pReplace, "shapeSampler") if pReplace is not None else None) or lShape
            lGather.PropertyList.Find("shapeSampler").ConnectSrc(lShapeUsed)
            lGather.PropertyList.Find("highlightSampler").ConnectSrc(lHighlights)
            reloadEffect(lHighlights)
            enableTemporal(lHighlights)
            _setValues(lGather, DEFAULTS)
            if pReplace is not None:
                # Resolution too: the Cat's Eye Rim look runs the gather at full res
                copySettings(pReplace, lGather, list(DEFAULTS) + ["debugView", "Resolution"])
                if lShapeUsed != lShape:
                    lShape.FBDelete()    # the old bokeh shape was kept
            print("LensDOF: ready on %s" % lPP.Name)
            _finish(True)
            return
        lState["tries"] += 1
        if lState["tries"] > WAIT_TRIES:
            _finish(False)
            return
        pyfbsdk.FBApplication().UpdateAllWidgets()   # a redraw is what loads the shaders

    def _safeStep():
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
    return lGather, lComp
