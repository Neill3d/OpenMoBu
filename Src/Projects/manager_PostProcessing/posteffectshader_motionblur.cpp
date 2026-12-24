
// posteffectshader_motionblur.cpp
/*
Sergei <Neill3d> Solokhin 2018-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
*/

#include "posteffectshader_motionblur.h"
#include "postpersistentdata.h"
#include "shaderproperty_writer.h"

#define _USE_MATH_DEFINES
#include <math.h>

#include "postprocessing_helper.h"
#include <hashUtils.h>

uint32_t EffectShaderMotionBlur::SHADER_NAME_HASH = xxhash32(EffectShaderMotionBlur::SHADER_NAME);

EffectShaderMotionBlur::EffectShaderMotionBlur(FBComponent* ownerIn)
	: PostEffectBufferShader(ownerIn)
{}

const char* EffectShaderMotionBlur::GetUseMaskingPropertyName() const noexcept
{
	return PostPersistentData::MOTIONBLUR_USE_MASKING;
}
const char* EffectShaderMotionBlur::GetMaskingChannelPropertyName() const noexcept
{
	return PostPersistentData::MOTIONBLUR_MASKING_CHANNEL;
}

void EffectShaderMotionBlur::OnPopulateProperties(ShaderPropertyScheme* scheme)
{
	// NOTE: Motion Blur Amount is a percent of the camera motion between two frames, 100 is the whole motion
	mAmount = scheme->AddProperty(PostPersistentData::MOTIONBLUR_AMOUNT, "amount")
		.SetFlag(PropertyFlag::SKIP)
		.SetScale(0.01f)
		.GetProxy();

	// Motion Blur Direction, the exposure starts shutterOffset frames back from the current one
	mShutterOffset = scheme->AddProperty("shutterOffset", "shutterOffset", EPropertyType::FLOAT)
		.SetFlag(PropertyFlag::SKIP)
		.GetProxy();
}

bool EffectShaderMotionBlur::OnCollectUI(PostEffectContextProxy* effectContext, int maskIndex) const
{
	const PostPersistentData* data = effectContext->GetPostProcessData();
	if (!effectContext->GetCamera() || !data)
		return false;

	// NOTE: the motion comes from prevFrameModelViewProj, the camera one animation frame back
	ShaderPropertyWriter writer(this, effectContext);
	const EMotionBlurDirection direction = data->MotionBlurDirection;
	const float shutterOffset = (direction == eMotionBlurBothWays) ? -0.5f : 0.0f;

	writer(mAmount, static_cast<float>(data->MotionBlurAmount))
		(mShutterOffset, shutterOffset);

	return true;
}
