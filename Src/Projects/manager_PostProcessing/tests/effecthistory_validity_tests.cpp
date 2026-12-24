/**    \file   effecthistory_validity_tests.cpp

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

Tests for posteffect_history_validity.h - when the previous output of an effect (historySampler)
can be used for the current draw (historyValid).
*/

#include <gtest/gtest.h>

#include "posteffect_history_validity.h"

namespace
{
    constexpr double FRAME = 1.0 / 30.0;

    int gCamera = 0;
    int gOtherCamera = 0;
    int gData = 0;
    int gOtherData = 0;

    EffectHistoryKeys MakeKeys()
    {
        EffectHistoryKeys keys;
        keys.camera = &gCamera;
        keys.postProcessData = &gData;
        keys.sceneGeneration = 3;
        keys.shaderGeneration = 7;
        keys.variation = 1;
        keys.renderSession = 2;
        return keys;
    }

    EHistoryState Check(const EffectHistoryKeys& historyKeys, double historyTime,
        const EffectHistoryKeys& currentKeys, double currentTime, bool hasContent = true)
    {
        return EffectHistoryValidity::Check(hasContent, historyKeys, historyTime, currentKeys, currentTime, FRAME);
    }
}

TEST(EffectHistoryValidity, NoContentIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 + FRAME, false), EHistoryState::NoContent);
}

TEST(EffectHistoryValidity, NextFrameIsValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 + FRAME), EHistoryState::Valid);
}

TEST(EffectHistoryValidity, PartOfFrameIsValid)
{
    // the viewer draws several times per animation frame in real-time playback
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 + 0.4 * FRAME), EHistoryState::Valid);
}

TEST(EffectHistoryValidity, RedrawOfSameTimeIsValid)
{
    // a pause, an idle redraw, a camera moved during a pause
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0), EHistoryState::Valid);
}

TEST(EffectHistoryValidity, DroppedFramesAreValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 + 3.0 * FRAME), EHistoryState::Valid);
}

TEST(EffectHistoryValidity, JumpIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 + 3.5 * FRAME), EHistoryState::Jump);
    EXPECT_EQ(Check(keys, 1.0, keys, 10.0), EHistoryState::Jump);
}

TEST(EffectHistoryValidity, StepBackIsNotValid)
{
    // scrubbing back, a playback loop
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(Check(keys, 1.0, keys, 1.0 - 0.1 * FRAME), EHistoryState::StepBack);
    EXPECT_EQ(Check(keys, 5.0, keys, 0.0), EHistoryState::StepBack);
}

TEST(EffectHistoryValidity, ZeroFrameDurationAcceptsOnlyRedraw)
{
    const EffectHistoryKeys keys = MakeKeys();
    EXPECT_EQ(EffectHistoryValidity::Check(true, keys, 1.0, keys, 1.0, 0.0), EHistoryState::Valid);
    EXPECT_EQ(EffectHistoryValidity::Check(true, keys, 1.0, keys, 1.0 + FRAME, 0.0), EHistoryState::Jump);
}

TEST(EffectHistoryValidity, CameraChangeIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.camera = &gOtherCamera;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, PostProcessDataChangeIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.postProcessData = &gOtherData;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, SceneChangeIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.sceneGeneration += 1;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, ShaderReloadIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.shaderGeneration += 1;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, VariationSwitchIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.variation = 0;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, FileRenderStartIsNotValid)
{
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.renderSession += 1;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0 + FRAME), EHistoryState::KeysChanged);
}

TEST(EffectHistoryValidity, KeysAreCheckedBeforeTime)
{
    // a reload during a pause must reset the history, even when the time is the same
    const EffectHistoryKeys keys = MakeKeys();
    EffectHistoryKeys current = keys;
    current.shaderGeneration += 1;
    EXPECT_EQ(Check(keys, 1.0, current, 1.0), EHistoryState::KeysChanged);
}
