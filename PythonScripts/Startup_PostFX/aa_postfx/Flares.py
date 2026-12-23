# -*- coding: utf-8 -*-

# Copyright (c) 2026 Les Androïds Associés
# SPDX-License-Identifier: BSD-3-Clause (see LICENSE)
#
# AA flare types, user effects for Sergei Solokhin's Post Processing plugin (beta_22 or later).
# One effect per type, lit by any number of lights (the "flareLight" list slot, one shader pass per
# light); stack several on the same post-process for a lens preset. A preset already on the
# post-process is shared: adding it to another light connects that light to the existing layers.
# Shaders: GLSL/aa_flare_<type>.glslf, built by make_flares.py from GLSL/src/.
#
#   from aa_postfx import Flares
#   Flares.createFlare("veil")                  # selected light, else the first scene light

import os

import pyfbsdk

from aa_postfx import LensDirt

_CORE = {"intensity": 100.0, "tint": (1.0, 1.0, 1.0), "occlusion": True, "occlusionSize": 0.01,
         "glassAmount": 0.0, "glassGain": 6.0, "whiteHot": 1.0, "hotKnee": 1.0,
         "distortion": 0.0, "rays": 0.0, "rayCount": 1500.0, "smudgeAmount": 0.0, "smudgeGain": 1.0,
         "sourceEdge": 0.0, "sourceFade": 0.02}
DEFAULTS = {
    "veil": dict(_CORE, bloomAspect=1.0, bloomAmount=0.6, bloomSize=0.35, bloomTail=0.4, centreGrowth=0.5, bloomReach=0.3,
                 liftAmount=0.25, rampIn=1.0, barrelShadow=0.0, barrelSize=0.9, bloomTex=0.0,
                 holeAmount=0.0, holeSize=1.8, holeAspect=1.8, holeReach=0.3, holeLift=0.3, haloShadow=0.0, haloAspect=2.0),
    # a warm glow on the edge just outside the frame (Leitz Hugo); crescent and band off
    "edge": dict(_CORE, peak=1.15, width=0.15, opposite=False, sideOnly=False,
                 glowAmount=0.8, glow=(1.0, 0.85, 0.65), glowSize=0.3, glowStretch=1.5, glowTex=0.0, glowDetail=0.0, glowDetailScale=1.0, glowScroll=0.0, glowDrift=0.0, glowMatter=0.0, glowMatterScale=1.0, glowMatterSlide=0.0,
                 crescentAmount=0.0, crescent=(0.4, 0.6, 1.0), crescentRadius=1.2, crescentDepth=0.15,
                 crescentWidth=0.04, crescentSpectrum=0.0, crescentTex=0.0,
                 bandAmount=0.0, band=(1.0, 0.95, 0.85), bandHeight=0.12, bandLength=1.2),
    # thin blue line with a soft band (Blue Streak)
    "streak": dict(_CORE, reach=0.15, insideFade=0.0, tailAmount=0.0, outsideNear=0.0, tailReach=0.15, tailFar=0.2, streakLength=3.0, angle=0.0, bow=0.0, taper=0.0, centreGrowth=0.0,
                   lineAmount=1.0, line=(0.35, 0.6, 1.0), lineWidth=0.006, lines=1.0, lineSpacing=0.02,
                   bandAmount=0.3, band=(0.2, 0.4, 1.0), bandWidth=0.035,
                   lineCore=0.0, hotLength=1.0, flicker=0.0, flickerScale=0.3, hairAmount=0.0, hairs=0.0,
                   hairSpread=0.01, seed=0.0,
                   ellipseAmount=0.0, ellipse=(1.0, 1.0, 1.0), ellipseK=0.5, ellipseLength=0.25, ellipseHeight=0.02),
    # beaded blue streak with teal tips, long lead and tail (Panavision G-Series)
    "segments": dict(_CORE, reach=0.6, streakLength=3.0, angle=0.0, bow=0.0, coreGap=0.3, coreGapAmount=0.0,
                     lineAmount=0.4, line=(0.3, 0.5, 1.0), lineWidth=0.004,
                     segAmount=0.9, seg=(0.4, 0.7, 1.0), tip=(0.3, 1.0, 0.9), tipSpectrum=0.0, segments=8.0,
                     segLength=0.06, segWidth=0.008, kMin=-1.5, kMax=1.2, stack=0.0, seed=0.0, segTex=0.0),
    # classic blue / violet prime chain, the whole crossing (Canon K35)
    "ghosts": dict(_CORE, shiftY=0.0, sizeZero=0.0, liveAmount=0.0, liveScale=1.0, liveSlide=0.0, gate=1.0, gateX=0.0, gateFade=0.1, gateIn=0.0, darken=0.0, growY=0.0, dirtAmount=0.0, dirtGain=1.0, shade=0.0, sizeEdge=0.0, tiltSpin=0.0, tilt=0.0, tiltTravel=0.0, pairOffset=0.0, shiftX=0.0, wipeStart=1.0, wipeRange=0.0, wipeAngle=45.0, wipeScreen=0.0, aspect=1.0, levelY=0.0, softness=0.3, ringWidth=0.25, rimSpectrum=0.0,
                   fringe=0.0, edgeGhostAmount=0.0, edgeGhost=(0.3, 0.5, 1.0), edgeInset=0.12, edgeRange=0.8,
                   edgeSlope=0.25, edgeSize=0.08,
                   causticAmount=0.0, caustic=(0.9, 0.95, 1.0), causticK=1.0, causticSize=0.08, causticIn=0.55, causticOut=1.0, causticWobble=0.06,
                   ovalAmount=0.0, oval=(0.35, 0.45, 1.0), ovalAngle=22.0, ovalSlide=0.5, ovalFrom=0.0, ovalXMin=-10.0, ovalXMax=10.0, ovalLength=0.2, ovalWidth=0.012, ovalWidthMid=0.012, ovalLine=0.003,
                   ghost1Tex=0.0, ghost2Tex=0.0, ghost3Tex=0.0, ghost4Tex=0.0, chainTex=0.0,
                   ghost1Amount=0.5, ghost1=(0.3, 0.45, 1.0), ghost1K=0.4, ghost1Size=0.05, ghost1Ring=0.0,
                   ghost2Amount=0.4, ghost2=(0.6, 0.4, 1.0), ghost2K=1.0, ghost2Size=0.12, ghost2Ring=1.0,
                   ghost3Amount=0.0, ghost3=(1.0, 0.5, 0.3), ghost3K=-0.4, ghost3Size=0.03, ghost3Ring=0.0,
                   ghost4Amount=0.0, ghost4=(0.3, 1.0, 0.8), ghost4K=1.4, ghost4Size=0.02, ghost4Ring=0.0,
                   chainAmount=0.3, chainA=(0.3, 0.4, 1.0), chainB=(0.7, 0.4, 1.0), chainCount=4.0,
                   kMin=-0.6, kMax=1.6, sizeMin=0.01, sizeMax=0.06, ringChance=0.3, seed=0.0),
    # white anchored halo + rainbow outer ring (Rainbow Halo); crescent (Varo-Panchro) and ripple
    # (Dyaliscope) set up but off
    "rings": dict(_CORE, liveAmount=0.0, liveScale=1.0, liveSlide=0.0, reach=0.2, aspect=1.3,
                  haloAmount=0.5, halo=(1.0, 1.0, 1.0), haloPull=1.0, haloWidth=0.015, haloSide=0.0, haloReach=1.0, outerAmount=0.3,
                  outerGap=0.04, scratch=0.5, scratchDensity=48.0, haloTex=0.0, crescentTex=0.0, crescentRim=False, crescentGate=0.0, crescentCut=0.0, crescentWiden=0.0, crescentFlat=0.0, crescentDesat=0.0,
                  birdAmount=0.0, bird=(1.0, 1.0, 1.0), birdSpectrum=1.0, birdHeight=0.2, birdSpan=0.8, birdWidth=0.012,
                  birdTilt=4.0, birdFlat=1.0, birdSoft=0.0, birdBreak=0.0,
                  crescentAmount=0.0, crescent=(1.0, 1.0, 1.0), crescentSpectrum=1.0, crescentK=0.3,
                  crescentRadius=0.35, crescentWidth=0.04, crescentOpen=1.0,
                  rippleAmount=0.0, ripple=(0.7, 0.9, 1.0), rippleSpectrum=0.3, rippleK=0.5, rippleRadius=0.3,
                  rippleCount=8.0, rippleInner=0.0, rippleSide=0.0, rippleBreak=0.0, ripplePeak=1.05, rippleSpread=0.15, rippleTex=0.0, rippleSpin=0.0),
    # one iris and ring folded through the light (Cooke Varo-Panchro)
    "fold": dict(_CORE, foldLinear=0.8, foldCubic=1.2, foldRoundIn=0.2, foldRoundOut=0.35, foldFarIn=0.8, foldFarOut=1.4, gainMax=1.5,
                 coreAmount=0.0, core=(0.9, 0.95, 1.0), coreIn=0.1, coreOut=0.4, coreBase=0.3, coreTaper=0.0, coreSqueeze=0.0, coreGlow=(0.0, 0.0, 0.0), coreGlowOut=0.5, irisLoop=1.0, irisFromLight=0.0, irisDesat=0.0, irisClip=0.0, irisFall=0.0,
                 irisAmount=0.5, irisSize=1.1, irisInner=0.5, irisSoft=0.05, irisBase=0.15, irisFadeIn=0.3, irisFadeOut=0.6, flowAmount=0.0, flowTravel=1.5, flowSpin=0.4,
                 rimAmount=0.8, rim=(1.0, 1.0, 1.0), rimWidth=0.012, darkAmount=0.8, fillAmount=0.06, fill=(0.15, 0.3, 0.8),
                 ringAmount=0.1, ringLoop=13.0, ringRadius=0.22, ringWidth=0.03, ringDesat=0.05, ringLoopFade=0.32, ringFadeIn=0.62, ringFadeOut=0.74,
                 ringLoopMin=0.33, ringLoopSoft=0.09, ringReach=0.0, ringOuterOff=0.0, ringOuterFade=0.05, ringLoopWidth=1.2, ringFar=0.7, ringRagged=0.012, ringBurn=0.75, ringInner=0.13, fringeAmount=0.3, fringeWidth=0.05, fringeDensity=220.0,
                 coneAmount=0.0, cone=(0.85, 0.92, 1.0), coneHalf=0.44, coneSoft=0.1, coneArm=0.8, coneRays=170.0, coneDash=14.0, coneTravel=1.5, coneFall=2.5, coneFadeIn=0.35, coneFadeOut=0.7, coneRim=0.95,
                 plecAmount=0.0, plec=(1.0, 0.98, 0.92), plecSize=0.21, plecTail=0.4, plecTailRadius=0.8, plecHeadIn=0.82, plecHeadOut=0.87, plecDrop=0.8, plecCut=0.82, plecCutOut=1.12, plecShift=0.1, plecSoft=0.012, plecGrain=0.2, plecMeltIn=0.85, plecMeltOut=1.25, plecFringe=0.0, plecFringeWidth=0.012, plecMatter=0.0, plecScale=1.5, plecTravel=0.8,
                 matterAmount=0.0, matter=(0.2, 0.45, 0.8), matterRadius=0.83, matterSoft=0.04, matterShift=0.1, matterDepth=0.8, matterFan=1.5, matterLen=0.8, matterTravel=0.6, matterSpin=0.3, matterWarp=0.12,
                 diffractAmount=0.0, diffractBands=1.5, diffractTravel=0.8, diffractNoise=1.0),
    # uneven 8-spike sunstar (Minolta Rokkor); crown (Konica Hexanon) and spray set up but off
    "star": dict(_CORE, reach=0.05, centreGrowth=0.0,
                 spikeAmount=0.7, spike=(1.0, 1.0, 1.0), spikes=8.0, spikeAngle=20.0, spikeLength=0.25,
                 spikeWidth=0.003, unevenness=0.4, seed=0.0,
                 crownAmount=0.0, crown=(1.0, 0.9, 0.8), crownSpectrum=0.8, crownRays=9.0, crownSpread=70.0,
                 crownRayWidth=3.0, crownLength=0.3,
                 sprayAmount=0.0, spray=(0.7, 0.85, 1.0), sprayLength=0.25, sprayDensity=90.0, spraySide=0.0, sprayFull=0.0, sprayArc=0.0, sprayArcMid=0.0, sprayWipeRadius=0.0, spraySpectrum=0.0,
                 glareAmount=0.0, glare=(1.0, 1.0, 1.0), glareSize=0.3, glareAspect=1.0, glareContrast=2.0, glareSpin=0.0),
}

LIGHT_SLOT = "flareLight"
_loading = {}   # timer -> (effect, [lights]) for effects not connected to their lights yet

# In values, a key ending in "Sampler" takes a file name from textures/ (made by make_glare.py,
# make_ghosts.py and make_lens_textures.py), "iris_clean.png" or "glass_smudgy.png", or an absolute path.
TEXTURE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")
# our own generated images (make_glare.py), next to this file
GLARE_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "textures")


def _texture(pPath, pPrefix="AA_Flare_"):
    """An FBTexture for pPath, reusing one already in the scene."""
    lPath = os.path.normcase(os.path.normpath(os.path.join(TEXTURE_DIR, pPath)))
    for lTex in pyfbsdk.FBSystem().Scene.Textures:
        if lTex.Video is not None and os.path.normcase(os.path.normpath(lTex.Video.Filename or "")) == lPath:
            return lTex
    lTex = pyfbsdk.FBTexture(lPath)
    lTex.Name = pPrefix + os.path.splitext(os.path.basename(lPath))[0]
    return lTex


def shaderPath(pType):
    return os.path.join(LensDirt.SHADER_DIR, "aa_flare_%s.glslf" % pType)


def _pickLight():
    lLights = pyfbsdk.FBSystem().Scene.Lights
    for lLight in lLights:
        if lLight.Selected:
            return lLight
    return lLights[0] if len(lLights) else None


def _asLights(pLight):
    """pLight as a list: a light, a list of lights, or None for the selected light (else the first)."""
    if isinstance(pLight, (list, tuple)):
        return list(pLight)
    lLight = pLight or _pickLight()
    return [lLight] if lLight is not None else []


def lightsOf(pEffect):
    """Lights of a flare effect: connected ones, plus those waiting for the effect to load."""
    for lEffect, lLights in _loading.values():
        if lEffect == pEffect:
            return list(lLights)
    lProp = pEffect.PropertyList.Find(LIGHT_SLOT)
    return [lProp[i] for i in range(len(lProp))] if lProp is not None else []


def addLight(pEffect, pLight):
    """Light pEffect with pLight too (connected once the effect has loaded)."""
    for lEffect, lLights in _loading.values():
        if lEffect == pEffect:
            if pLight not in lLights:
                lLights.append(pLight)
            return
    if pLight not in lightsOf(pEffect):
        pEffect.PropertyList.Find(LIGHT_SLOT).ConnectSrc(pLight)


def createFlare(pType, pPostProcess=None, pLight=None, pValues=None, pOnDone=None, pName=None):
    """Create an AA flare effect of pType on a post-process (the current camera's by default),
    lit by pLight (a light or a list of lights). pValues override DEFAULTS[pType]. pOnDone(effect)
    once it has loaded."""
    from PySide6.QtCore import QTimer

    lPP = pPostProcess or LensDirt._findPostProcess()
    if lPP is None:
        raise RuntimeError("No active Post Processing is applied to the current camera.")
    lLights = _asLights(pLight)
    lValues = dict(DEFAULTS[pType], **(pValues or {}))

    lEffect = LensDirt._makeEffect(pName or "AA_Flare_%s" % pType.capitalize(), shaderPath(pType))
    lPP.PropertyList.Find("Use User Effects").Data = True
    lPP.PropertyList.Find("User Effects").ConnectSrc(lEffect)
    LensDirt.reloadEffect(lEffect)

    lState = {"tries": 0}

    def _step():
        # the shader's properties appear a few redraws later
        if lEffect.PropertyList.Find(LIGHT_SLOT) is not None:
            lTimer.stop()
            LensDirt._pending.remove(lTimer)
            _loading.pop(lTimer, None)
            LensDirt._setValues(lEffect, {k: v for k, v in lValues.items() if not k.endswith("Sampler")})
            for lName, lPath in lValues.items():
                if lName.endswith("Sampler"):
                    lEffect.PropertyList.Find(lName).ConnectSrc(_texture(lPath))
            for lLight in lLights:   # may have grown while loading (addLight)
                lEffect.PropertyList.Find(LIGHT_SLOT).ConnectSrc(lLight)
            print("Flares: %s ready on %s, lights %s" % (lEffect.Name, lPP.Name, ", ".join(l.Name for l in lLights) or "none"))
            if pOnDone:
                pOnDone(lEffect)
            return
        lState["tries"] += 1
        if lState["tries"] > LensDirt.WAIT_TRIES:
            lTimer.stop()
            LensDirt._pending.remove(lTimer)
            _loading.pop(lTimer, None)
            print("Flares: %s did not load, check %s" % (lEffect.Name, shaderPath(pType)))
            return
        pyfbsdk.FBApplication().UpdateAllWidgets()

    lTimer = QTimer()
    lTimer.timeout.connect(_step)
    LensDirt._pending.append(lTimer)
    _loading[lTimer] = (lEffect, lLights)
    lTimer.start(LensDirt.WAIT_MS)
    pyfbsdk.FBApplication().UpdateAllWidgets()
    return lEffect


