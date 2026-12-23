# -*- coding: utf-8 -*-

# Copyright (c) 2026 Les Androïds Associés
# SPDX-License-Identifier: BSD-3-Clause (see LICENSE)
#
# Selective glow for Sergei Solokhin's Post Processing plugin (User Effects; beta_23 or later
# for mesh glow: user-effect masking, depth-tested masks, emissive in the mask).
#
#   AA_GlowSource (1/4 res)  what glows, narrow blur          GLSL/aa_glow_source.glslf
#   AA_GlowWide   (1/4 res)  source blurred 3x wider          GLSL/aa_glow_blur.glslf
#   AA_GlowWider  (1/4 res)  wide blurred 3x wider again      GLSL/aa_glow_blur.glslf
#   AA_Glow                  frame + core/tail mix * emissive  GLSL/aa_glow.glslf
# The wide passes give the long soft tail of a real glow; one blur alone keeps the shape of what
# glows (a cube glowed as a soft square). "softness" on AA_Glow mixes core and tail.
#
# No mesh: the frame's highlights glow. With meshes: only they glow, with their own colour, each
# by its own material's Emissive Factor (animated emissive is followed). They get the plugin's
# masking shader ("AA_GlowMask", mask D); AA_GlowSource has Use Masking on, channel D, and reads
# the mask: .r = coverage, .g = Emissive Factor / 4 per model. The post-process gets Use Masking
# and Mask D Depth Test, so a mesh hidden behind something does not glow through it.
# AA_Glow.emissive is only an overall multiplier (1).
#
# Skinned meshes are masked deformed (checked on beta_24 with a bending skinned tube, 2026-11-29).
#
# Scenes made by the beta_22 version (Fish Eye masking workaround + relation "AA_Glow_Emissive"
# averaging the emissive) are converted by upgradeScene(), run on every file open.
#
#   from aa_postfx import Glow
#   Glow.createGlow()                     # selected meshes, else highlights

import os

import pyfbsdk

from aa_postfx import LensDirt

SHADER_DIR = LensDirt.SHADER_DIR
SOURCE_SHADER = os.path.join(SHADER_DIR, "aa_glow_source.glslf")
BLUR_SHADER = os.path.join(SHADER_DIR, "aa_glow_blur.glslf")
GLOW_SHADER = os.path.join(SHADER_DIR, "aa_glow.glslf")

SOURCE_DEFAULTS = {"threshold": 0.6, "spread": 6.0}
WIDE_SPREADS = (18.0, 54.0)   # AA_GlowWide, AA_GlowWider
GLOW_DEFAULTS = {"intensity": 100.0, "softness": 75.0, "emissive": 1.0, "tint": (1.0, 1.0, 1.0)}
TAIL_SLOTS = ("glowWideSampler", "glowWiderSampler")

MASK_SHADER = "AA_GlowMask"
MASK_CHANNEL = 3            # D
RELATION = "AA_Glow_Emissive"


def _isEffect(pObject, pShader):
    return (pObject is not None and pObject.ClassName() == "EffectShaderUserObject"
            and os.path.basename(pObject.PropertyList.Find("Shader File").Data or "").lower() == os.path.basename(pShader))


def findGlow():
    return next((o for o in pyfbsdk.FBSystem().Scene.UserObjects if _isEffect(o, GLOW_SHADER)), None)


def _findSource():
    return next((o for o in pyfbsdk.FBSystem().Scene.UserObjects if _isEffect(o, SOURCE_SHADER)), None)


def _maskShader(pCreate=False):
    lShader = next((s for s in pyfbsdk.FBSystem().Scene.Shaders if s.Name == MASK_SHADER), None)
    if lShader is None and pCreate:
        lShader = pyfbsdk.FBShaderManager().CreateShader("FX Post Processing Masking")
        lShader.Name = MASK_SHADER
        for lMask in "ABCD":
            lShader.PropertyList.Find("Mask " + lMask).Data = (lMask == "ABCD"[MASK_CHANNEL])
    return lShader


def _defaultShader():
    lShaders = pyfbsdk.FBSystem().Scene.Shaders
    return next((s for s in lShaders if s.Name == "Default Shader"), lShaders[0])