# Lens presets: layers of (type, values over DEFAULTS[type]), tuned against reference flare footage
# . Light colour and Intensity still scale the whole stack.
PRESETS = {
    # Checked against the clip (27mm T2.8) at entry -0.6 s, just inside, 1/3 and the centre.
    # lens distortion 0.14 on the streak / star / veil: the streak is a U fixed on the lens, the spike leans
    # away from the centre, the core smears sideways near the edges.
    # thin blue full-width streak, soft white-blue core that grows toward the centre,
    # short uneven star + faint long vertical spike, faint blue dash + horizontal-oval ring ghost (k 1),
    # and a big barrel ring (larger than the frame height) whose sides show as arcs on the side edges
    "Blue Streak": [
        ("streak", dict(smudgeAmount=0.0, reach=0.01, tailAmount=0.5, tailReach=0.18, tailFar=0.2, streakLength=6.0, bow=0.0, distortion=0.14, lineAmount=0.9, line=(0.25, 0.5, 1.0),
                        lineWidth=0.004, bandAmount=0.15, band=(0.2, 0.4, 1.0), bandWidth=0.015,
                        lineCore=0.8, hotLength=0.4, flicker=0.7, flickerScale=0.25,
                        hairAmount=0.4, hairs=4.0, hairSpread=0.012)),
        ("star", dict(smudgeAmount=0.0, spikes=2.0, spikeAngle=90.0, spikeLength=0.6, spikeWidth=0.002, unevenness=0.0,
                      spikeAmount=0.2, spike=(0.7, 0.8, 1.0), distortion=0.14)),
        # photographed core glare (fine rays in a soft halo) instead of drawn spikes; already blue, so no tint
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.45, glare=(1.0, 1.0, 1.0), glareSize=0.5, glareContrast=1.0,
                      glareSampler=r"core_star.png", distortion=0.14)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.04, bloomAspect=1.8, bloomTail=0.3, centreGrowth=0.3, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.75, 0.85, 1.0), hotKnee=0.6, distortion=0.14,
                      # smoke breaks up the core; above ~0.5 it swallows the hot centre and widens the bloom
                      bloomSampler="smoke.png", bloomTex=0.4)),
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=1.8, ringWidth=0.2, chainCount=0.0,
                        ghost1Amount=0.25, ghost1=(0.3, 0.45, 1.0), ghost1K=0.2, ghost1Size=0.025, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=1.0,
                        ghost2Amount=0.2, ghost2=(0.3, 0.6, 0.6), ghost2K=1.0, ghost2Size=0.05, ghost2Ring=1.0,
                        ghost2Sampler="iris_orb.png", ghost2Tex=0.5, fringe=0.03,
                        # blob inside the side edge that slides down to the light and flattens
                        edgeGhostAmount=1.2, edgeGhost=(0.3, 0.5, 1.0))),
        # the barrel: blurry evolving stains swaying slowly along the side edges with soft matter sliding over them, strongest on the edge nearest the light and fainter on the far one,
        # a smoky texture with a second one scrolling over it; a soft blue body and a smaller warm-white heart
        ("edge", dict(smudgeAmount=0.0, peak=0.6, width=0.6, sideOnly=True, farEdge=0.45, glowAmount=3.0, glow=(0.3, 0.5, 1.0), glowSize=0.28, glowStretch=1.8,
                      glowSampler="smoke.png", glowTex=1.0,
                      glowDetailSampler=r"glare_round_fur.png", glowDetail=0.5, glowDetailScale=0.8, glowScroll=0.4,
                      glowDrift=0.2, glowMatterSampler=r"ghost_matter.png", glowMatter=0.7, glowMatterScale=0.3, glowMatterSlide=0.2,
                      crescentAmount=0.0, bandAmount=0.0)),
        ("edge", dict(smudgeAmount=0.0, peak=0.75, width=0.4, sideOnly=True, farEdge=0.3, glowAmount=2.0, glow=(0.9, 0.95, 1.0), glowSize=0.12, glowStretch=1.6,
                      glowSampler="smoke.png", glowTex=1.0,
                      glowDetailSampler=r"glare_round_fur.png", glowDetail=0.5, glowDetailScale=1.2, glowScroll=-0.5,
                      glowDrift=-0.15, glowMatterSampler=r"ghost_matter.png", glowMatter=0.6, glowMatterScale=0.45, glowMatterSlide=-0.15,
                      crescentAmount=0.0, bandAmount=0.0)),
        # dim blue glow around the core, ~0.2 frame heights; no white-hot and no glass (it would light every speck)
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.55, bloomSize=0.14, bloomTail=0.3, centreGrowth=0.0, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.35, 0.55, 1.0), whiteHot=0.0, distortion=0.14, glassAmount=0.0)),
    ],
    # Checked against the clip (38mm T2.8) at entry, 1/10, 1/5, the middle, 3/4 and exit (2026-10-28).
    # white elliptical halo (2:1) centred on the frame and passing through the light: huge near the edges,
    # small in the middle; a thick rainbow crescent (red inside) on the side away from the light, only near
    # the edges; in the middle, thin rainbow rings in a band outside the halo; big soft core and a milky
    # veil that peaks in the middle. No streak.
    "Rainbow Halo": [
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.06, bloomAspect=2.5, bloomTail=0.8, centreGrowth=0.0,
                      bloomReach=0.05, liftAmount=0.35, rampIn=0.5, tint=(0.65, 0.78, 1.0),
                      # dark ellipse around the light at entry, lifted haze outside it; fine radial streaks
                      holeAmount=1.0, holeLift=0.2, rays=0.06,
                      # darker inside the white halo
                      haloShadow=0.5)),
        ("rings", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, rays=0.06, reach=0.15, aspect=2.0, haloAmount=0.35, halo=(1.0, 0.95, 0.85), haloPull=1.0,
                       haloWidth=0.006, haloSide=0.6, haloReach=0.03, outerAmount=0.0, scratch=0.25, scratchDensity=200.0,
                       crescentAmount=0.22, crescentDesat=0.45, crescent=(1.0, 1.0, 1.0), crescentSpectrum=1.0, crescentK=-0.22,
                       crescentRadius=0.4, crescentWidth=0.09, crescentOpen=-1.0, crescentGate=0.78,
                       # streaky photographed rainbow, red inside like the clip
                       crescentSampler=r"rainbow_rays.png", crescentTex=1.0,
                       rippleAmount=0.7, ripple=(1.0, 1.0, 1.0), rippleSpectrum=1.0, rippleK=-0.15,
                       rippleSampler=r"rainbow_ring.png", rippleTex=1.0, rippleSpin=0.5,
                       rippleRadius=0.75, rippleCount=6.0, rippleInner=0.48, ripplePeak=0.0, rippleSpread=0.45, rippleSide=1.0, rippleBreak=0.8)),
        # small ghosts on the light line: orange smear with a rainbow rim past the centre, faint blue smudge
        ("ghosts", dict(rays=0.06, gate=1.0, gateFade=0.1, aspect=2.0, softness=1.0, rimSpectrum=0.5, chainCount=0.0,
                        ghost1Amount=0.5, ghost1=(1.0, 0.75, 0.55), ghost1K=1.2, ghost1Size=0.026, ghost1Ring=0.0,
                        ghost2Amount=0.2, ghost2=(0.4, 0.5, 1.0), ghost2K=0.7, ghost2Size=0.045, ghost2Ring=0.0)),
        # wide soft blue glow around the core (the core itself stays small and never grows)
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.55, bloomSize=0.3, bloomAspect=2.0, bloomTail=0.5, centreGrowth=0.0, bloomReach=0.15,
                      liftAmount=0.0, tint=(0.6, 0.75, 1.0), whiteHot=0.0)),
        # flat tapered white-blue spike only while the light crosses the edge (entry / exit glare)
        ("streak", dict(smudgeAmount=0.0, rays=0.06, reach=0.15, insideFade=0.08, streakLength=0.2, taper=1.0,
                        lineAmount=0.35, line=(0.85, 0.92, 1.0), lineWidth=0.02, lineCore=1.0, hotLength=0.1,
                        bandAmount=1.0, band=(0.6, 0.75, 1.0), bandWidth=0.04, hotKnee=0.6)),
        # row of ghosts between the light and the centre, at the light's height: vertical ovals (orange near the
        # light, big blue at 0.59, dim blue at 0.67) and wide blue / violet ellipses (0.43, by the centre)
        ("ghosts", dict(rays=0.06, gate=1.0, gateFade=0.1, aspect=0.45, levelY=1.0, softness=0.5, rimSpectrum=0.5,
                        chainCount=0.0,
                        ghost1Amount=0.6, ghost1=(1.0, 0.65, 0.35), ghost1K=-0.86, ghost1Size=0.035, ghost1Ring=0.0,
                        ghost2Amount=0.45, ghost2=(0.25, 0.4, 0.85), ghost2K=-0.59, ghost2Size=0.08, ghost2Ring=0.0,
                        ghost3Amount=0.25, ghost3=(0.3, 0.5, 0.9), ghost3K=-0.67, ghost3Size=0.03, ghost3Ring=0.0)),
        ("ghosts", dict(rays=0.06, gate=1.0, gateFade=0.1, aspect=2.4, levelY=1.0, softness=0.6, rimSpectrum=0.3,
                        chainCount=0.0,
                        ghost1Amount=0.45, ghost1=(0.3, 0.45, 0.9), ghost1K=-0.43, ghost1Size=0.045, ghost1Ring=0.0,
                        ghost2Amount=0.25, ghost2=(0.5, 0.4, 0.9), ghost2K=-0.1, ghost2Size=0.04, ghost2Ring=0.0)),
    ],
    # Matched against the clip (32mm T2), light u = 0.114 + 0.0709 (t - 4.5), v 0.66 (2026-10-29).
    # full-width layered silver-blue band (thin line, soft band, wide faint envelope) that leads in ~3 s and
    # thickens toward the centre; bright white ellipse riding the band between the light and the centre
    # (k -0.17); pale blue horizontal oval on the band just past the centre (k 0.17); starburst core with a thin
    # blue arc on its outer side; small blue ghosts by the light; below the band an orange disc, a tall pale
    # oval (only in the middle) and a faint wide red line at the mirrored height.
    "Silver Bird": [
        # hairline and soft core of the band (thickens toward the centre); the ovals below make its body
        ("streak", dict(smudgeAmount=0.0, reach=0.6, outsideNear=0.8, streakLength=6.0, centreGrowth=2.0, lineAmount=0.45,
                        line=(0.85, 0.92, 1.0), lineWidth=0.004, lineCore=0.8, hotLength=0.3, bandAmount=0.25,
                        band=(0.6, 0.72, 0.9), bandWidth=0.025, ellipseAmount=0.0)),
        # ovals on the band wipe in / out (sliver, crescent, whole) instead of fading, as in the clip
        # body of the band: stacked translucent silver-blue pills (Iris_Silk stretched 22:1) on the light's line,
        # 2.5x thicker with the light in the middle
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.2, wipeStart=1.12, wipeRange=0.06, wipeAngle=60.0, growY=1.5, aspect=22.0, levelY=1.0, softness=0.3, chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(0.55, 0.65, 0.85), ghost1K=0.0, ghost1Size=0.06, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0,
                        ghost2Amount=0.3, ghost2=(0.6, 0.7, 0.9), ghost2K=-0.4, ghost2Size=0.02, ghost2Ring=0.0,
                        ghost2Sampler="iris_silk.png", ghost2Tex=1.0,
                        ghost3Amount=0.25, ghost3=(0.55, 0.68, 0.9), ghost3K=0.5, ghost3Size=0.02, ghost3Ring=0.0,
                        ghost3Sampler="iris_silk.png", ghost3Tex=1.0)),
        # core glare + a one-sided fan of fine rays away from the centre (the bird's tail, with the rainbow arc)
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.7, glare=(0.8, 0.88, 1.0), glareSize=0.7, glareContrast=1.0,
                      sprayAmount=0.2, spray=(0.6, 0.75, 1.0), sprayLength=0.25, sprayDensity=200.0, spraySide=1.0,
                      glareSampler=r"core_star.png")),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.035, bloomAspect=1.3, bloomReach=0.05, liftAmount=0.0,
                      tint=(0.75, 0.85, 1.0))),
        # "flying bird": two rainbow wings from the core (gull shape, red outside), body pointing away from the
        # centre; in the middle the wings join in a flat segment over the light
        ("rings", dict(reach=0.1, aspect=1.0, haloAmount=0.0, outerAmount=0.0, rippleAmount=0.0, crescentAmount=0.0,
                       birdAmount=0.55, bird=(0.4, 0.6, 1.0), birdSpectrum=0.35, birdHeight=0.22, birdSpan=1.1,
                       birdWidth=0.018, birdTilt=4.0, birdFlat=1.0,
                       # soft, broken up and streaked by fine rays, not a clean vector line
                       birdSoft=0.7, birdBreak=0.6, rays=0.15)),
        # on the band: pale blue oval past the centre; small blue ghosts by the light
        ("ghosts", dict(gate=2.0, gateFade=0.2, wipeStart=1.16, wipeRange=0.05, wipeAngle=80.0, aspect=2.5, levelY=1.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(0.55, 0.7, 0.95), ghost1K=0.17, ghost1Size=0.075, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0,
                        ghost2Amount=0.0)),
        # by the light, just below the band: vertical oval with a bright rim, smaller teal teardrop (Iris_Clean rims)
        ("ghosts", dict(gate=2.0, gateFade=0.1, wipeStart=0.95, wipeRange=0.08, wipeAngle=60.0, aspect=0.42, levelY=0.8, softness=0.4, rimSpectrum=0.3, chainCount=0.0,
                        ghost1Amount=1.0, ghost1=(0.6, 0.75, 1.0), ghost1K=-0.77, ghost1Size=0.036, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=1.0,
                        ghost2Amount=0.8, ghost2=(0.45, 0.85, 0.95), ghost2K=-0.54, ghost2Size=0.022, ghost2Ring=0.0,
                        ghost2Sampler="iris_clean.png", ghost2Tex=1.0)),
        # below the band, wiped in / out from the lower right (fixed on screen, as in the clip; whole between 7.8 and
        # 12.6 s, gone by 5 and 15 s). levelY < 0 pushes a ghost further below than its k (the clip's ghosts mirror less
        # across than down): orange disc k 0.33 (0.59 down), faint wide red line at 1.42 down
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.1, wipeStart=0.35, wipeRange=0.35, wipeAngle=135.0, wipeScreen=1.0,
                        aspect=0.85, levelY=-0.2, softness=0.8, chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(1.0, 0.45, 0.3), ghost1K=0.33, ghost1Size=0.085, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # the red line at the mirrored height is two very flat ovals, wiped from the right of the screen both ways
        # (levelY puts them 0.39 below the light whatever their k): long faint greyish one, k 0 ...
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.2, wipeStart=0.68, wipeRange=0.15, wipeAngle=180.0, wipeScreen=1.0,
                        aspect=220.0, levelY=-1.4375, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.25, ghost1=(0.6, 0.35, 0.3), ghost1K=0.0, ghost1Size=0.0057, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # big tall faint oval with a defined rim hanging from the band (0.3 x 0.6, the orange disc sits inside it), and a fainter one further out,
        # only while the light is near the middle (with the light 0.16 above the centre the edge never drops below
        # 0.32, so the gate measures the horizontal distance only)
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=2.0, gateX=1.0, gateFade=0.1, wipeStart=0.25, wipeRange=0.15, wipeAngle=135.0, wipeScreen=1.0, aspect=0.5, levelY=0.107, softness=0.3, rimSpectrum=0.2, chainCount=0.0,
                        ghost1Amount=0.22, ghost1=(0.6, 0.72, 0.9), ghost1K=0.4, ghost1Size=0.3, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=1.0,
                        ghost2Amount=0.08, ghost2=(0.7, 0.8, 0.6), ghost2K=2.5, ghost2Size=0.25, ghost2Ring=0.0,
                        ghost2Sampler="iris_ghost.png", ghost2Tex=1.0)),
        # thin bright vertical line hanging below the band in the middle of the tall oval
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=2.0, gateX=1.0, gateFade=0.1, wipeStart=0.25, wipeRange=0.15, wipeAngle=135.0, wipeScreen=1.0, aspect=0.03, levelY=-0.12, softness=0.8, chainCount=0.0,
                        ghost1Amount=0.5, ghost1=(0.95, 0.92, 0.8), ghost1K=0.4, ghost1Size=0.18, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # bright white ellipse riding the band between the light and the centre, crisp rim (Iris_Clean)
        ("ghosts", dict(gate=2.0, gateFade=0.2, wipeStart=1.18, wipeRange=0.06, wipeAngle=30.0, aspect=12.0, levelY=1.0, softness=0.3, chainCount=0.0,
                        ghost1Amount=0.9, ghost1=(0.95, 0.97, 1.0), ghost1K=-0.17, ghost1Size=0.018, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # ... and a shorter, thicker orange-red one drifting against the light (k 0.15)
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.2, wipeStart=0.5, wipeRange=0.2, wipeAngle=180.0, wipeScreen=1.0,
                        aspect=80.0, levelY=-1.12, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(0.9, 0.35, 0.2), ghost1K=0.15, ghost1Size=0.0115, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
    ],
    # Checked against the clip (35mm T2.8 1.3x), light u = 0.055 + 0.0875 (t - 5), v 0.75 (2026-10-29).
    # Textured white core (Core_14) with a blue glow and two blue diagonal spikes; the two blue "streaks" are long
    # squeezed ovals racing across the frame ~4x faster than the light (k -4), only on screen around the middle:
    # a thin horizontal one through the core and a wider one tilted 5 degrees crossing just under it. Small blue
    # dash between the light and the centre (k -0.26), long faint line on the far side, faint teal dot and ring
    # below. Everything fades (no wipes, LensFlare_Breakdowns.md).
    "Blue Spikes": [
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.6, bloomSize=0.06, bloomAspect=1.0, bloomTail=0.3, centreGrowth=0.0, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.6, 0.75, 1.0), whiteHot=0.0)),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=1.0, glare=(1.0, 1.0, 1.0), glareSize=0.25, glareContrast=1.0,
                      glareSampler=r"core_star.png")),
        # the two blue diagonal spikes, longer in the middle
        ("star", dict(smudgeAmount=0.0, spikes=2.0, spikeAngle=50.0, spikeLength=0.06, spikeWidth=0.006, unevenness=0.3, centreGrowth=1.0,
                      spikeAmount=0.6, spike=(0.3, 0.45, 1.0))),
        # thin horizontal squeezed oval through the core, racing across (k -4)
        ("ghosts", dict(smudgeAmount=0.0, dirtAmount=0.0, shade=0.0, gate=2.0, gateFade=0.1, aspect=120.0, levelY=1.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.6, ghost1=(0.2, 0.35, 1.0), ghost1K=-4.0, ghost1Size=0.0065, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # wider squeezed oval tilted 5 degrees (down to the right), crossing just under the core (levelY 1.03),
        # its centre ~0.28 left of the mirror point
        ("ghosts", dict(smudgeAmount=0.0, dirtAmount=0.0, shade=0.0, gate=2.0, gateFade=0.1, aspect=45.0, tilt=-5.0, tiltTravel=1.0, shiftX=-0.28, levelY=1.03, softness=0.8, chainCount=0.0,
                        ghost1Amount=0.45, ghost1=(0.15, 0.25, 0.9), ghost1K=-3.9, ghost1Size=0.013, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # small blue dash between the light and the centre
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=6.0, levelY=1.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.6, ghost1=(0.2, 0.35, 1.0), ghost1K=-0.26, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # long faint line on the far side
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=70.0, levelY=1.0, softness=1.0, chainCount=0.0,
                        ghost1Amount=0.12, ghost1=(0.2, 0.35, 1.0), ghost1K=1.37, ghost1Size=0.006, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # ghosts while the light passes the middle (very faint, LensFlare_Breakdowns.md): teal dot mirrored across the
        # centre with a faint ring and soft blobs around it
        ("ghosts", dict(gate=0.5, gateX=1.0, gateFade=0.15, aspect=1.0, levelY=0.08, softness=0.6, ringWidth=0.15,
                        chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(0.3, 0.9, 0.8), ghost1K=1.0, ghost1Size=0.01, ghost1Ring=0.0,
                        ghost2Amount=0.06, ghost2=(0.3, 0.7, 0.8), ghost2K=1.0, ghost2Size=0.06, ghost2Ring=1.0,
                        ghost2Sampler="iris_clean.png", ghost2Tex=1.0,
                        ghost3Amount=0.05, ghost3=(0.4, 0.6, 0.8), ghost3K=1.3, ghost3Size=0.09, ghost3Ring=0.0,
                        ghost3Sampler="iris_ghost.png", ghost3Tex=1.0)),
        # small rainbow-rimmed fan lower down, moving twice as fast as the mirror
        ("ghosts", dict(gate=0.6, gateX=1.0, gateFade=0.15, aspect=0.45, tilt=30.0, levelY=0.16, softness=0.5, ringWidth=0.4,
                        rimSpectrum=1.0, chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(0.6, 0.7, 1.0), ghost1K=2.0, ghost1Size=0.045, ghost1Ring=1.0,
                        ghost2Amount=0.0)),
        # faint vertical shaft hanging under the core
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.4, gateX=1.0, gateFade=0.15, aspect=0.15, levelY=-0.09, softness=1.0, chainCount=0.0,
                        ghost1Amount=0.06, ghost1=(0.5, 0.65, 0.9), ghost1K=0.1, ghost1Size=0.25, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
    ],
    # Checked against the clip (35mm T4), light u = 0.095 + 0.0825 (t - 5), v 0.72 (2026-10-29).
    # Beaded blue streak (blue pills at their own k, teal smoky smudges, small red-amber tips), white core with
    # short spikes, pairs of parallel blue diagonal bars sliding along their axis, a pale blue glow on the frame
    # edge nearest the light, small red dot under the line, red dash outside the light, red / blue two-tone disc
    # below the centre. Everything fades (LensFlare_Breakdowns.md).
    "Beaded Streak": [
        ("veil", dict(bloomAmount=1.0, bloomSize=0.045, bloomAspect=1.6, bloomTail=0.3, centreGrowth=0.0, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.95, 0.98, 1.0), smudgeAmount=0.0)),
        ("star", dict(spikeAmount=0.0, glareAmount=0.7, glare=(0.88, 0.95, 1.0), glareSize=0.24, glareAspect=1.5, glareContrast=1.0, smudgeAmount=0.0,
                      glareSampler=r"core_rays.png")),
        # beaded streak: thin line + blue pills at their own k, teal tips
        ("segments", dict(reach=0.6, streakLength=3.0, lineAmount=0.3, line=(0.2, 0.35, 1.0), lineWidth=0.003,
                          segAmount=0.45, seg=(0.25, 0.4, 1.0), tip=(0.3, 0.9, 0.85), segments=12.0, segLength=0.12,
                          segWidth=0.006, kMin=-1.5, kMax=1.5, whiteHot=0.0, smudgeAmount=0.0,
                          # no streak around the core: only the fast band below crosses it
                          coreGap=0.3, coreGapAmount=0.95)),
        # teal smoky smudges on the line, faint violet wisp above it on the far side
        ("ghosts", dict(gate=1.3, gateFade=0.2, aspect=5.0, levelY=1.0, softness=0.8, chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(0.3, 0.8, 0.8), ghost1K=0.4, ghost1Size=0.03, ghost1Ring=0.0,
                        ghost1Sampler="smoke.png", ghost1Tex=1.0,
                        ghost2Amount=0.3, ghost2=(0.3, 0.75, 0.85), ghost2K=0.9, ghost2Size=0.025, ghost2Ring=0.0,
                        ghost2Sampler="smoke.png", ghost2Tex=1.0,
                        ghost3Amount=0.12, ghost3=(0.45, 0.4, 1.0), ghost3K=1.2, ghost3Size=0.05, ghost3Ring=0.0,
                        ghost3Sampler="smoke.png", ghost3Tex=1.0)),
        # red-pink dash on the line outside the light (k -2.3)
        ("ghosts", dict(gate=1.3, gateFade=0.2, aspect=3.0, levelY=1.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.5, ghost1=(1.0, 0.3, 0.4), ghost1K=-2.3, ghost1Size=0.006, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # small red dot just under the line, between the light and the centre
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=1.0, levelY=0.17, softness=0.5, chainCount=0.0,
                        ghost1Amount=0.5, ghost1=(1.0, 0.25, 0.2), ghost1K=-0.46, ghost1Size=0.006, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # four filled blue ovals by the core (clean, like the core and the streak: no smudge or dirt): a parallel pair up-right ...
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=6.0, tilt=55.0, tiltTravel=1.0, pairOffset=0.025, shiftX=0.075, levelY=1.0,
                        smudgeAmount=0.0, dirtAmount=0.0, shade=0.0,
                        softness=0.7, chainCount=0.0,
                        ghost1Amount=0.9, ghost1=(0.3, 0.45, 1.0), ghost1K=-1.06, ghost1Size=0.01, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # ... and a parallel pair down-left, sliding along their axis
        ("ghosts", dict(gate=1.0, gateFade=0.1, aspect=6.0, tilt=55.0, tiltTravel=1.0, pairOffset=0.025, shiftX=-0.08, levelY=1.0,
                        smudgeAmount=0.0, dirtAmount=0.0, shade=0.0,
                        softness=0.7, chainCount=0.0,
                        ghost1Amount=0.9, ghost1=(0.3, 0.45, 1.0), ghost1K=-0.95, ghost1Size=0.01, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # chain of soft anamorphically squeezed ghosts below the centre, on the line light -> centre (middle part):
        # small blue oval (k 0.9), faint pinkish oval (k 1.3) ...
        ("ghosts", dict(gate=0.4, gateX=1.0, gateFade=0.15, aspect=3.8, levelY=0.15, softness=1.0, chainCount=0.0,
                        ghost1Amount=0.3, ghost1=(0.35, 0.5, 1.0), ghost1K=0.9, ghost1Size=0.015, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=0.35,
                        ghost2Amount=0.15, ghost2=(0.8, 0.55, 0.6), ghost2K=1.27, ghost2Size=0.027, ghost2Ring=0.0,
                        ghost2Sampler="iris_silk.png", ghost2Tex=0.35)),
        # ... red squeezed oval (k 1.62) with a big faint squeezed halo around the chain ...
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.4, gateX=1.0, gateFade=0.15, aspect=2.1, levelY=0.1, softness=1.0, chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(0.9, 0.3, 0.25), ghost1K=1.62, ghost1Size=0.06, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=0.35,
                        ghost2Amount=0.05, ghost2=(0.45, 0.5, 0.65), ghost2K=1.3, ghost2Size=0.15, ghost2Ring=0.0)),
        # ... and its blue lower rim (same oval drawn a bit lower in blue, under the red)
        ("ghosts", dict(gate=0.4, gateX=1.0, gateFade=0.15, aspect=2.1, levelY=0.0, softness=1.0, ringWidth=0.5, chainCount=0.0,
                        ghost1Amount=0.25, ghost1=(0.3, 0.4, 1.0), ghost1K=1.62, ghost1Size=0.06, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # squeezed anamorphic ghosts: streaky blue-violet wisp above the line on the far side ...
        ("ghosts", dict(gate=1.0, gateFade=0.15, aspect=7.5, levelY=1.2, softness=0.8, chainCount=0.0,
                        ghost1Amount=0.45, ghost1=(0.35, 0.35, 1.0), ghost1K=1.0, ghost1Size=0.04, ghost1Ring=0.0,
                        ghost1Sampler="smoke.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # ... flat blue ovals and a streaky wisp just under the line
        ("ghosts", dict(gate=1.0, gateFade=0.15, aspect=6.0, levelY=0.85, softness=0.7, chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(0.25, 0.4, 1.0), ghost1K=0.6, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0,
                        ghost2Amount=0.35, ghost2=(0.25, 0.4, 1.0), ghost2K=0.9, ghost2Size=0.015, ghost2Ring=0.0,
                        ghost2Sampler="iris_silk.png", ghost2Tex=1.0,
                        ghost3Amount=0.2, ghost3=(0.3, 0.35, 0.95), ghost3K=1.1, ghost3Size=0.035, ghost3Ring=0.0,
                        ghost3Sampler="smoke.png", ghost3Tex=1.0)),
        # streaky pale blue glow (Element_Smoke) on the frame edge nearest the light, while the light is ~0.4-1 edge units out
        ("edge", dict(peak=0.75, width=0.3, sideOnly=True, glowAmount=1.6, glow=(0.4, 0.55, 0.9), glowSize=0.16, glowStretch=6.0,
                      glowSampler="smoke.png", glowTex=1.0,
                      # fine streaks sliding along the edge over the frosted glass as the light moves (shimmer)
                      glowDetailSampler=r"glare_round_fur.png",
                      glowDetail=0.8, glowDetailScale=2.0, glowScroll=2.0)),
        # wide squeezed cool blue glow around the core
        ("veil", dict(bloomAmount=0.26, bloomSize=0.09, bloomAspect=1.6, bloomTail=0.4, centreGrowth=0.0, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.3, 0.5, 0.85), whiteHot=0.0, smudgeAmount=0.0)),
        # fast blue band, a long squeezed oval (2.5 fh, tilted 1 degree) racing across ~6x faster than the light, crosses the core ~8.8-11.2 s
        ("ghosts", dict(gate=2.0, gateFade=0.1, aspect=105.0, tilt=-1.0, tiltTravel=1.0, shiftX=-0.27, levelY=1.0, softness=0.8, chainCount=0.0,
                        smudgeAmount=0.0, dirtAmount=0.0, shade=0.0,
                        ghost1Amount=0.55, ghost1=(0.2, 0.35, 1.0), ghost1K=-6.0, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # its fainter partner, wider and tilted, along its own axis under the core
        ("ghosts", dict(gate=2.0, gateFade=0.1, aspect=45.0, tilt=-4.0, tiltTravel=1.0, shiftX=-0.35, levelY=1.03, softness=1.0,
                        chainCount=0.0, smudgeAmount=0.0, dirtAmount=0.0, shade=0.0,
                        ghost1Amount=0.18, ghost1=(0.15, 0.25, 0.9), ghost1K=-5.8, ghost1Size=0.018, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=1.0, ghost2Amount=0.0)),
    ],
    # Checked ghost by ghost against the clip (35mm T2.4, zoomed), light u = 0.02 + 0.095 (t - 5), v 0.72 (2026-10-30).
    # Nothing here is a plain disc: rimmed ovals with a caustic inside (make_ghosts.py), squeezed ~1.4:1, leaning with
    # the light and shrinking toward the middle; a pointed vesica; huge squeezed discs with thin warm rims; a wide
    # speckled ring. Amber segmented streak ~3 s before entry and after exit. Everything fades (LensFlare_Breakdowns.md).
    "Caustic Ghosts": [
        ("veil", dict(bloomAmount=1.0, bloomSize=0.085, bloomAspect=1.4, bloomTail=0.4, centreGrowth=0.5, bloomReach=0.05,
                      liftAmount=0.03, tint=(0.8, 0.85, 1.0), smudgeAmount=0.3)),
        ("star", dict(spikeAmount=0.0, glareAmount=0.8, glare=(0.85, 0.9, 1.0), glareSize=0.6, glareContrast=1.0, centreGrowth=0.3, smudgeAmount=0.3,
                      glareSampler=r"core_beams.png", glareAspect=1.4)),
        # broad blue glow around the core, growing toward the middle
        ("veil", dict(bloomAmount=0.45, bloomSize=0.16, bloomAspect=1.4, bloomTail=0.3, centreGrowth=0.3, bloomReach=0.1,
                      liftAmount=0.0, tint=(0.35, 0.5, 1.0), whiteHot=0.0, smudgeAmount=0.3)),
        # amber streak: thin line + amber segments at their own k, warmer tips
        ("segments", dict(reach=0.7, streakLength=3.0, lineAmount=0.15, line=(1.0, 0.6, 0.15), lineWidth=0.003,
                          segAmount=1.0, seg=(1.0, 0.7, 0.25), tip=(1.0, 0.45, 0.1), segments=14.0, segLength=0.12,
                          segWidth=0.005, kMin=-2.0, kMax=2.0, stack=0.003, whiteHot=0.0)),
        # two tall translucent pink ovals above the line by the light, leaning a little
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.3, gateFade=0.2, aspect=0.42, tilt=10.0, levelY=2.56, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.16, ghost1=(0.85, 0.6, 0.8), ghost1K=-0.65, ghost1Size=0.12, ghost1Ring=0.0,
                        ghost1Sampler="iris_silk.png", ghost1Tex=0.5,
                        ghost2Amount=0.1, ghost2=(1.0, 0.6, 0.5), ghost2K=-0.6, ghost2Size=0.06, ghost2Ring=0.0)),
        # small orange spark just below the line by the light, white in the middle
        ("ghosts", dict(gate=1.3, gateFade=0.2, aspect=3.0, tilt=60.0, levelY=0.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=1.0, ghost1=(1.0, 0.6, 0.35), ghost1K=-0.55, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # big orange pointed vesica beyond the light (a disc cut by a copy of itself: a wipe that never ends)
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.0, gateFade=0.15, wipeStart=-1.0, wipeRange=2.8, wipeAngle=0.0, wipeScreen=1.0, aspect=1.03,
                        levelY=0.0, softness=0.3, rimSpectrum=0.3, chainCount=0.0,
                        ghost1Amount=0.25, ghost1=(0.85, 0.5, 0.15), ghost1K=-1.85, ghost1Size=0.29, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # huge squeezed pinkish discs with thin warm rims around the violet oval
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.7, gateX=1.0, gateFade=0.15, sizeEdge=0.6, aspect=1.8, levelY=0.0, softness=0.3, ringWidth=0.06,
                        chainCount=0.0,
                        ghost1Amount=0.2, ghost1=(0.9, 0.55, 0.55), ghost1K=0.5, ghost1Size=0.15, ghost1Ring=0.9,
                        ghost2Amount=0.2, ghost2=(0.9, 0.5, 0.45), ghost2K=0.5, ghost2Size=0.3, ghost2Ring=0.9)),
        # violet squeezed oval: blue rim, soft fill
        ("ghosts", dict(gate=0.7, gateX=1.0, gateFade=0.15, sizeEdge=1.1, aspect=1.45, levelY=0.0, softness=0.5, ringWidth=0.15,
                        chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(0.3, 0.35, 1.0), ghost1K=0.55, ghost1Size=0.072, ghost1Ring=0.7,
                        ghost2Amount=0.0)),
        # pink ghost (bean caustic) and orange ghost (four-pointed caustic): shrink toward the middle, lean with the light
        ("ghosts", dict(gate=0.7, gateX=1.0, gateFade=0.15, sizeEdge=7.0, tiltSpin=-38.0, aspect=1.4, levelY=0.07, softness=0.3,
                        chainCount=0.0,
                        ghost1Amount=0.4, ghost1=(1.0, 0.55, 0.75), ghost1K=1.27, ghost1Size=0.013, ghost1Ring=0.0,
                        ghost1Sampler=r"ghost_bean.png", ghost1Tex=1.0,
                        ghost2Amount=0.4, ghost2=(1.0, 0.5, 0.3), ghost2K=1.6, ghost2Size=0.014, ghost2Ring=0.0,
                        ghost2Sampler=r"ghost_astroid.png", ghost2Tex=1.0)),
        # far ghost: the same caustic flattened into a wide leaf
        ("ghosts", dict(gate=0.7, gateX=1.0, gateFade=0.15, sizeEdge=3.0, tiltSpin=-38.0, aspect=2.6, levelY=0.03, softness=0.3,
                        chainCount=0.0,
                        ghost1Amount=0.5, ghost1=(1.0, 0.7, 0.4), ghost1K=2.15, ghost1Size=0.022, ghost1Ring=0.0,
                        ghost1Sampler=r"ghost_astroid.png", ghost1Tex=1.0, ghost2Amount=0.0)),
        # long thin teal line under the light (squeezed oval, k 0.5)
        ("ghosts", dict(gate=0.8, gateX=1.0, gateFade=0.15, aspect=125.0, levelY=-0.21, softness=1.0, chainCount=0.0,
                        ghost1Amount=0.7, ghost1=(0.5, 0.9, 0.85), ghost1K=0.5, ghost1Size=0.004, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # wide speckled ring (its own grain, no ghost dirt), Rainbow2 fitted on its inner edge: only on the side away from the light (a wipe growing
        # with the light's distance from the middle), both sides with the light in the middle
        # turns with the light, and the rainbow slides a little against the grain (its own k)
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.5, gateX=1.0, gateFade=0.2, wipeStart=0.0, wipeRange=2.0, wipeAngle=180.0, aspect=1.25, dirtAmount=0.0, shade=0.0, tiltSpin=15.0,
                        levelY=0.0, softness=0.6, chainCount=0.0,
                        ghost1Amount=0.28, ghost1=(1.0, 1.0, 1.0), ghost1K=-0.17, ghost1Size=1.0, ghost1Ring=0.0,
                        ghost1Sampler=r"ghost_grainring.png", ghost1Tex=1.0,
                        ghost2Amount=0.4, ghost2=(1.0, 1.0, 1.0), ghost2K=-0.22, ghost2Size=0.92, ghost2Ring=0.0,
                        ghost2Sampler=r"rainbow_ring.png", ghost2Tex=1.0)),
    ],
    # spherical zoom, everything on the line light -> centre. Most ghosts are discs cut by a copy of themselves that
    # slides with the light (wipe, 17 degrees = the line's slope): whole in the middle, ovals, then slivers near the edges
    "Wiped Ghost Chain": [
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.13, bloomTail=0.5, centreGrowth=0.6, bloomReach=0.05,
                      liftAmount=0.2, tint=(0.75, 0.88, 1.0))),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.45, glare=(0.85, 0.93, 1.0), glareSize=0.35, glareContrast=1.0, centreGrowth=0.3,
                      glareSampler=r"core_rays.png")),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.5, bloomSize=0.45, bloomTail=0.4, centreGrowth=0.3, bloomReach=0.1,
                      liftAmount=0.0, tint=(0.3, 0.5, 0.9), whiteHot=0.0)),
        # the first to arrive and the last to leave, well before entry: blue disc over a red one
        ("ghosts", dict(gate=1.42, gateFade=0.06, softness=0.3, chainCount=0.0,
                        ghost1Amount=0.25, ghost1=(0.3, 0.45, 1.0), ghost1K=-0.64, ghost1Size=0.067, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=0.6,
                        ghost2Amount=0.25, ghost2=(1.0, 0.4, 0.4), ghost2K=-0.61, ghost2Size=0.045, ghost2Ring=0.0,
                        ghost3Amount=0.0)),
        # faint big green discs, already there at 4 s
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.5, gateFade=0.08, softness=0.4, chainCount=0.0,
                        ghost1Amount=0.15, ghost1=(0.25, 0.3, 0.15), ghost1K=-0.45, ghost1Size=0.15, ghost1Ring=0.0,
                        ghost2Amount=0.15, ghost2=(0.2, 0.28, 0.22), ghost2K=-0.27, ghost2Size=0.13, ghost2Ring=0.0)),
        # big blue-grey disc on the far side, only while the light is off screen
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.5, gateIn=1.2, gateFade=0.08, softness=0.15, chainCount=0.0, dirtAmount=0.4,
                        ghost1Amount=0.13, ghost1=(0.3, 0.45, 0.55), ghost1K=0.45, ghost1Size=0.27, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # orange disc, arrives with the amber ones
        ("ghosts", dict(gate=1.24, gateFade=0.05, softness=0.3, chainCount=0.0,
                        ghost1Amount=0.3, ghost1=(0.9, 0.45, 0.1), ghost1K=-0.46, ghost1Size=0.05, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        # amber discs, D-shaped near the edges
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.24, gateFade=0.05, softness=0.2, chainCount=0.0, wipeStart=0.0, wipeRange=3.4, wipeAngle=-17.0,
                        ghost1Amount=0.2, ghost1=(0.8, 0.5, 0.12), ghost1K=-0.54, ghost1Size=0.105, ghost1Ring=0.0,
                        ghost2Amount=0.2, ghost2=(0.6, 0.35, 0.1), ghost2K=-0.25, ghost2Size=0.067, ghost2Ring=0.0)),
        # hot sparks: small discs cut down to slivers and triangles near the edges
        ("ghosts", dict(gate=1.24, gateFade=0.05, softness=0.2, chainCount=0.0, wipeStart=0.0, wipeRange=1.6, wipeAngle=-17.0, dirtAmount=0.0, shade=0.0,
                        ghost1Amount=0.8, ghost1=(1.0, 0.65, 0.25), ghost1K=-0.44, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost2Amount=0.9, ghost2=(1.0, 0.8, 0.5), ghost2K=-0.24, ghost2Size=0.014, ghost2Ring=0.0,
                        ghost3Amount=0.7, ghost3=(0.9, 0.95, 0.8), ghost3K=-0.186, ghost3Size=0.012, ghost3Ring=0.0,
                        ghost4Amount=0.5, ghost4=(1.0, 0.9, 0.6), ghost4K=0.3, ghost4Size=0.022, ghost4Ring=0.0)),
        # past the centre: blue disc, red dot, blue dots
        ("ghosts", dict(gate=1.06, gateFade=0.06, softness=0.3, chainCount=0.0,
                        ghost1Amount=0.3, ghost1=(0.3, 0.4, 1.0), ghost1K=0.27, ghost1Size=0.06, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=0.6,
                        ghost2Amount=0.3, ghost2=(0.3, 0.4, 1.0), ghost2K=0.1, ghost2Size=0.025, ghost2Ring=0.0,
                        ghost3Amount=1.0, ghost3=(0.4, 0.55, 1.0), ghost3K=-0.095, ghost3Size=0.012, ghost3Ring=0.0,
                        ghost4Amount=0.9, ghost4=(1.0, 0.4, 0.3), ghost4K=0.24, ghost4Size=0.012, ghost4Ring=0.0)),
        # orange oval and red crescent, facing each other, with a pale disc inside the crescent
        ("ghosts", dict(gate=1.06, gateFade=0.06, softness=0.2, ringWidth=0.12, chainCount=0.0, wipeStart=0.0, wipeRange=1.9, wipeAngle=-17.0,
                        ghost1Amount=0.4, ghost1=(1.0, 0.72, 0.35), ghost1K=0.4, ghost1Size=0.075, ghost1Ring=0.0,
                        ghost1Sampler="iris_clean.png", ghost1Tex=0.5,
                        ghost2Amount=0.8, ghost2=(1.0, 0.3, 0.2), ghost2K=0.48, ghost2Size=0.1, ghost2Ring=0.9,
                        ghost3Amount=0.18, ghost3=(0.7, 0.7, 0.75), ghost3K=0.48, ghost3Size=0.06, ghost3Ring=0.0)),
        # filled rainbow crescent, small rainbow dot (Rainbow.png has a hole: too big a ring at this size)
        ("ghosts", dict(gate=1.0, gateFade=0.15, softness=0.6, ringWidth=1.0, rimSpectrum=1.0, chainCount=0.0, dirtAmount=0.0, shade=0.0, wipeStart=0.0, wipeRange=2.0, wipeAngle=-17.0, tiltSpin=40.0,
                        ghost1Amount=0.5, ghost1=(1.0, 1.0, 1.0), ghost1K=1.55, ghost1Size=0.03, ghost1Ring=0.0,
                        ghost2Amount=0.6, ghost2=(1.0, 1.0, 1.0), ghost2K=0.665, ghost2Size=0.018, ghost2Ring=0.0)),
        # beyond the light: thin rainbow ring, orange spot, lilac sliver, faint pale disc
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.2, gateFade=0.15, softness=0.2, ringWidth=0.1, rimSpectrum=1.0, chainCount=0.0,
                        ghost1Amount=0.35, ghost1=(1.0, 0.6, 0.6), ghost1K=-1.22, ghost1Size=0.125, ghost1Ring=0.8,
                        ghost2Amount=0.8, ghost2=(1.0, 0.6, 0.2), ghost2K=-1.29, ghost2Size=0.015, ghost2Ring=0.0,
                        ghost3Amount=0.5, ghost3=(0.75, 0.7, 1.0), ghost3K=-1.23, ghost3Size=0.016, ghost3Ring=0.0,
                        ghost4Amount=0.1, ghost4=(0.35, 0.35, 0.35), ghost4K=-1.0, ghost4Size=0.13, ghost4Ring=0.0)),
        # big faint discs: giant soft blue one past the centre, pink and pale ones; the orange dot under the far rainbow
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=1.0, gateFade=0.2, softness=1.0, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.3,
                        ghost1Amount=0.3, ghost1=(0.2, 0.25, 0.55), ghost1K=0.96, ghost1Size=0.27, ghost1Ring=0.0,
                        ghost2Amount=0.15, ghost2=(0.4, 0.2, 0.25), ghost2K=0.6, ghost2Size=0.2, ghost2Ring=0.0,
                        ghost3Amount=0.12, ghost3=(0.3, 0.3, 0.3), ghost3K=-0.62, ghost3Size=0.13, ghost3Ring=0.0,
                        ghost4Amount=1.2, ghost4=(1.0, 0.5, 0.15), ghost4K=1.65, ghost4Size=0.012, ghost4Ring=0.0)),
        # middle of the crossing: big orange disc over the light with a visible edge, big lilac disc and its bright lens past the centre
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.45, gateX=1.0, gateFade=0.25, softness=0.15, chainCount=0.0, smudgeAmount=0.0, dirtAmount=0.0, shade=0.0,
                        ghost1Amount=0.2, ghost1=(0.6, 0.35, 0.18), ghost1K=-1.2, ghost1Size=0.75, ghost1Ring=0.0,
                        ghost2Amount=0.15, ghost2=(0.55, 0.55, 0.95), ghost2K=0.7, ghost2Size=0.1, ghost2Ring=0.0,
                        ghost3Amount=0.12, ghost3=(0.3, 0.25, 0.55), ghost3K=0.7, ghost3Size=0.33, ghost3Ring=0.0)),
        # three huge thin spectral rings around the frame in the middle of the crossing, each at its own speed, a faint fill inside; tiltSpin turns the dirt on them
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.55, gateX=1.0, gateFade=0.2, softness=0.02, ringWidth=0.012, rimSpectrum=0.8, chainCount=0.0, tiltSpin=12.0, dirtAmount=0.4,
                        ghost1Amount=0.5, ghost1=(1.0, 0.55, 0.25), ghost1K=-0.65, ghost1Size=1.06, ghost1Ring=0.97,
                        ghost2Amount=0.5, ghost2=(1.0, 0.55, 0.25), ghost2K=-0.5, ghost2Size=0.94, ghost2Ring=0.97,
                        ghost3Amount=0.6, ghost3=(1.0, 0.55, 0.25), ghost3K=-0.85, ghost3Size=1.14, ghost3Ring=0.97)),
    ],
    # the big dark ellipse is the signature: a dark ghost cutting the milky lift, so the core layers come after it
    "Sun Spray": [
        ("veil", dict(smudgeAmount=0.15, bloomAmount=0.0, liftAmount=0.17, rampIn=1.0, bloomReach=0.2, tint=(0.25, 0.42, 0.62), whiteHot=0.0)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.6, bloomSize=0.24, bloomAspect=1.8, bloomTail=0.4, centreGrowth=0.5, bloomReach=0.15,
                      liftAmount=0.0, tint=(0.2, 0.45, 0.85), whiteHot=0.0)),
        # dark ellipse, darkest at the bottom (shade)
        ("ghosts", dict(gate=0.75, gateX=1.0, gateFade=0.2, darken=0.8, aspect=1.72, softness=0.35, chainCount=0.0, dirtAmount=0.3, shade=0.5,
                        ghost1Amount=1.0, ghost1=(1.0, 1.0, 1.0), ghost1K=0.15, ghost1Size=0.42, ghost1Ring=0.0, ghost2Amount=0.0)),
        # deep blue inside it, only around the middle
        ("ghosts", dict(liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.6, liveSlide=0.6, gate=0.35, gateX=1.0, gateFade=0.3, aspect=1.72, softness=1.0, chainCount=0.0, dirtAmount=0.0, shade=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.35, ghost1=(0.1, 0.25, 0.6), ghost1K=0.15, ghost1Size=0.3, ghost1Ring=0.0, ghost2Amount=0.0)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.1, bloomSize=0.09, bloomAspect=1.8, bloomTail=0.6, centreGrowth=0.6, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.75, 0.88, 1.0))),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.65, glare=(0.45, 0.68, 1.0), glareSize=0.38, glareAspect=2.0, glareContrast=1.0, centreGrowth=0.3,
                      glareSampler=r"core_spray.png")),
        # thin blue line, on the far side before entry and after exit, with a short white dash sliding against the light
        ("streak", dict(smudgeAmount=0.0, reach=0.5, outsideNear=1.0, streakLength=2.0, lineAmount=0.5, line=(0.25, 0.4, 1.0), lineWidth=0.003,
                        bandAmount=0.08, band=(0.15, 0.25, 0.8), bandWidth=0.015, flicker=0.5, flickerScale=0.4,
                        ellipseAmount=0.7, ellipse=(1.0, 1.0, 1.0), ellipseK=0.7, ellipseLength=0.05, ellipseHeight=0.0035)),
        # small blue ghosts, leaning with the light: ovals in the middle, wiped down to flat slivers toward the edges
        ("ghosts", dict(gate=1.05, gateFade=0.15, aspect=1.4, tiltSpin=30.0, softness=0.5, ringWidth=0.3, chainCount=0.0, wipeStart=0.0, wipeRange=1.4, wipeAngle=90.0, wipeScreen=1.0,
                        ghost1Amount=0.7, ghost1=(0.25, 0.35, 1.0), ghost1K=1.0, ghost1Size=0.03, ghost1Ring=0.4,
                        ghost2Amount=0.9, ghost2=(0.35, 0.5, 1.0), ghost2K=1.85, ghost2Size=0.02, ghost2Ring=0.0,
                        ghost3Amount=0.0)),
        # top ghost: two crossing leaves, long and thin + short and fat, leaning opposite ways with the light; small and flat in the middle
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.1, levelY=0.167, aspect=5.0, tiltSpin=-85.0, sizeEdge=5.0, softness=1.0, chainCount=0.0, dirtAmount=0.3, smudgeAmount=0.0,
                        ghost1Amount=1.3, ghost1=(0.2, 0.35, 1.0), ghost1K=-2.2, ghost1Size=0.008, ghost1Ring=0.0, ghost2Amount=0.0)),
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.1, levelY=0.167, aspect=2.8, tiltSpin=130.0, sizeEdge=5.0, softness=1.0, chainCount=0.0, dirtAmount=0.3, smudgeAmount=0.0,
                        ghost1Amount=1.1, ghost1=(0.3, 0.45, 1.0), ghost1K=-2.2, ghost1Size=0.008, ghost1Ring=0.0, ghost2Amount=0.0)),
        # its white dot, only around centre frame
        ("ghosts", dict(gate=0.2, gateX=1.0, gateFade=0.2, levelY=0.167, aspect=1.3, tiltSpin=-85.0, sizeEdge=4.0, softness=0.6, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=1.0, ghost1=(0.85, 0.92, 1.0), ghost1K=-2.2, ghost1Size=0.018, ghost1Ring=0.0, ghost2Amount=0.0)),
    ],
    "Feather Fan": [
        ("veil", dict(smudgeAmount=0.15, bloomAmount=0.0, liftAmount=0.09, rampIn=0.25, bloomReach=0.2, tint=(0.12, 0.28, 0.8), whiteHot=0.0)),
        # faint hairlines over the whole frame
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.18, glare=(0.5, 0.65, 1.0), glareSize=1.8, glareAspect=1.0, glareContrast=1.0, centreGrowth=0.0,
                      glareSampler=r"core_hair.png")),
        # faint lit disc filling the frame while the light is near the sides, cut by the dark oval below
        ("ghosts", dict(gate=1.1, gateX=1.0, gateIn=0.45, gateFade=0.2, aspect=1.8, softness=0.5, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.4, ghost2Amount=0.0,
                        ghost1Amount=0.07, ghost1=(0.25, 0.4, 0.7), ghost1K=0.0, ghost1Size=1.4, ghost1Ring=0.0)),
        # huge dark oval around the light while it is near the sides: the rest of the frame stays faintly lit, streaked by the hairlines
        ("ghosts", dict(gate=1.3, gateX=1.0, gateIn=0.45, gateFade=0.25, darken=0.75, aspect=1.4, softness=0.15, levelY=0.46, chainCount=0.0, dirtAmount=0.2,
                        ghost1Amount=1.0, ghost1=(1.0, 1.0, 1.0), ghost1K=-0.3, ghost1Size=0.37, ghost1Ring=0.0, ghost2Amount=0.0)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.6, bloomSize=0.3, bloomAspect=1.3, bloomTail=0.4, centreGrowth=0.5, bloomReach=0.15,
                      liftAmount=0.0, tint=(0.2, 0.5, 1.0), whiteHot=0.0)),
        # big oval opposite the light: clean thin blue rim, faint fill
        ("ghosts", dict(gate=0.8, gateX=1.0, gateFade=0.25, aspect=2.1, sizeEdge=0.33, softness=0.06, ringWidth=0.05, rimSpectrum=0.15, chainCount=0.0, shade=0.3, shiftX=0.025, levelY=0.069,
                        dirtAmount=0.1, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.25, 0.35, 1.0), ghost1K=1.08, ghost1Size=0.21, ghost1Ring=0.7)),
        # second oval, higher and lagging, seen mostly by its fill; a soft pale smear inside it leans with the light
        ("ghosts", dict(gate=0.8, gateX=1.0, gateFade=0.25, aspect=2.2, sizeEdge=0.33, softness=0.15, ringWidth=0.06, rimSpectrum=0.3, chainCount=0.0, shade=0.3, shiftX=0.025, levelY=0.129,
                        dirtAmount=0.1, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.3, ghost1=(0.25, 0.35, 1.0), ghost1K=0.75, ghost1Size=0.195, ghost1Ring=0.55)),
        ("ghosts", dict(gate=1.1, gateFade=0.2, aspect=3.5, softness=1.0, tiltSpin=40.0, chainCount=0.0, shiftX=0.025, levelY=0.054, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.65, 0.8, 1.0), ghost1K=0.76, ghost1Size=0.012, ghost1Ring=0.0)),
        # small blue dome under the dash
        ("ghosts", dict(gate=0.55, gateX=1.0, gateFade=0.2, levelY=-0.3, aspect=2.2, chainCount=0.0, shiftX=0.025, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.9, ghost1=(0.15, 0.3, 1.0), ghost1K=0.85, ghost1Size=0.085, ghost1Ring=0.0, ghost1Tex=1.0,
                        ghost1Sampler=r"ghost_dome.png")),
        # teal dash with a white heart at the oval's centre
        ("ghosts", dict(gate=1.2, gateFade=0.1, aspect=5.0, softness=1.0, chainCount=0.0, shiftX=0.025, levelY=0.048, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.8, ghost1=(0.3, 0.9, 1.0), ghost1K=1.0, ghost1Size=0.016, ghost1Ring=0.0,
                        ghost2Amount=1.2, ghost2=(0.9, 0.95, 1.0), ghost2K=1.0, ghost2Size=0.008, ghost2Ring=0.0)),
        # hairline through the dash, across the whole oval
        ("ghosts", dict(gate=1.2, gateFade=0.1, aspect=260.0, softness=1.0, chainCount=0.0, shiftX=0.025, levelY=0.048, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.3, 0.5, 1.0), ghost1K=1.0, ghost1Size=0.0028, ghost1Ring=0.0)),
        # dim rainbow-rimmed bowl around the dash, a thin S at the sides
        ("ghosts", dict(gate=1.1, gateX=1.0, gateFade=0.15, levelY=0.048, aspect=2.2, tiltSpin=-55.0, softness=0.5, ringWidth=0.3, rimSpectrum=1.0, chainCount=0.0, shiftX=0.025, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.1, ghost1=(0.6, 0.75, 1.0), ghost1K=1.0, ghost1Size=0.06, ghost1Ring=0.6)),
        # fast caustic, two soft shapes melted together: a pale cap with a rainbow top edge, wide in the middle and small at the sides...
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.15, levelY=0.075, aspect=2.6, tiltSpin=-50.0, sizeEdge=-0.75, chainCount=0.0, shiftX=0.025, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.75, ghost1=(1.0, 1.0, 1.0), ghost1K=1.47, ghost1Size=0.04, ghost1Ring=0.0, ghost1Tex=1.0,
                        ghost1Sampler=r"ghost_cap.png")),
        # ...and a tail turning around the same point: short and straight down in the middle, long and nearly sideways by a third of the way out
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.15, levelY=0.075, tiltSpin=-155.0, sizeEdge=3.2, chainCount=0.0, shiftX=0.025, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(1.0, 1.0, 1.0), ghost1K=1.47, ghost1Size=0.09, ghost1Ring=0.0, ghost1Tex=1.0,
                        ghost1Sampler=r"ghost_tail.png")),
        # filled blue oval on the light's side
        ("ghosts", dict(gate=0.85, gateX=1.0, gateFade=0.25, aspect=2.4, softness=0.25, chainCount=0.0, dirtAmount=0.1, smudgeAmount=0.2, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.2, 0.45, 1.0), ghost1K=-0.64, ghost1Size=0.055, ghost1Ring=0.0)),
        # straight pale beam from the core down toward the ghosts, only around the middle
        ("ghosts", dict(gate=0.12, gateX=1.0, gateFade=0.16, aspect=14.0, tilt=-44.0, softness=1.0, chainCount=0.0, shiftX=0.19, levelY=-3.76, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.7, 0.82, 1.0), ghost1K=-0.8, ghost1Size=0.013, ghost1Ring=0.0)),
        # thin pink upright bar drifting slowly against the light, near the middle
        ("ghosts", dict(gate=0.35, gateX=1.0, gateFade=0.15, aspect=0.05, softness=1.0, chainCount=0.0, shiftX=0.025, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.3, ghost1=(1.0, 0.55, 0.7), ghost1K=0.28, ghost1Size=0.075, ghost1Ring=0.0)),
        # top corner wedge, only with the light a third to two thirds of the way out: a striped leaf and a white teardrop just under it
        ("ghosts", dict(gate=0.72, gateIn=0.45, gateX=1.0, gateFade=0.1, levelY=-1.3, tilt=45.0, mirrorSide=1.0, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.65, ghost1=(0.85, 0.92, 1.0), ghost1K=-1.45, ghost1Size=0.14, ghost1Ring=0.0, ghost1Tex=1.0,
                        ghost1Sampler=r"ghost_wedge.png")),
        ("ghosts", dict(gate=0.72, gateIn=0.45, gateX=1.0, gateFade=0.1, levelY=-0.24, aspect=2.4, tilt=-60.0, mirrorSide=1.0, softness=0.6, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.85, 0.92, 1.0), ghost1K=-1.54, ghost1Size=0.025, ghost1Ring=0.0)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.1, bloomSize=0.13, bloomAspect=1.25, bloomTail=0.6, centreGrowth=0.8, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.75, 0.87, 1.0))),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.65, glare=(0.4, 0.65, 1.0), glareSize=0.45, glareAspect=1.4, glareContrast=1.0, centreGrowth=0.3,
                      glareSampler=r"core_spray.png")),
        # the rake: a stroked disc between the light and the centre, cut by a copy on the light's far side (only the overlap shows): a fat lens in the
        # middle, its upper arc the fan above the light; a thin diagonal sliver at the sides, the core hiding its middle and leaving two feathers
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.1, aspect=2.17, wipeMirror=1.5, softness=0.15, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.8, ghost1=(0.85, 0.9, 1.0), ghost1K=-0.25, ghost1Size=0.3175, ghost1Ring=0.0, ghost1Tex=1.0,
                        ghost1Sampler=r"ghost_rake.png")),
        # frosted bars fixed on both side edges, the nearer one brighter
        ("edge", dict(peak=0.5, width=0.7, sideOnly=True, farEdge=0.5, glowAmount=2.5, glow=(0.4, 0.55, 0.85), glowSize=0.14, glowStretch=8.0,
                      glowSampler="smoke.png", glowTex=1.0,
                      glowDetailSampler=r"glare_round_fur.png",
                      glowDetail=0.8, glowDetailScale=2.0, glowScroll=2.0)),
        ("streak", dict(smudgeAmount=0.0, reach=0.5, streakLength=2.0, lineAmount=0.5, line=(0.25, 0.45, 1.0), lineWidth=0.003,
                        bandAmount=0.1, band=(0.15, 0.3, 0.9), bandWidth=0.015, flicker=0.5, flickerScale=0.4, ellipseAmount=0.0)),
    ],
    "Folded Iris": [
        ("veil", dict(sourceEdge=0.7, sourceFade=0.06, smudgeAmount=0.15, bloomAmount=0.0, liftAmount=0.05, rampIn=0.25, bloomReach=0.2, tint=(0.2, 0.45, 0.6), whiteHot=0.0)),
        # the crescent, the thin ring, the dark disc, the iris and its cusp are all one image folded through the light
        ("fold", dict(sourceEdge=0.7, sourceFade=0.06, smudgeAmount=0.3, flowAmount=1.0, foldRoundIn=0.0, foldRoundOut=0.0,   # always the fold, as when it was reviewed (the round-out came later, for Angenieux)
                      irisSampler=r"ghost_iris.png",
                      flowSampler=r"ghost_irisflow.png")),
        ("veil", dict(sourceEdge=0.7, sourceFade=0.06, smudgeAmount=0.0, bloomAmount=0.12, bloomSize=0.3, bloomAspect=1.0, bloomTail=0.4, centreGrowth=0.5, bloomReach=0.15,
                      liftAmount=0.0, tint=(0.2, 0.45, 1.0), whiteHot=0.0)),
        # violet blobs opposite the light, melting into a bottle shape in the middle; pink dot
        ("ghosts", dict(gate=0.15, gateX=1.0, gateFade=0.25, levelY=0.074, softness=0.25, chainCount=0.0, dirtAmount=0.3, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.75, ghost1=(0.15, 0.25, 0.95), ghost1K=1.7, ghost1Size=0.23, ghost1Ring=0.0)),
        ("ghosts", dict(gate=0.3, gateX=1.0, gateFade=0.6, softness=0.6, chainCount=0.0, dirtAmount=0.2, smudgeAmount=0.2,
                        ghost1Amount=0.45, ghost1=(0.2, 0.25, 0.95), ghost1K=0.62, ghost1Size=0.12, ghost1Ring=0.0,
                        ghost2Amount=0.4, ghost2=(1.0, 0.5, 0.7), ghost2K=0.85, ghost2Size=0.012, ghost2Ring=0.0)),
        # faint purple disc above the light, in the middle only
        ("ghosts", dict(gate=0.2, gateX=1.0, gateFade=0.1, softness=0.2, chainCount=0.0, dirtAmount=0.2, smudgeAmount=0.2, ghost2Amount=0.0,
                        ghost1Amount=0.3, ghost1=(0.3, 0.2, 0.6), ghost1K=-2.1, ghost1Size=0.13, ghost1Ring=0.0)),
        # near the side edge, on the light's side: a small comet beside the light at entry...
        ("ghosts", dict(sourceEdge=0.7, gate=1.0, gateIn=0.55, gateX=1.0, gateFade=0.1, levelY=2.64, riseX=-0.34, shiftX=0.726, mirrorSide=1.0, aspect=1.8, softness=0.7, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.8, ghost1=(0.8, 0.9, 1.0), ghost1K=-0.132, ghost1Size=0.012, ghost1Ring=0.0)),
        # ...rising and growing into a tall rainbow leaf as the light comes in
        ("ghosts", dict(gate=0.6, gateIn=0.27, gateX=1.0, gateFade=0.08, levelY=2.64, riseX=-0.34, shiftX=0.726, mirrorSide=1.0, aspect=0.36, tilt=15.0, sizeEdge=-1.73, softness=0.7, ringWidth=0.6, rimSpectrum=1.0, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.6, ghost1=(0.85, 0.9, 1.0), ghost1K=-0.132, ghost1Size=0.2, ghost1Ring=0.2)),
        # row of beads on the line from the light to the centre
        ("ghosts", dict(gate=0.68, gateX=1.0, gateFade=0.32, softness=0.5, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        chainCount=12.0, chainAmount=1.0, chainA=(0.1, 0.3, 1.0), chainB=(0.5, 0.7, 1.0), kMin=-0.9, kMax=-0.08, sizeMin=0.005, sizeMax=0.02, ringChance=0.0, seed=0.3)),
        ("veil", dict(sourceEdge=0.7, smudgeAmount=0.0, bloomAmount=1.1, bloomSize=0.1, bloomAspect=1.0, bloomTail=0.5, centreGrowth=0.8, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.7, 0.82, 1.0))),
        ("star", dict(sourceEdge=0.7, smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.45, glare=(0.5, 0.7, 1.0), glareSize=0.28, glareAspect=1.0, glareContrast=1.0, centreGrowth=0.3,
                      glareSampler=r"core_spray.png")),
    ],
    "Living Matter": [
        # the lens rim: an arc on the far side, seen long before the source shows and long after it...
        ("ghosts", dict(gate=0.7, gateX=1.0, gateFade=0.6, softness=0.08, ringWidth=0.09, shade=1.0, chainCount=0.0, dirtAmount=0.4, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.35, ghost1=(0.35, 0.6, 0.85), ghost1K=0.1, ghost1Size=0.83, ghost1Ring=1.0)),
        # ...and on both sides in the middle
        ("ghosts", dict(sourceEdge=0.75, sourceFade=0.06, gate=0.4, gateX=1.0, gateFade=0.3, softness=0.08, ringWidth=0.09, chainCount=0.0, dirtAmount=0.4, smudgeAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.6, ghost1=(0.35, 0.65, 0.9), ghost1K=0.1, ghost1Size=0.83, ghost1Ring=1.0)),
        # one image folded through the light: a white centre, milky blue around it, then the streaks and speckle. An egg pinched to a point at the light near the
        # sides, its streaks fanning from it, a round bloom ahead of the light in the middle: the matter goes through the core and comes back.
        # A 50 degree cone of rays runs through the core toward the corner, carrying the plectrum that melts into the rim
        ("fold", dict(sourceEdge=0.75, sourceFade=0.03, foldLinear=0.9, foldCubic=0.0, foldRoundIn=0.0, foldRoundOut=0.0, foldFarIn=2.0, foldFarOut=3.0, gainMax=1.2,
                      coreAmount=0.55, coreIn=0.0, coreOut=0.55, coreBase=0.42, coreTaper=0.9, coreSqueeze=1.7, coreGlow=(0.1, 0.25, 0.5), coreGlowOut=0.65, irisLoop=0.0,
                      irisAmount=0.6, irisSize=1.7, irisInner=0.3, irisSoft=0.15, irisBase=3.0, irisFall=2.5, irisFadeIn=0.45, irisFadeOut=0.85, irisFromLight=1.0, irisDesat=0.75, irisClip=0.81,
                      flowAmount=0.15, flowTravel=1.5, flowSpin=0.4,
                      rimAmount=0.0, darkAmount=0.0, fillAmount=0.0, ringAmount=0.0, ringLoop=0.0, ringInner=0.0, fringeAmount=0.0, smudgeAmount=0.0,
                      coneAmount=0.3, plecAmount=0.8, plecMatter=0.6, plecScale=4.0, plecFringe=0.3, plec=(0.95, 0.97, 1.0), matterAmount=0.2, matterDepth=0.6, matterFan=6.0, matterLen=0.3, diffractAmount=0.15, matter=(0.31, 0.435, 0.61), diffractNoise=0.5,
                      matterSampler=r"ghost_matter.png",
                      plecSampler=r"ghost_sparkle.png",
                      irisSampler=r"ghost_iris.png",
                      flowSampler=r"ghost_irisflow.png")),
        # small blue ring opposite the light, near the sides
        ("ghosts", dict(gate=0.72, gateIn=0.36, gateX=1.0, gateFade=0.08, softness=0.2, ringWidth=0.3, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.4, ghost1=(0.3, 0.45, 1.0), ghost1K=0.55, ghost1Size=0.035, ghost1Ring=0.8)),
        # small white spot racing around the bottom, in the middle only
        ("ghosts", dict(gate=0.2, gateX=1.0, gateFade=0.1, levelY=-0.25, softness=0.6, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=1.5, ghost1=(1.0, 1.0, 1.0), ghost1K=1.8, ghost1Size=0.012, ghost1Ring=0.0)),
        # the point of the comet at entry and exit
        ("veil", dict(sourceEdge=0.75, sourceFade=0.03, smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.07, bloomAspect=1.0, bloomTail=0.5, centreGrowth=0.5, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.9, 0.95, 1.0))),
    ],
    # Checked against the clip (58mm F2) over 0-20 s, the crossing at 0.5 s steps, disc and caustic zoomed at 8, 8.5, 11.5, 12.5 s (2026-11-02).
    # Light u 0.48 + 0.19 (t - 10), v 0.28 from the top: in at 7.4 s, out at 12.7 s, black before 6.6 s and after 13.6 s.
    # a huge white bloom over a blue-lit frame, a darker zone around it, a speckled ring about a frame height out centred on the light,
    # and the big blue disc mirrored through the centre (k 1) carrying a caustic star and a cyan dot
    "Swirl Halfring": [
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.3, bloomTail=0.6, centreGrowth=0.4, bloomReach=0.3,
                      liftAmount=0.6, rampIn=0.1, tint=(0.3, 0.5, 1.0), barrelShadow=0.3, barrelSize=0.6,
                      # dim blue lift from 0.8 s before entry, no hole
                      holeAmount=1.0, holeSize=0.01, holeAspect=1.0, holeLift=0.5, holeReach=0.3)),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.9, glare=(0.8, 0.9, 1.0), glareSize=1.0, glareContrast=1.0, centreGrowth=0.3,
                      glareSampler=r"core_fur.png")),
        # the core: a white dot
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.0, bloomSize=0.08, bloomTail=0.5, centreGrowth=0.5, bloomReach=0.05, liftAmount=0.0, tint=(0.9, 0.95, 1.0))),
        # the core foreshadowed: a burst of white leaking in at the side edge 0.6 s before the light (6.7 s), a beam across the edge
        ("edge", dict(smudgeAmount=0.0, peak=1.275, width=0.05, sideOnly=True, glowAmount=1.5, glow=(0.85, 0.95, 1.0), glowSize=0.2, glowStretch=0.5,
                      crescentAmount=0.0, bandAmount=0.0)),
        # a row of large dim blue discs lighting up one after another as the light comes near (5.4-6.6 s), gone once it is well in
        ("ghosts", dict(gate=2.0, gateIn=0.8, gateFade=0.15, gateX=1.0, softness=0.06, ringWidth=0.05, chainCount=0.0, dirtAmount=0.1, ghost2Amount=0.0,
                        ghost1Amount=0.18, ghost1=(0.25, 0.4, 1.0), ghost1K=-0.58, ghost1Size=0.65, ghost1Ring=0.5)),
        ("ghosts", dict(gate=1.8, gateIn=0.8, gateFade=0.15, gateX=1.0, softness=0.06, ringWidth=0.05, chainCount=0.0, dirtAmount=0.1, ghost2Amount=0.0,
                        ghost1Amount=0.18, ghost1=(0.25, 0.4, 1.0), ghost1K=-0.1, ghost1Size=0.65, ghost1Ring=0.5)),
        ("ghosts", dict(gate=1.6, gateIn=0.8, gateFade=0.15, gateX=1.0, softness=0.06, ringWidth=0.05, chainCount=0.0, dirtAmount=0.1, ghost2Amount=0.0,
                        ghost1Amount=0.18, ghost1=(0.25, 0.4, 1.0), ghost1K=0.37, ghost1Size=0.65, ghost1Ring=0.5)),
        # big blue disc with a thin bright rim and a fainter disc inside it, carried in and out by the frame edge
        ("ghosts", dict(gate=1.4, gateX=1.0, gateFade=0.2, softness=0.04, ringWidth=0.04, chainCount=0.0, dirtAmount=0.2,
                        ghost1Amount=0.7, ghost1=(0.3, 0.5, 1.0), ghost1K=1.0, ghost1Size=0.5, ghost1Ring=0.7,
                        ghost2Amount=0.2, ghost2=(0.4, 0.6, 1.0), ghost2K=1.05, ghost2Size=0.25, ghost2Ring=0.8)),
        # the white diamond on the disc's centre, morphing with the light's distance from the middle like a jellyfish: a thin streak,
        # a star whose outer point draws out into a tail, then near the edges a swallowtail eye with its cusp and tail toward the centre
        ("ghosts", dict(gate=1.4, gateX=1.0, gateFade=0.05, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        causticAmount=1.2, caustic=(0.9, 0.95, 1.0), causticK=1.0, causticSize=0.08, causticIn=0.55, causticOut=1.0, causticWobble=0.06)),
        # small ones: cyan dot beyond the diamond, a blue hook (k 0.32) and a blue dot on the light's side (k -0.48), seen from 5.4 s
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.15, softness=0.5, chainCount=0.0, dirtAmount=0.0, mirrorSide=1.0,
                        ghost1Amount=1.0, ghost1=(0.5, 0.9, 1.0), ghost1K=1.15, ghost1Size=0.008, ghost1Ring=0.0,
                        ghost2Amount=0.6, ghost2=(0.3, 0.5, 1.0), ghost2K=0.32, ghost2Size=0.025, ghost2Ring=0.0, ghost2Sampler=r"ghost_caustic_eye.png", ghost2Tex=1.0,
                        ghost3Amount=0.6, ghost3=(0.3, 0.5, 1.0), ghost3K=-0.48, ghost3Size=0.006, ghost3Ring=0.0)),
        # the large iris: a smooth white ring about a frame height out around the light, open on the far side and always facing the
        # frame centre, so it swings from ")" through "U" to "(" across the middle
        ("ghosts", dict(gate=0.85, gateX=1.0, gateFade=0.1, softness=0.6, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, shade=0.0, tilt=-90.0, tiltSpin=-82.0,
                        ghost1Amount=0.6, ghost1=(1.0, 0.97, 0.92), ghost1K=-1.0, ghost1Size=1.28, ghost1Ring=0.0,
                        ghost1Sampler=r"ghost_halfring.png", ghost1Tex=1.0, ghost2Amount=0.0)),
    ],
    # Checked against the clip (40mm T2.8) over 0-20 s, entry and exit at 0.6 s steps, the ghosts below the light zoomed at 7, 9-13 s (2026-11-02).
    # Light u 0.49 + 0.104 (t - 10), v 0.32 from the top: in at 5.3 s, out at 14.9 s, black before 3.9 s and after 16.5 s.
    # anamorphic: a long warm band at the light's height that pops in while the light is still outside and slides into it as it comes
    # in, a soft white core with long blue diagonal rays, a thin teal-blue streak, and below the light a blue oval ring with two dots,
    # a cyan band and thin vertical lines, all mirrored
    "Cream Band": [
        # squeezed core (anamorphic): a wide warm-white bloom over a fine fur
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.4, bloomSize=0.08, bloomAspect=2.3, bloomTail=0.5, centreGrowth=0.4, bloomReach=0.05,
                      liftAmount=0.0, tint=(1.0, 0.97, 0.92))),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.35, bloomSize=0.4, bloomAspect=1.6, bloomTail=0.5, centreGrowth=0.2, bloomReach=0.1,
                      liftAmount=0.06, rampIn=0.5, tint=(0.35, 0.45, 0.8), whiteHot=0.0)),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, glareAmount=0.6, glare=(0.6, 0.7, 1.0), glareSize=0.4, glareAspect=2.2, glareContrast=1.0,
                      glareSampler=r"core_fur.png")),
        ("star", dict(smudgeAmount=0.0, spikes=2.0, spikeAngle=90.0, spikeLength=0.35, spikeWidth=0.002, unevenness=0.0, spikeAmount=0.25, spike=(0.75, 0.85, 1.0))),
        # the two blue wing pairs (squeezed ovals drawn as double lines) sliding slowly across the core along their axes, in opposite
        # directions: the 22 degree pair down-left of the core with the light on the left, up-right on the right; the 40 degree pair the other way
        ("ghosts", dict(gate=1.1, gateX=1.0, gateFade=0.1, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        ovalAmount=0.85, oval=(0.35, 0.45, 1.0), ovalAngle=22.0, ovalSlide=0.55, ovalLength=0.45, ovalWidth=0.012, ovalWidthMid=0.01, ovalLine=0.004)),
        ("ghosts", dict(gate=1.1, gateX=1.0, gateFade=0.1, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        ovalAmount=0.75, oval=(0.35, 0.45, 1.0), ovalAngle=40.0, ovalSlide=-0.38, ovalLength=0.3, ovalWidth=0.011, ovalWidthMid=0.01, ovalLine=0.004)),
        ("streak", dict(smudgeAmount=0.0, reach=0.1, streakLength=3.0, lineAmount=0.45, line=(0.3, 0.65, 1.0), lineWidth=0.003, lines=2.0, lineSpacing=0.006,
                        bandAmount=0.12, band=(0.2, 0.35, 0.9), bandWidth=0.02, flicker=0.4, flickerScale=0.3)),
        # the band: its light-side end stays about 0.62 frame heights from the centre while its far end retracts toward it, so it
        # shrinks into a small dash ahead of the light and is gone at 7.1 s (centre k 0.91 pushed 1.245 to the light's side, size
        # zero at gate distance 0.6); pops in at 3.9 s, back at 14.2 s growing, gone at 16.6 s. ghost_mottleband with live clumps
        ("ghosts", dict(gate=1.32, gateIn=0.62, gateX=1.0, gateFade=0.04, mirrorSide=1.0, shiftX=1.245, levelY=1.0, aspect=10.0, sizeZero=0.6, softness=1.0,
                        chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.6, ghost1=(1.0, 1.0, 1.0), ghost1K=0.91, ghost1Size=0.046, ghost1Ring=0.0,
                        ghost1Sampler=r"ghost_mottleband.png", ghost1Tex=1.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.3, liveSlide=0.25,
                        ghost2Amount=0.0, ghost2=(0.45, 0.6, 1.0), ghost2K=0.91, ghost2Size=0.05, ghost2Ring=0.0)),
        # blue oval ring below the light with two small dots inside it
        ("ghosts", dict(gate=0.85, gateX=1.0, gateFade=0.2, aspect=1.8, softness=0.12, ringWidth=0.12, chainCount=0.0, dirtAmount=0.3,
                        ghost1Amount=0.45, ghost1=(0.3, 0.45, 1.0), ghost1K=0.62, ghost1Size=0.11, ghost1Ring=0.8,
                        ghost2Amount=1.2, ghost2=(0.8, 0.9, 1.0), ghost2K=0.6, ghost2Size=0.004, ghost2Ring=0.0,
                        ghost3Amount=1.0, ghost3=(0.8, 0.9, 1.0), ghost3K=0.66, ghost3Size=0.004, ghost3Ring=0.0)),
        # cyan band across the ring's lower half, sliding out of it toward the sides
        ("ghosts", dict(gate=0.85, gateX=1.0, gateFade=0.2, aspect=10.0, softness=1.0, chainCount=0.0, dirtAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.5, ghost1=(0.3, 0.8, 0.95), ghost1K=0.92, ghost1Size=0.03, ghost1Ring=0.0)),
        # thin vertical lines in the ring
        ("ghosts", dict(gate=0.85, gateX=1.0, gateFade=0.2, aspect=0.05, softness=1.0, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=0.6, ghost1=(0.7, 0.85, 1.0), ghost1K=0.72, ghost1Size=0.12, ghost1Ring=0.0,
                        ghost2Amount=0.35, ghost2=(0.6, 0.75, 1.0), ghost2K=0.52, ghost2Size=0.09, ghost2Ring=0.0)),
        # the little cluster on the streak between the light and the centre: white dash, cyan dot with a pale disc beside it (half way
        # down to the light's height), flat teal capsule, and a small vertical cyan sliver nearer the centre
        ("ghosts", dict(gate=1.2, gateIn=0.25, gateX=1.0, gateFade=0.15, aspect=4.0, levelY=0.9, softness=0.5, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=1.0, ghost1=(1.0, 1.0, 1.0), ghost1K=-0.4, ghost1Size=0.005, ghost1Ring=0.0,
                        ghost2Amount=0.0)),
        ("ghosts", dict(gate=1.2, gateIn=0.25, gateX=1.0, gateFade=0.15, aspect=1.0, levelY=0.5, softness=0.3, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=0.9, ghost1=(0.3, 0.9, 0.95), ghost1K=-0.36, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost2Amount=0.35, ghost2=(0.6, 0.8, 1.0), ghost2K=-0.4, ghost2Size=0.011, ghost2Ring=0.0)),
        ("ghosts", dict(gate=1.2, gateIn=0.25, gateX=1.0, gateFade=0.15, aspect=8.0, levelY=0.7, softness=0.7, chainCount=0.0, dirtAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.7, ghost1=(0.35, 0.9, 0.75), ghost1K=-0.27, ghost1Size=0.01, ghost1Ring=0.0)),
        ("ghosts", dict(gate=1.2, gateIn=0.25, gateX=1.0, gateFade=0.15, aspect=0.25, levelY=0.5, softness=0.6, chainCount=0.0, dirtAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.8, ghost1=(0.4, 0.9, 1.0), ghost1K=-0.13, ghost1Size=0.025, ghost1Ring=0.0)),
        # flat lozenges on the streak on the far side: a pale blue one and a smaller teal one, and a faint dark-blue flat band above
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.2, aspect=4.0, levelY=0.85, softness=0.8, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=0.35, ghost1=(0.35, 0.6, 1.0), ghost1K=0.68, ghost1Size=0.025, ghost1Ring=0.0,
                        ghost2Amount=0.5, ghost2=(0.3, 0.85, 0.8), ghost2K=0.3, ghost2Size=0.014, ghost2Ring=0.0)),
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.2, aspect=6.0, levelY=1.0, riseX=0.3, softness=1.0, chainCount=0.0, dirtAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.2, ghost1=(0.15, 0.25, 0.8), ghost1K=1.5, ghost1Size=0.05, ghost1Ring=0.0)),
    ],
    # Checked against the clip (24mm T4) over 0-20 s at 1 s steps, the crossing zoomed at 7-14.5 s, small ghosts at 3x (2026-11-03).
    # Light u 0.5 + 0.12 (t - 11), v 0.3 from the top: in at 6.8 s, out at 15.2 s.
    # a sharp white star on stacked violet-blue streak fragments, inside a teal-lit oval vignette whose corners stay dark, its cream
    # rim brightest at the edge nearest the light; a white glint on the bottom edge under the light; a one-sided violet pair sliding
    # through the core; a tilted blue petal above, a flat blue lozenge, and a violet-blue smear lower left in the middle
    "Corner Handles": [
        # the lens barrel's blurry handles in the corners, each lighting up in turn as the light crosses, with matter sliding over them
        # (drawn for the light on the right: near side first, top then bottom, then the far bottom corner, gone again right at the middle
        # so nothing pops when the light crosses it)
        ("ghosts", dict(gate=0.88, gateIn=0.55, gateX=1.0, gateFade=0.12, mirrorSide=1.0, shiftX=1.08, shiftY=0.43, aspect=2.6, tilt=-35.0, softness=1.0,
                        chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0, ghost1Amount=0.22, ghost1=(0.75, 0.82, 0.95), ghost1K=0.0, ghost1Size=0.2, ghost1Ring=0.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.25, liveSlide=0.8)),
        ("ghosts", dict(gate=0.68, gateIn=0.3, gateX=1.0, gateFade=0.12, mirrorSide=1.0, shiftX=1.05, shiftY=-0.43, aspect=2.6, tilt=35.0, softness=1.0,
                        chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0, ghost1Amount=0.2, ghost1=(0.75, 0.82, 0.95), ghost1K=0.0, ghost1Size=0.2, ghost1Ring=0.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.25, liveSlide=0.8)),
        ("ghosts", dict(gate=0.4, gateIn=0.15, gateX=1.0, gateFade=0.13, mirrorSide=1.0, shiftX=-1.05, shiftY=-0.43, aspect=2.6, tilt=-35.0, softness=1.0,
                        chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0, ghost1Amount=0.17, ghost1=(0.75, 0.82, 0.95), ghost1K=0.0, ghost1Size=0.2, ghost1Ring=0.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.5, liveScale=0.25, liveSlide=0.8)),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.2, bloomSize=0.05, bloomAspect=1.0, bloomTail=0.4, centreGrowth=0.3, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.95, 0.97, 1.0))),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.4, bloomSize=0.3, bloomAspect=1.0, bloomTail=0.5, centreGrowth=0.2, bloomReach=0.05,
                      liftAmount=0.0, tint=(0.35, 0.5, 1.0), whiteHot=0.0)),
        # an anamorphic star: broad soft beams squeezed sideways, turning slowly and growing toward the middle
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, centreGrowth=0.6, glareAmount=0.9, glare=(0.85, 0.9, 1.0), glareSize=0.32, glareAspect=1.7,
                      glareContrast=1.0, glareSpin=25.0, glareSampler=r"core_beams.png")),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, centreGrowth=0.6, glareAmount=0.4, glare=(0.7, 0.8, 1.0), glareSize=0.25, glareAspect=1.7,
                      glareContrast=1.0, glareSpin=-15.0, glareSampler=r"core_fur.png")),
        # the streak: a faint thin violet line under a dozen small squeezed blue-violet ovals, each at its own k so they slide
        # at their own speeds (parallax)
        ("streak", dict(smudgeAmount=0.0, reach=0.4, outsideNear=0.6, streakLength=3.0, lineAmount=0.6, line=(0.5, 0.45, 1.0), lineWidth=0.002, lines=1.0,
                        bandAmount=0.05, band=(0.35, 0.3, 0.9), bandWidth=0.012, flicker=0.6, flickerScale=0.2)),
        ("ghosts", dict(gate=1.3, gateX=1.0, gateFade=0.15, aspect=11.0, levelY=0.94, softness=0.6, ringWidth=0.35, chainCount=12.0, dirtAmount=0.0,
                        ghost1Amount=0.0, ghost2Amount=0.0, chainAmount=0.9, chainA=(0.45, 0.4, 1.0), chainB=(0.3, 0.45, 1.0),
                        kMin=-1.6, kMax=1.5, sizeMin=0.006, sizeMax=0.012, ringChance=0.4, seed=11.0)),
        # the side handle: a soft cream glow along the side edge nearest the light, no hard rim
        ("edge", dict(smudgeAmount=0.0, peak=0.65, width=0.25, sideOnly=True, glowAmount=0.35, glow=(0.95, 0.9, 0.8), glowSize=0.12, glowStretch=3.0,
                      glowSampler="smoke.png", glowTex=0.5, crescentAmount=0.0, bandAmount=0.0)),
        # white glint on the bottom edge under the light, blurred sideways
        ("ghosts", dict(gate=1.15, gateX=1.0, gateFade=0.15, aspect=3.0, shiftY=-0.67, softness=1.0, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=1.0, ghost1=(0.9, 0.95, 1.0), ghost1K=-1.0, ghost1Size=0.045, ghost1Ring=0.0)),
        # the violet pair: two long thin single lines at 27 and 35 degrees crossing in the core with the light at x -0.5, down-left of
        # it on the way in, up-right by -0.3; only on the left half
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.1, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        ovalAmount=1.3, oval=(0.6, 0.45, 1.0), ovalAngle=27.0, ovalSlide=1.2, ovalFrom=-0.5, ovalXMin=-1.0, ovalXMax=-0.12,
                        ovalLength=0.38, ovalWidth=0.0, ovalWidthMid=0.0, ovalLine=0.004)),
        ("ghosts", dict(gate=2.0, gateX=1.0, gateFade=0.1, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0, ghost1Amount=0.0, ghost2Amount=0.0,
                        ovalAmount=1.1, oval=(0.55, 0.45, 1.0), ovalAngle=35.0, ovalSlide=1.0, ovalFrom=-0.5, ovalXMin=-1.0, ovalXMax=-0.12,
                        ovalLength=0.32, ovalWidth=0.0, ovalWidthMid=0.0, ovalLine=0.0035)),
        # tilted blue petal above the core: x 0.21 + 0.55 x_light, rising toward the top as the light reaches the middle
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.15, aspect=0.35, tilt=-25.0, shiftX=0.21, shiftY=0.29, riseX=-0.15, softness=0.5, chainCount=0.0, dirtAmount=0.0,
                        ghost2Amount=0.0, ghost1Amount=0.5, ghost1=(0.3, 0.4, 1.0), ghost1K=-0.55, ghost1Size=0.09, ghost1Ring=0.0)),
        # flat blue lozenge right of the core, and two violet dots at the far end of the streak
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.15, aspect=3.0, levelY=0.74, softness=0.6, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=0.6, ghost1=(0.25, 0.35, 1.0), ghost1K=0.54, ghost1Size=0.02, ghost1Ring=0.0,
                        ghost2Amount=0.9, ghost2=(0.7, 0.55, 1.0), ghost2K=3.3, ghost2Size=0.005, ghost2Ring=0.0,
                        ghost3Amount=0.8, ghost3=(0.7, 0.55, 1.0), ghost3K=3.6, ghost3Size=0.005, ghost3Ring=0.0)),
        # flat two-tone lozenge below the streak, blue under cream
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.15, aspect=10.0, levelY=0.6, softness=0.8, chainCount=0.0, dirtAmount=0.2,
                        ghost1Amount=0.25, ghost1=(0.3, 0.5, 0.9), ghost1K=0.4, ghost1Size=0.03, ghost1Ring=0.0,
                        ghost2Amount=0.15, ghost2=(0.85, 0.85, 0.6), ghost2K=0.45, ghost2Size=0.025, ghost2Ring=0.0)),
        # violet-blue smear lower left while the light is in the middle
        ("ghosts", dict(gate=0.45, gateX=1.0, gateFade=0.15, aspect=5.0, tilt=10.0, shiftX=-0.8, softness=1.0, chainCount=0.0, dirtAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.35, ghost1=(0.35, 0.3, 1.0), ghost1K=0.3, ghost1Size=0.05, ghost1Ring=0.0)),
        # small tilted pink-violet dash and two blue dots just below the streak between the light and the centre
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.15, shiftY=-0.07, softness=0.5, chainCount=0.0, dirtAmount=0.0,
                        ghost1Amount=0.8, ghost1=(0.75, 0.45, 1.0), ghost1K=-0.62, ghost1Size=0.008, ghost1Ring=0.0,
                        ghost2Amount=0.7, ghost2=(0.3, 0.4, 1.0), ghost2K=-0.2, ghost2Size=0.007, ghost2Ring=0.0,
                        ghost3Amount=0.6, ghost3=(0.3, 0.4, 1.0), ghost3K=-0.27, ghost3Size=0.006, ghost3Ring=0.0)),
    ],
    # Checked against the clip (24mm T2.9) over 0-20 s at 1 s steps, the burst zoomed at 6-15 s (2026-11-03).
    # Light u 0.5 + 0.09 (t - 10), v 0.3 from the top: in at 4.5 s, out at 15.6 s.
    # a blue-white core in a dense burst of fine iridescent rays fanning away from the frame centre (all around in the middle), a thin
    # rainbow arc crossing it, a violet rainbow-rimmed ring beside it, a chain of small blue / pink ghosts toward the bottom, a faint
    # big round hood edge and a pale glow on the side edge near the exit
    "Seagull Wedge": [
        ("veil", dict(smudgeAmount=0.0, bloomAmount=1.3, bloomSize=0.07, bloomAspect=1.0, bloomTail=0.5, centreGrowth=0.4, bloomReach=0.05,
                      liftAmount=0.04, rampIn=0.5, tint=(0.75, 0.88, 1.0))),
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.35, bloomSize=0.3, bloomTail=0.5, centreGrowth=0.3, bloomReach=0.05, liftAmount=0.0, tint=(0.3, 0.5, 1.0), whiteHot=0.0)),
        # the fold: a 30 degree cone of rays on lines through the light, sucked into the core and released on the far side, and a thin
        # rainbow ring whose loop hangs from the light, pinches into a seagull at the core (a = R at 8 and 12 s) and is gone by the middle;
        # the burst itself is the one-sided spray below
        ("fold", dict(smudgeAmount=0.0, foldLinear=1.5, foldCubic=0.0, foldRoundIn=0.0, foldRoundOut=0.0, foldFarIn=5.0, foldFarOut=6.0, gainMax=1.5,
                      irisAmount=0.0, rimAmount=0.0, darkAmount=0.0, fillAmount=0.0,
                      ringAmount=0.9, ringLoop=1.0, ringRadius=0.7, ringWidth=0.01, ringDesat=0.2, ringFadeIn=2.0, ringFadeOut=3.0, ringOuterOff=0.42, ringOuterFade=0.25, ringReach=0.3,
                      ringLoopMin=0.45, ringLoopSoft=0.35, ringLoopFade=0.0, ringLoopWidth=1.0, ringFar=1.0, ringRagged=0.004, ringBurn=0.0, ringInner=0.0, fringeAmount=0.0,
                      coneAmount=0.7, cone=(0.85, 0.92, 1.0), coneHalf=0.26, coneSoft=0.08, coneArm=0.4, coneRays=120.0, coneDash=10.0, coneTravel=1.5, coneFall=150.0,
                      coneFadeIn=0.2, coneFadeOut=0.55, coneRim=0.95,
                      irisSampler=r"ghost_iris.png", flowSampler=r"ghost_irisflow.png")),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, centreGrowth=0.0, sprayAmount=3.5, spray=(0.85, 0.9, 1.0), sprayLength=0.09, sprayDensity=200.0,
                      sprayArc=160.0, sprayArcMid=260.0, sprayWipeRadius=0.0, spraySpectrum=0.65)),
        # (the burst's rays stay put on screen and are revealed by a wedge wipe from the core, a slice toward the centre: 160 degrees of them at the sides, 260 in the
        # middle; a rainbow across every ray)
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, centreGrowth=0.4, glareAmount=0.2, glare=(0.7, 0.8, 1.0), glareSize=0.22, glareContrast=1.0,
                      glareSampler=r"core_fur.png")),
        # large faint red discs on the ghost line, barely visible but they colour the frame in the middle (red channel at 10 s): two
        # overlapping discs below the light, and a wide faint ring around the core
        ("ghosts", dict(gate=1.0, gateX=1.0, gateFade=0.3, softness=0.35, ringWidth=0.3, chainCount=0.0, dirtAmount=0.4,
                        ghost1Amount=0.09, ghost1=(0.9, 0.3, 0.45), ghost1K=0.92, ghost1Size=0.24, ghost1Ring=0.35,
                        ghost2Amount=0.08, ghost2=(0.8, 0.3, 0.6), ghost2K=2.3, ghost2Size=0.22, ghost2Ring=0.35,
                        ghost3Amount=0.06, ghost3=(0.85, 0.35, 0.5), ghost3K=1.6, ghost3Size=0.18, ghost3Ring=0.4,
                        ghost4Amount=0.05, ghost4=(0.8, 0.4, 0.6), ghost4K=-1.0, ghost4Size=0.31, ghost4Ring=0.8)),
        # small ghosts on the line through the centre: blue dot, pink blob, blue dot, an orange-pink halo near the bottom, and a few pink / orange specks
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.15, softness=0.5, chainCount=4.0, dirtAmount=0.2,
                        ghost1Amount=0.8, ghost1=(0.4, 0.6, 1.0), ghost1K=0.25, ghost1Size=0.006, ghost1Ring=0.0,
                        ghost2Amount=0.5, ghost2=(1.0, 0.55, 0.6), ghost2K=0.6, ghost2Size=0.012, ghost2Ring=0.0,
                        ghost3Amount=0.6, ghost3=(0.4, 0.6, 1.0), ghost3K=1.1, ghost3Size=0.008, ghost3Ring=0.0,
                        ghost4Amount=0.35, ghost4=(1.0, 0.6, 0.55), ghost4K=2.2, ghost4Size=0.04, ghost4Ring=0.6,
                        chainAmount=0.5, chainA=(1.0, 0.55, 0.5), chainB=(1.0, 0.7, 0.4), kMin=0.3, kMax=1.6, sizeMin=0.003, sizeMax=0.007, seed=5.0)),
        # the hood: a faint big round edge in the lift
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.2, softness=0.25, ringWidth=0.12, chainCount=0.0, dirtAmount=0.4, ghost2Amount=0.0,
                        ghost1Amount=0.08, ghost1=(0.5, 0.65, 0.85), ghost1K=0.0, ghost1Size=1.05, ghost1Ring=1.0)),
        ("edge", dict(smudgeAmount=0.0, peak=0.9, width=0.12, sideOnly=True, glowAmount=0.5, glow=(0.85, 0.9, 1.0), glowSize=0.12, glowStretch=3.0,
                      glowSampler="smoke.png", glowTex=0.5, crescentAmount=0.0, bandAmount=0.0)),
    ],
    # Checked against the clip (40mm T4) over 0-20 s at 1 s steps, the streak and ghosts zoomed at 5, 8, 10, 12.5 s (2026-11-03).
    # Light u 0.5 + 0.12 (t - 10), v 0.3 from the top: in at 5.8 s, out at 14.2 s; the streak lives from 2.5 s to 18 s.
    # a huge soft white core with fine rays and a strong blue-grey lift, a streak of stacked white dashes and flat lilac pills sliding
    # at their own speeds, and on the ghost line a teal four-point sparkle on a soft blue disc, ringed by rainbow speckles
    "Rainbow Rings": [
        # wide soft white bloom that lingers while the light is just outside the frame, over a blue-grey lift
        ("veil", dict(smudgeAmount=0.0, bloomAmount=0.9, bloomSize=0.1, bloomAspect=1.3, bloomTail=0.8, centreGrowth=0.6, bloomReach=0.3,
                      liftAmount=0.25, rampIn=0.6, tint=(0.6, 0.78, 1.0))),
        ("star", dict(smudgeAmount=0.0, spikeAmount=0.0, centreGrowth=0.4, glareAmount=0.25, glare=(0.85, 0.92, 1.0), glareSize=0.75, glareAspect=1.2, glareContrast=1.0,
                      glareSampler=r"core_fur.png")),
        # a few long faint rays a little off the horizontal, yellow-green
        ("star", dict(smudgeAmount=0.0, spikes=4.0, spikeAngle=8.0, spikeLength=0.6, spikeWidth=0.002, unevenness=0.6, spikeAmount=0.12, spike=(0.9, 1.0, 0.8), centreGrowth=0.3)),
        # the streak: a bright thick white line of three stacked lines, white dashes with warm tips in two rows, each at its own k
        ("streak", dict(smudgeAmount=0.0, reach=0.7, outsideNear=0.5, streakLength=3.0, lineAmount=0.9, line=(0.92, 0.92, 1.0), lineWidth=0.0025, lines=3.0, lineSpacing=0.004,
                        bandAmount=0.08, band=(0.5, 0.55, 0.9), bandWidth=0.015, flicker=0.6, flickerScale=0.25)),
        ("segments", dict(smudgeAmount=0.0, reach=0.7, streakLength=3.0, lineAmount=0.0, segAmount=2.0, seg=(0.95, 0.95, 1.0), tip=(1.0, 0.75, 0.5), tipSpectrum=0.0,
                          segments=14.0, segLength=0.08, segWidth=0.004, kMin=-1.8, kMax=1.8, stack=0.015, seed=9.0, coreGap=0.15, coreGapAmount=0.7)),
        # flat lilac pills on the line and just below it, and tiny round beads with rainbow edges
        ("ghosts", dict(gate=1.6, gateX=1.0, gateFade=0.3, aspect=10.0, levelY=0.92, shiftY=-0.012, softness=0.7, chainCount=10.0, dirtAmount=0.0,
                        ghost1Amount=0.0, ghost2Amount=0.0, chainAmount=1.0, chainA=(0.8, 0.72, 1.0), chainB=(0.6, 0.65, 1.0),
                        kMin=-1.7, kMax=1.7, sizeMin=0.008, sizeMax=0.02, ringChance=0.0, seed=13.0)),
        ("ghosts", dict(gate=1.6, gateX=1.0, gateFade=0.3, aspect=2.5, levelY=1.0, softness=0.4, rimSpectrum=0.8, ringWidth=0.6, chainCount=8.0, dirtAmount=0.0,
                        ghost1Amount=0.0, ghost2Amount=0.0, chainAmount=1.4, chainA=(1.0, 1.0, 1.0), chainB=(0.95, 0.95, 1.0),
                        kMin=-0.7, kMax=-0.1, sizeMin=0.003, sizeMax=0.005, ringChance=0.0, seed=21.0)),
        # the big soft cyan-blue capsule just above the line on the far side (k 0.4), and the rainbow smear on the near side at entry / exit
        ("ghosts", dict(gate=1.6, gateX=1.0, gateFade=0.3, aspect=6.0, levelY=1.0, shiftY=0.012, softness=0.8, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=1.4, ghost1=(0.45, 0.75, 1.0), ghost1K=0.4, ghost1Size=0.035, ghost1Ring=0.0,
                        ghost2Amount=0.5, ghost2=(1.0, 0.6, 0.25), ghost2K=-0.6, ghost2Size=0.035, ghost2Ring=0.0,
                        ghost3Amount=0.5, ghost3=(0.3, 0.45, 1.0), ghost3K=-0.72, ghost3Size=0.04, ghost3Ring=0.0)),
        # short soft white dashes tilted around the core, and a small green dot above it
        ("ghosts", dict(gate=1.3, gateX=1.0, gateFade=0.2, aspect=3.5, tilt=-40.0, softness=0.8, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.45, ghost1=(0.95, 0.95, 1.0), ghost1K=-0.88, ghost1Size=0.014, ghost1Ring=0.0,
                        ghost2Amount=0.4, ghost2=(0.95, 0.95, 1.0), ghost2K=-0.82, ghost2Size=0.012, ghost2Ring=0.0,
                        ghost3Amount=0.8, ghost3=(0.5, 1.0, 0.45), ghost3K=-1.25, ghost3Size=0.006, ghost3Ring=0.0)),
        # the ghost line: pale orange blob k 0.6, a cyan jellyfish k 0.93 morphing as it slides through the blue disc below, orange pill k 1.5
        ("ghosts", dict(gate=1.2, gateX=1.0, gateFade=0.2, softness=0.6, chainCount=0.0, dirtAmount=0.2,
                        ghost1Amount=0.5, ghost1=(1.0, 0.75, 0.55), ghost1K=0.6, ghost1Size=0.015, ghost1Ring=0.0,
                        ghost2Amount=0.0,
                        causticAmount=1.3, caustic=(0.4, 1.0, 0.9), causticK=0.93, causticSize=0.02, causticIn=0.0, causticOut=1.0, causticWobble=0.08,
                        ghost3Amount=0.9, ghost3=(1.0, 0.55, 0.2), ghost3K=1.5, ghost3Size=0.012, ghost3Ring=0.0)),
        # the large soft blue disc the jellyfish slides through (its own k), away from the middle only
        ("ghosts", dict(gate=1.2, gateIn=0.3, gateX=1.0, gateFade=0.15, aspect=1.3, tilt=-20.0, softness=0.6, chainCount=0.0, dirtAmount=0.3, ghost2Amount=0.0,
                        ghost1Amount=0.45, ghost1=(0.25, 0.45, 1.0), ghost1K=0.84, ghost1Size=0.1, ghost1Ring=0.0)),
        # a large anamorphic rainbow ring round k 0.27: touching every border of the frame as the core comes in, shrinking toward the
        # core with the light's distance (sizeZero), almost invisible on the core's side and bright on the opposite side (shade); off in the middle
        ("ghosts", dict(gate=1.3, gateIn=0.35, gateX=1.0, gateFade=0.15, aspect=2.39, softness=0.6, shade=1.0, sizeZero=0.001, chainCount=0.0, dirtAmount=0.3, smudgeAmount=0.0, ghost2Amount=0.0,
                        ghost1Amount=0.18, ghost1=(1.0, 1.0, 1.0), ghost1K=0.27, ghost1Size=0.68, ghost1Ring=0.0,
                        ghost1Sampler=r"rainbow_rays.png", ghost1Tex=1.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.8, liveScale=1.2, liveSlide=1.0)),
        # soft iris rainbow, barely visible, spread wide and sliding across the frame the whole time the core shows; both rainbow
        # rings carry ghost_matter sliding over them (live) so their matter keeps moving
        ("ghosts", dict(gate=1.3, gateX=1.0, gateFade=0.3, softness=1.0, chainCount=0.0, dirtAmount=0.3, smudgeAmount=0.0,
                        ghost1Amount=0.045, ghost1=(1.0, 1.0, 1.0), ghost1K=0.45, ghost1Size=1.3, ghost1Ring=0.0,
                        ghost1Sampler=r"rainbow_rays.png", ghost1Tex=1.0,
                        ghost2Amount=0.035, ghost2=(1.0, 1.0, 1.0), ghost2K=-0.35, ghost2Size=1.0, ghost2Ring=0.0,
                        ghost2Sampler=r"rainbow_rays.png", ghost2Tex=1.0,
                        liveSampler=r"ghost_matter.png", liveAmount=0.8, liveScale=1.2, liveSlide=1.0)),
        # near the middle: long silver flat discs at different heights travelling fast across the core
        ("ghosts", dict(gate=0.45, gateX=1.0, gateFade=0.2, aspect=30.0, levelY=1.0, shiftY=0.025, softness=0.8, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.5, ghost1=(0.85, 0.85, 1.0), ghost1K=-1.7, ghost1Size=0.009, ghost1Ring=0.0,
                        ghost2Amount=0.4, ghost2=(0.8, 0.82, 1.0), ghost2K=1.9, ghost2Size=0.011, ghost2Ring=0.0)),
        ("ghosts", dict(gate=0.45, gateX=1.0, gateFade=0.2, aspect=30.0, levelY=1.0, shiftY=-0.03, softness=0.8, chainCount=0.0, dirtAmount=0.0, smudgeAmount=0.0,
                        ghost1Amount=0.45, ghost1=(0.85, 0.82, 1.0), ghost1K=0.9, ghost1Size=0.012, ghost1Ring=0.0,
                        ghost2Amount=0.35, ghost2=(0.85, 0.85, 1.0), ghost2K=-2.5, ghost2Size=0.008, ghost2Ring=0.0)),
    ],
}


# lens glass of each preset, applied to every layer so the dust is the same on all of them
PRESET_GLASS = {
    "Blue Streak": dict(glassSampler="glass_specks.png", glassAmount=1.0, glassGain=1.5,
                                 smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Rainbow Halo": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Silver Bird": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Blue Spikes": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    # smudges on the lens over every shape, so nothing stays perfectly even (gain ~1 / texture mean: same level)
    "Caustic Ghosts": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Beaded Streak": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Wiped Ghost Chain": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Sun Spray": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Feather Fan": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Folded Iris": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Living Matter": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Swirl Halfring": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Cream Band": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Corner Handles": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Seagull Wedge": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
    "Rainbow Rings": dict(smudgeSampler="glass_smudgy.png", smudgeAmount=1.0, smudgeGain=7.0),
}

# image multiplied over every ghost of a preset (a layer's own values win), so no ghost is clean
PRESET_GHOST_DIRT = {
    "Blue Streak": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Rainbow Halo": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Silver Bird": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Blue Spikes": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Caustic Ghosts": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Beaded Streak": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Wiped Ghost Chain": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Sun Spray": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.5),
    "Feather Fan": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.0),
    "Folded Iris": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.0),
    "Living Matter": dict(dirtSampler="iris_messy.png", dirtAmount=0.8, dirtGain=2.3, shade=0.0),
    "Swirl Halfring": dict(dirtSampler="iris_messy.png", dirtAmount=0.6, dirtGain=2.3, shade=0.0),
    "Cream Band": dict(dirtSampler="iris_messy.png", dirtAmount=0.6, dirtGain=2.3, shade=0.0),
    "Corner Handles": dict(dirtSampler="iris_messy.png", dirtAmount=0.6, dirtGain=2.3, shade=0.0),
    "Seagull Wedge": dict(dirtSampler="iris_messy.png", dirtAmount=0.6, dirtGain=2.3, shade=0.0),
    "Rainbow Rings": dict(dirtSampler="iris_messy.png", dirtAmount=0.6, dirtGain=2.3, shade=0.0),
}