def selectedMeshes():
    lList = pyfbsdk.FBModelList()
    pyfbsdk.FBGetSelectedModels(lList)
    return [m for m in lList if isinstance(m.Geometry, pyfbsdk.FBMesh)
            and not isinstance(m, (pyfbsdk.FBCamera, pyfbsdk.FBLight))]


def glowMeshes():
    lShader = _maskShader()
    return [lShader.GetDst(i) for i in range(lShader.GetDstCount())
            if isinstance(lShader.GetDst(i), pyfbsdk.FBModel)] if lShader is not None else []


def _setMasking(pPostProcess, pSource, pOn):
    lFind = pPostProcess.PropertyList.Find
    if pOn:
        lFind("Use Masking").Data = True
        lFind("Mask D Depth Test").Data = True
    pSource.PropertyList.Find("Use Masking").Data = pOn
    pSource.PropertyList.Find("Masking Channel").Data = MASK_CHANNEL
    lFish = lFind("Fish Eye Use Masking")
    if lFish.Data and lFind("Fish Eye Masking Channel").Data == MASK_CHANNEL and not lFind("Fish Eye").Data:
        lFish.Data = False      # left by the beta_22 workaround


def _dropOldEmissive(pGlow):
    """The beta_22 version drove AA_Glow.emissive with a relation; now it is a plain multiplier."""
    if any(c.Name == RELATION for c in pyfbsdk.FBSystem().Scene.Constraints):
        LensDirt.deleteConstraint(RELATION)
        lEmissive = pGlow.PropertyList.Find("emissive")
        lEmissive.SetAnimated(False)
        lEmissive.Data = 1.0


def setMeshes(pMeshes):
    """Make exactly pMeshes glow (empty: the frame's highlights). Returns their names."""
    lGlow, lSource = findGlow(), _findSource()
    if lGlow is None or lSource is None or lGlow.PropertyList.Find("emissive") is None:
        raise RuntimeError("No glow in the scene (or it is still loading)")
    lPP = LensDirt.postProcessOf(lGlow)
    if pMeshes and lPP is not None and lPP.PropertyList.Find("Mask D Depth Test") is None:
        raise RuntimeError("Mesh glow needs the Post Processing plugin beta_23 or later")
    lShader = _maskShader(bool(pMeshes))
    for lMesh in glowMeshes():
        if lMesh not in pMeshes:
            lMesh.Shaders.remove(lShader)
    for lMesh in pMeshes:
        # a model with no shader is drawn by the default one; with only the mask it is not drawn at all
        if all(s == lShader for s in lMesh.Shaders):
            lMesh.Shaders.append(_defaultShader())
        if lShader not in lMesh.Shaders:
            lMesh.Shaders.append(lShader)
    if lPP is not None:
        _setMasking(lPP, lSource, bool(pMeshes))
    lSource.PropertyList.Find("meshMode").Data = bool(pMeshes)
    _dropOldEmissive(lGlow)
    return [m.Name for m in pMeshes]


def upgradeScene():
    """Convert a glow made by the beta_22 version (see the header). Called on file open."""
    lGlow = findGlow()
    if lGlow is not None and any(c.Name == RELATION for c in pyfbsdk.FBSystem().Scene.Constraints):
        try:
            setMeshes(glowMeshes())
            print("Glow: upgraded to per-mesh emissive")
        except RuntimeError as e:
            print("Glow: not upgraded: %s" % e)


def _blurs():
    return [o for o in pyfbsdk.FBSystem().Scene.UserObjects if _isEffect(o, BLUR_SHADER)]


def removeGlow():
    """Delete the glow, its passes and mask shader (and the relation of a beta_22-version glow)."""
    lGlow = findGlow()
    lPP = LensDirt.postProcessOf(lGlow) if lGlow is not None else None
    if lPP is not None:
        lPP.PropertyList.Find("User Effects").DisconnectSrc(lGlow)
        lFind = lPP.PropertyList.Find
        if lFind("Fish Eye Use Masking").Data and lFind("Fish Eye Masking Channel").Data == MASK_CHANNEL                 and not lFind("Fish Eye").Data:
            lFind("Fish Eye Use Masking").Data = False      # left by the beta_22 workaround
    LensDirt.deleteConstraint(RELATION)
    lShader = _maskShader()
    if lShader is not None:
        for lMesh in glowMeshes():
            lMesh.Shaders.remove(lShader)
        lShader.FBDelete()
    lGone = []
    for lEffect in [lGlow] + _blurs()[::-1] + [_findSource()]:   # each after the effects that sample it
        if lEffect is not None:
            lGone.append(lEffect.Name)
            lEffect.FBDelete()
    return lGone