def removeFlares(pLight):
    """Take pLight off every AA flare effect it lights (a preset's layers or single flares). An effect left
    with no light is deleted, after leaving its post-process list; its textures stay in the scene
    (deleting a texture a live effect samples crashed MoBu), and one still loading is cancelled.
    Returns the names of the effects pLight was taken off."""
    lGone = []
    for lTimer, (lEffect, lLights) in list(_loading.items()):
        if pLight in lLights:
            lLights.remove(pLight)
            lGone.append(lEffect.Name)
            if not lLights:
                lTimer.stop()
                LensDirt._pending.remove(lTimer)
                del _loading[lTimer]
                _deleteEffect(lEffect)
    for lEffect in list(pyfbsdk.FBSystem().Scene.UserObjects):
        if (lEffect.ClassName() != "EffectShaderUserObject" or not lEffect.Name.startswith("AA_Flare_")
                or lEffect.Name in lGone or pLight not in lightsOf(lEffect)):
            continue
        lGone.append(lEffect.Name)
        lEffect.PropertyList.Find(LIGHT_SLOT).DisconnectSrc(pLight)
        if not lightsOf(lEffect):
            _deleteEffect(lEffect)
    return lGone


def _deleteEffect(pEffect):
    lPP = LensDirt.postProcessOf(pEffect)
    if lPP is not None:
        lPP.PropertyList.Find("User Effects").DisconnectSrc(pEffect)
    pEffect.FBDelete()


def createPreset(pName, pPostProcess=None, pLight=None):
    """Light every layer of PRESETS[pName] on a post-process with pLight (a light or a list). Layers of
    that preset already on the post-process are shared, the lights are added to them; otherwise they
    are created. Returns the effects."""
    lPP = pPostProcess or LensDirt._findPostProcess()
    if lPP is None:
        raise RuntimeError("No active Post Processing is applied to the current camera.")
    lLights = _asLights(pLight)
    lTag = "".join(c for c in pName if c.isalnum())
    lNames = ["AA_Flare_%s_%d_%s" % (lTag, i + 1, lType) for i, (lType, _) in enumerate(PRESETS[pName])]
    lList = lPP.PropertyList.Find("User Effects")
    lOnPP = {lList[i].Name: lList[i] for i in range(len(lList))}
    if all(n in lOnPP for n in lNames):
        for n in lNames:
            for lLight in lLights:
                addLight(lOnPP[n], lLight)
        return [lOnPP[n] for n in lNames]
    lGlass = PRESET_GLASS.get(pName, {})
    lDirt = PRESET_GHOST_DIRT.get(pName, {})
    return [createFlare(lType, lPP, lLights, dict(lGlass, **dict(lDirt if lType == "ghosts" else {}, **lValues)), pName=n)
            for n, (lType, lValues) in zip(lNames, PRESETS[pName])]