def createGlow(pMeshes=None, pPostProcess=None, pOnDone=None):
    """Create AA_GlowSource + AA_Glow on the current camera's post-process. pMeshes: meshes to make
    glow (None: the selected ones; none selected: highlights). Returns (source, glow); the effects
    finish setting up a few redraws later, then pOnDone(source, glow) is called."""
    from PySide6.QtCore import QTimer

    if findGlow() is not None:
        raise RuntimeError("This scene already has a glow")
    lPP = pPostProcess or LensDirt._findPostProcess()
    if lPP is None:
        raise RuntimeError("No active Post Processing is applied to the current camera.\n"
                           "Look through a camera that has one, then try again.")
    lMeshes = selectedMeshes() if pMeshes is None else list(pMeshes)

    lSource = LensDirt._makeEffect("AA_GlowSource", SOURCE_SHADER)
    lSource.PropertyList.Find("Resolution").Data = LensDirt.RESOLUTION_QUARTER
    lTails = []
    for lName in ("AA_GlowWide", "AA_GlowWider"):
        lTails.append(LensDirt._makeEffect(lName, BLUR_SHADER))
        lTails[-1].PropertyList.Find("Resolution").Data = LensDirt.RESOLUTION_QUARTER
    lGlow = LensDirt._makeEffect("AA_Glow", GLOW_SHADER)
    lPP.PropertyList.Find("Use User Effects").Data = True
    lPP.PropertyList.Find("User Effects").ConnectSrc(lGlow)
    LensDirt.reloadEffect(lGlow)

    lState = {"tries": 0, "glow": False}

    def _stop():
        LensDirt._pending.remove(lTimer)
        lTimer.stop()

    def _step():
        # a pass is only loaded once an effect samples it, hence two stages
        if not lState["glow"] and lGlow.PropertyList.Find("glowSampler") is not None:
            lGlow.PropertyList.Find("glowSampler").ConnectSrc(lSource)
            for lSlot, lTail in zip(TAIL_SLOTS, lTails):
                lGlow.PropertyList.Find(lSlot).ConnectSrc(lTail)
            LensDirt._setValues(lGlow, GLOW_DEFAULTS)
            for lEffect in [lSource] + lTails:
                LensDirt.reloadEffect(lEffect)
            lState["glow"] = True
        if (lState["glow"] and lSource.PropertyList.Find("meshMode") is not None
                and all(t.PropertyList.Find("srcSampler") is not None for t in lTails)):
            _stop()
            LensDirt._setValues(lSource, SOURCE_DEFAULTS)
            for lInput, lTail, lSpread in zip([lSource] + lTails, lTails, WIDE_SPREADS):
                lTail.PropertyList.Find("srcSampler").ConnectSrc(lInput)
                lTail.PropertyList.Find("spread").Data = lSpread
            setMeshes(lMeshes)
            print("Glow: ready on %s (%s)" % (lPP.Name, ", ".join(m.Name for m in lMeshes) or "highlights"))
            if pOnDone:
                pOnDone(lSource, lGlow)
            return
        lState["tries"] += 1
        if lState["tries"] > LensDirt.WAIT_TRIES:
            _stop()
            print("Glow: effects did not load. Look through a camera using %s, and check the shader files:\n  %s\n  %s\n  %s"
                  % (lPP.Name, GLOW_SHADER, SOURCE_SHADER, BLUR_SHADER))
            return
        pyfbsdk.FBApplication().UpdateAllWidgets()   # a redraw is what loads the shaders

    def _safeStep():
        try:
            lGlow.Name
        except Exception:   # removed while loading: stop quietly
            _stop()
            return
        try:
            _step()
        except Exception:
            import traceback
            traceback.print_exc()
            if lTimer in LensDirt._pending:
                _stop()

    lTimer = QTimer()
    lTimer.timeout.connect(_safeStep)
    LensDirt._pending.append(lTimer)
    lTimer.start(LensDirt.WAIT_MS)
    pyfbsdk.FBApplication().UpdateAllWidgets()
    return lSource, lGlow
