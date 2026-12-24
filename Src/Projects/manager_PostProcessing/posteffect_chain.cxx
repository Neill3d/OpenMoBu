
/**	\file	postprocessing_effect.cxx

Sergei <Neill3d> Solokhin 2018-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- Class declaration
#include "posteffect_chain.h"
#include "standardeffectcollection.h"
#include "postprocessing_helper.h"
#include "fxmaskingshader.h"
#include "posteffect_buffers.h"
#include "posteffect_contextmobu.h"
#include "posteffect_shader_userobject.h"

#include "mobu_logging.h"
#include "hashUtils.h"

#include <algorithm>

// define new task cycle index
FBProfiler_CreateTaskCycle(PostEffectChain, 0.5f, 0.1f, 0.1f);

uint32_t PostEffectChain::DOUBLE_BUFFER_NAME_KEY = xxhash32("doubleBuffer");
uint32_t PostEffectChain::MASK_BUFFER_NAME_KEY = xxhash32("mask");
uint32_t PostEffectChain::DEPTH_LINEAR_BUFFER_NAME_KEY = xxhash32("depthLinearize");

//! a constructor
PostEffectChain::PostEffectChain(PostPersistentData* pData)
{
	//
	// Register task cycle index in profiler.
	//
	FBProfiling_SetupTaskCycle(PostEffectChain);

	mIsCompressedDataReady = false;
	mLastCompressTime = 0.0;
	mSettings = pData;
}

void PostEffectChain::ChangeContext()
{
	mIsCompressedDataReady = false;
	mLastCompressTime = 0.0;
	mDoubleBufferPingPongData = PingPongData{}; // reset to read=0, write=1
	for (size_t i = 0; i < mRenderData.size(); ++i)
	{
		mRenderData[i].Reset();
	}
}

void PostEffectChain::ResetRenderData()
{
	for (RenderData& data : mRenderData)
	{
		data.Reset();
		data.maskModelValues.clear();
	}
}

bool PostEffectChain::IsReadyToRender() const
{
	bool lSuccess = true;

	if (!mSettings.Ok())
		return false;
	
	if (!mLastCamera)
	{
		// NOTE: expected for the first frame of a new effect context (a pane reset on a scene change), it's not evaluated yet
		LOGV("[PostEffectChain] IsReadyToRender: mLastCamera is null, frame skipped\n");
		return false;
	}
	
	const uint8_t activeIndex = mActiveDataIndex.load(std::memory_order_acquire);
	const RenderData& data = mRenderData[activeIndex];

	if (!data.isReady)
		return false;

	return lSuccess;
}

bool PostEffectChain::BeginFrame(PostEffectBuffers *buffers)
{
	return true;

	/*
	if (false == buffers->Ok())
		return false;

	if (false == mSettings.Ok())
		return false;

	bool lSuccess = false;

	// if we need a preview
	if (mSettings->OutputPreview && buffers->GetPreviewWidth() > 1 && nullptr != buffers->GetBufferDownscalePtr())
	{
		
		// grab texture data

		lSuccess = buffers->PreviewCompressBegin();
	}

	return lSuccess;
	*/
}

bool PostEffectChain::HasAnyObjectMasked() const
{
	FBScene* scene = FBSystem::TheOne().Scene;

	for (int i = 0; i < scene->Shaders.GetCount(); ++i)
	{
		FBShader* shader = scene->Shaders[i];
		if (FBIS(shader, FXMaskingShader))
		{
			for (int j = 0; j < shader->GetDstCount(); ++j)
			{
				if (FBIS(shader->GetDst(j), FBModel))
					return true;
			}
		}
	}
	return false;
}

bool PostEffectChain::IsAnyObjectMaskedByMaskId(const EMaskingChannel maskId) const
{
	FBScene* scene = FBSystem::TheOne().Scene;

	for (int i = 0; i < scene->Shaders.GetCount(); ++i)
	{
		FBShader* shader = scene->Shaders[i];

		if (FBIS(shader, FXMaskingShader))
		{
			if (FXMaskingShader* maskingShader = FBCast<FXMaskingShader>(shader))
			{
				if ((maskingShader->CompositeMaskA && maskId == EMaskingChannel::eMaskA)
					|| (maskingShader->CompositeMaskB && maskId == EMaskingChannel::eMaskB)
					|| (maskingShader->CompositeMaskC && maskId == EMaskingChannel::eMaskC)
					|| (maskingShader->CompositeMaskD && maskId == EMaskingChannel::eMaskD))
				{
					for (int j = 0; j < shader->GetDstCount(); ++j)
					{
						if (FBIS(shader->GetDst(j), FBModel))
							return true;
					}
				}
			}
		}
	}
	return false;
}

void PostEffectChain::RenderSceneMaskToTexture(GLSLShaderProgram* shader, const int maskIndex, PostPersistentData::SMaskProperties& maskProps,
	PostEffectBuffers* buffers, const RenderData& data, const GLuint sceneDepthId)
{
	if (!shader || !buffers)
		return;

	FrameBuffer* maskBuffer = buffers->RequestFramebuffer(MASK_BUFFER_NAME_KEY);
	if (!maskBuffer)
	{
		LOGE("Failed to request a framebuffer to render scene mask to texture");
		return;
	}
	
	maskBuffer->Bind(maskIndex);

	glViewport(0, 0, maskBuffer->GetWidth(), maskBuffer->GetHeight());

	const bool invert = maskProps.InvertMask;

	// .r - coverage, .g - a value per model (see ComputeMaskModelValue)
	const float clearValue = invert ? 1.0f : 0.0f;
	glClearColor(clearValue, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	static const nv::vec4 white(1.0f, 1.0f, 1.0f, 1.0f);
	static const nv::vec4 black(0.0f, 0.0f, 0.0f, 1.0f);

	const nv::vec4& rimColor = invert ? white : black;

	shader->Bind();

	constexpr float PERCENT_TO_FACTOR = 0.01f;
	const float rimFactor = static_cast<float>(maskProps.UseRimForMask) * PERCENT_TO_FACTOR;
	const float rimPower = static_cast<float>(maskProps.MaskRimPower) * PERCENT_TO_FACTOR;

	shader->setUniformVector("rimOptions", rimFactor, rimPower, 0.0f, 0.0f);
	shader->setUniformVector("rimColor", rimColor.x, rimColor.y, rimColor.z, rimColor.w);

	// optional depth test against the scene, a masked model behind other geometry doesn't mark its pixels
	const bool useDepthTest = maskProps.DepthTest && sceneDepthId != 0;
	if (useDepthTest)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::DepthSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, sceneDepthId);
		glActiveTexture(GL_TEXTURE0);
		shader->setUniformUINT("sceneDepthSampler", CommonEffect::DepthSamplerSlot);
	}
	const float depthBias = static_cast<float>(maskProps.DepthBias);
	shader->setUniformVector("depthOptions", useDepthTest ? 1.0f : 0.0f, std::max(0.0f, depthBias), 0.0f, 0.0f);

	const GLint baseColorLoc = shader->findLocation("baseColor");
	const GLint maskValueLoc = shader->findLocation("maskValue");
	
	RenderMaskedModels(maskIndex, mLastCamera, [invert, baseColorLoc, maskValueLoc, &data](FBModel* renderModel, FXMaskingShader* maskingShader)
		{
			const bool isOcclusionRender = maskingShader->OcclusionRender;
			bool finalInvert = isOcclusionRender ? !invert : invert;

			const nv::vec4& baseColor = finalInvert ? black : white;
			GLSLShaderProgram::setUniformVector(baseColorLoc, baseColor.x, baseColor.y, baseColor.z, baseColor.w);

			// an occlusion model clears the value of models behind it
			float maskValue = 0.0f;
			if (!isOcclusionRender)
			{
				const auto it = data.maskModelValues.find(renderModel);
				if (it != data.maskModelValues.cend())
					maskValue = it->second;
			}
			GLSLShaderProgram::setUniformFloat(maskValueLoc, maskValue);
		});

	shader->UnBind();

	maskBuffer->UnBind();
}

bool PostEffectChain::PrepareChainOrder(std::vector<PostEffectBufferShader*>& chain, StandardEffectCollection* collection)
{
	if (!mSettings.Ok() || !collection)
	{
		chain.clear();
		return false;
	}

	chain.clear();
	// 9 built-in effects + user-defined ones
	chain.reserve(9 + static_cast<size_t>(mSettings->GetNumberOfActiveUserEffects()));

	auto addEffect = [&](bool enabled,
		PostEffectBufferShader* effect,
		bool useMask,
		int maskChannel)
		{
			if (!enabled || !effect)
				return;
			
			effect->SetMaskIndex(useMask ? maskChannel : -1);
			chain.push_back(effect);
		};

	// Ordering HERE
	addEffect(mSettings->SSAO,
		collection->GetSSAOEffect(),
		mSettings->SSAO_UseMasking,
		static_cast<int>(mSettings->SSAO_MaskingChannel));

	addEffect(mSettings->MotionBlur,
		collection->GetMotionBlurEffect(),
		mSettings->MotionBlur_UseMasking,
		static_cast<int>(mSettings->MotionBlur_MaskingChannel));

	addEffect(mSettings->DepthOfField,
		collection->GetDOFEffect(),
		mSettings->DOF_UseMasking,
		static_cast<int>(mSettings->DOF_MaskingChannel));

	addEffect(mSettings->ColorCorrection,
		collection->GetColorEffect(),
		mSettings->ColorCorrection_UseMasking,
		static_cast<int>(mSettings->ColorCorrection_MaskingChannel));

	addEffect(mSettings->LensFlare,
		collection->GetLensFlareEffect(),
		mSettings->LensFlare_UseMasking,
		static_cast<int>(mSettings->LensFlare_MaskingChannel));

	addEffect(mSettings->Displacement,
		collection->GetDisplacementEffect(),
		mSettings->Disp_UseMasking,
		static_cast<int>(mSettings->Disp_MaskingChannel));

	addEffect(mSettings->FishEye,
		collection->GetFishEyeEffect(),
		mSettings->FishEye_UseMasking,
		static_cast<int>(mSettings->FishEye_MaskingChannel));

	addEffect(mSettings->FilmGrain,
		collection->GetFilmGrainEffect(),
		mSettings->FilmGrain_UseMasking,
		static_cast<int>(mSettings->FilmGrain_MaskingChannel));

	addEffect(mSettings->Vignetting,
		collection->GetVignettingEffect(),
		mSettings->Vign_UseMasking,
		static_cast<int>(mSettings->Vign_MaskingChannel));

	// User-defined effects
	const int userCount = mSettings->GetNumberOfActiveUserEffects();
	for (int i = 0; i < userCount; ++i)
	{
		if (EffectShaderUserObject* userObject = mSettings->GetActiveUserEffectObject(i))
		{
			if (PostEffectBufferShader* effect = userObject->GetUserShaderPtr())
			{
				userObject->UpdateUserShaderMaskIndex();
				chain.push_back(effect);
			}
		}
	}

	if (chain.empty() && mSettings->OutputPreview.AsInt() == 0)
		return false;

	return true;
}


void PostEffectChain::SendPreview(PostEffectBuffers* buffers, double systime)
{
	/*
	int updaterate = mSettings->OutputUpdateRate.AsInt();
	if (updaterate <= 0 || updaterate > 30)
		updaterate = 10;

	double rate = 1.0 / updaterate;

	if (0.0 == mLastCompressTime || (systime - mLastCompressTime) > rate)
	{
		GLuint texid = buffers->GetSrcBufferPtr()->GetColorObject();
		glBindTexture(GL_TEXTURE_2D, texid);

		buffers->GetBufferDownscalePtr()->Bind();
		mShaderDownscale->Bind();

		GLint loc = mShaderDownscale->findLocation("texelSize");
		if (loc >= 0)
			glUniform2f(loc, 1.0f / (float)buffers->GetWidth(), 1.0f / (float)buffers->GetHeight());

		drawOrthoQuad2d(buffers->GetPreviewWidth(), buffers->GetPreviewHeight());

		mShaderDownscale->UnBind();
		buffers->GetBufferDownscalePtr()->UnBind();

		const unsigned int previewW = buffers->GetPreviewWidth();
		const unsigned int previewH = buffers->GetPreviewHeight();
		const double ratio = 1.0 * (double)buffers->GetWidth() / (double)buffers->GetHeight();

		if (mSettings->OutputUseCompression)
		{
			GLint compressionCode = 0;
			EImageCompression imageCompression;
			mSettings->OutputCompression.GetData(&imageCompression, sizeof(EImageCompression));
			if (true == buffers->PreviewOpenGLCompress(imageCompression, compressionCode))
			{
				mSettings->SetPreviewTextureId(buffers->GetPreviewCompressedColor(), ratio, previewW, previewH,
					static_cast<int32_t>(buffers->GetUnCompressedSize()),
					static_cast<int32_t>(buffers->GetCompressedSize()),
					compressionCode, systime);

				mIsCompressedDataReady = true;
			}


		}
		else
		{
			GLint compressionCode = GL_RGB8;

			mSettings->SetPreviewTextureId(buffers->GetPreviewColor(), ratio, previewW, previewH,
				static_cast<int32_t>(buffers->GetUnCompressedSize()),
				static_cast<int32_t>(buffers->GetCompressedSize()),
				compressionCode, systime);

		}

		mLastCompressTime = systime;
	}
	*/
}

void PostEffectChain::RenderLinearDepth(PostEffectBuffers* buffers, 
	PostEffectBufferShader* effect, 
	const GLuint depthId, 
	bool makeDownscale, 
	PostEffectContextProxy* effectContextProxy)
{
	if (!buffers || !effect || depthId == 0)
		return;

	int outWidth = buffers->GetWidth();
	int outHeight = buffers->GetHeight();

	if (makeDownscale)
	{
		outWidth = std::max(1, outWidth / 2);
		outHeight = std::max(1, outHeight / 2);
	}

	FrameBuffer* pBufferDepth = buffers->RequestFramebuffer(DEPTH_LINEAR_BUFFER_NAME_KEY,
		outWidth, outHeight, PostEffectBuffers::GetFlagsForSingleColorBuffer(),
		1, false, [](FrameBuffer* frameBuffer) {
			PostEffectBuffers::SetParametersForMainDepthBuffer(frameBuffer);
	});
	if (!pBufferDepth)
	{
		LOGE("Failed to request a framebuffer to render a linear depth");
		return;
	}
	
	PostEffectRenderContext renderContext;
	renderContext.depthTextureId = depthId;
	renderContext.width = outWidth;
	renderContext.height = outHeight;
	renderContext.targetFramebuffer = pBufferDepth;

	glActiveTexture(GL_TEXTURE0 + CommonEffect::DepthSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, depthId);
	glActiveTexture(GL_TEXTURE0);

	//effect->CollectUIValues(effectContextProxy);
	effect->Render(renderContext, effectContextProxy);

	// DONE: bind a depth texture
	const GLuint linearDepthId = pBufferDepth->GetColorObject();

	glActiveTexture(GL_TEXTURE0 + CommonEffect::LinearDepthSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, linearDepthId);
	glActiveTexture(GL_TEXTURE0);
}

void PostEffectChain::RenderWorldNormals(PostEffectBuffers* buffers)
{
	//TODO:
}

FrameBuffer* PostEffectChain::RequestMaskFrameBuffer(PostEffectBuffers* buffers)
{
	FrameBuffer* maskfb = buffers->RequestFramebuffer(MASK_BUFFER_NAME_KEY, 
		buffers->GetWidth(), buffers->GetHeight(), 
		PostEffectBuffers::GetFlagsForMainColorBuffer(),
		PostPersistentData::NUMBER_OF_MASKS + 1,
		false); // NOTE: 4 masks and 1 mask for processing

	return maskfb;
}

void PostEffectChain::ReleaseMaskFrameBuffer(PostEffectBuffers* buffers)
{
	//buffers->ReleaseFramebuffer(MASK_BUFFER_NAME_KEY);
}

FrameBuffer* PostEffectChain::RequestDoubleFrameBuffer(PostEffectBuffers* buffers)
{
	FrameBuffer* buffer = buffers->RequestFramebuffer(DOUBLE_BUFFER_NAME_KEY,
		buffers->GetWidth(), buffers->GetHeight(),
		PostEffectBuffers::GetFlagsForMainColorBuffer(),
		2,
		true, // is auto resize
		[](FrameBuffer* framebuffer) {
			PostEffectBuffers::SetParametersForMainColorBuffer(framebuffer, false);
		});

	return buffer;
}

void PostEffectChain::ReleaseDoubleFrameBuffer(PostEffectBuffers* buffers)
{
	//buffers->ReleaseFramebuffer(DOUBLE_BUFFER_NAME_KEY);
}

void PostEffectChain::BlurMasksPass(const int maskIndex, 
	PostEffectBuffers* buffers, 
	PostEffectShaderBilateralBlur* effect, 
	PostEffectContextProxy* effectContextProxy)
{
	assert(maskIndex < PostPersistentData::NUMBER_OF_MASKS);
	if (!effect)
		return;

	// Bilateral Blur Pass

	MaskFramebufferRequestScope maskRequest(this, buffers);

	const GLuint texid = maskRequest->GetColorObject(maskIndex);
	const int w = maskRequest->GetWidth();
	const int h = maskRequest->GetHeight();

	PostEffectRenderContext renderContext;
	renderContext.srcTextureId = texid;
	renderContext.width = w;
	renderContext.height = h;
	renderContext.targetFramebuffer = maskRequest.GetFrameBufferPtr();
	renderContext.colorAttachment = PostPersistentData::NUMBER_OF_MASKS; // last color attachment for processing

	effect->SetMaskIndex(maskIndex);
	
	//if (const auto& blurEffect = effect->GetBufferShaderTypedPtr())
	{
		const ShaderProperty* BlurProp = effect->GetPropertySchemePtr()->GetProperty(effect->BlurScale);
		const FBVector2d value = mSettings->GetMaskScale(maskIndex);
		renderContext.OverrideUniform(BlurProp, static_cast<float>(value[0]), static_cast<float>(value[1]));
	}
	
	effect->Render(renderContext, effectContextProxy);

	BlitFBOToFBOCustomAttachment(maskRequest->GetFrameBuffer(), w, h, PostPersistentData::NUMBER_OF_MASKS,
		maskRequest->GetFrameBuffer(), w, h, maskIndex);
}

void PostEffectChain::MixMasksPass(EffectShaderMix* shader, 
	const int maskIndex, 
	const int maskIndex2, 
	PostEffectBuffers* buffers, 
	PostEffectContextProxy* effectContextProxy)
{
	MaskFramebufferRequestScope maskRequest(this, buffers);
	
	// Mix masks = Mask A * Mask B

	const GLuint texid = maskRequest->GetColorObject(maskIndex);
	const GLuint texid2 = maskRequest->GetColorObject(maskIndex2);
	const int w = maskRequest->GetWidth();
	const int h = maskRequest->GetHeight();

	glActiveTexture(GL_TEXTURE0 + CommonEffect::UserSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, texid2);
	glActiveTexture(GL_TEXTURE0 + CommonEffect::ColorSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, texid);

	PostEffectRenderContext renderContext;
	renderContext.srcTextureId = texid;
	renderContext.width = w;
	renderContext.height = h;
	renderContext.targetFramebuffer = maskRequest.GetFrameBufferPtr();
	renderContext.colorAttachment = PostPersistentData::NUMBER_OF_MASKS; // last color attachment for processing

	maskRequest->Bind(PostPersistentData::NUMBER_OF_MASKS);

	//if (const auto mixShader = effect->GetBufferShaderTypedPtr())
	{
		const ShaderPropertyProxy BloomProp = shader->mBloom;
		const FBVector2d value = mSettings->GetMaskScale(maskIndex);
		renderContext.OverrideUniform(shader->GetPropertySchemePtr(), BloomProp, 0.0f, 0.0f, 1.0f, 0.0f);
	}

	shader->Render(renderContext, effectContextProxy);

	maskRequest->UnBind();

	glActiveTexture(GL_TEXTURE0 + CommonEffect::UserSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0 + CommonEffect::ColorSamplerSlot);
	glBindTexture(GL_TEXTURE_2D, 0);

	BlitFBOToFBOCustomAttachment(maskRequest->GetFrameBuffer(), w, h, PostPersistentData::NUMBER_OF_MASKS,
		maskRequest->GetFrameBuffer(), w, h, maskIndex);
}

void PostEffectChain::Evaluate(PostEffectContextProxy* effectContextProxy)
{
	mLastCamera = effectContextProxy->GetCamera();
	constexpr std::uint8_t kBufferCount = 2;

	const uint8_t activeIndex = mActiveDataIndex.load(std::memory_order_acquire);
	const uint8_t writeIndex = (activeIndex + 1) % kBufferCount;

	RenderData& data = mRenderData[writeIndex];

	std::vector<PostEffectBufferShader*>& effectChain = data.mChain;

	data.isReady = false;

	if (!mSettings.Ok())
	{
		return;
	}
	
	const bool isChainPrepared = PrepareChainOrder(effectChain, effectContextProxy->GetEffectCollection());

	// the effects are alive here (a delete waits for the evaluation lock), the render checks the tokens
	data.mChainLifetimes.clear();
	data.mChainLifetimes.reserve(effectChain.size());
	for (const PostEffectBufferShader* effect : effectChain)
	{
		data.mChainLifetimes.push_back(effect ? effect->GetLifetimeToken() : PostEffectBufferShader::LifetimeToken{});
	}

	if (!isChainPrepared)
	{
		return;
	}

	data.isReady = true;
	data.isMaskTextureBound = false;
	data.isMaskBlurRequested = false;
	data.isMaskMixRequested = false;

	for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
	{
		data.maskRenderFlags[i] = false;
	}
	data.maskModelValues.clear();

	data.isDepthSamplerBound = false;
	data.isLinearDepthSamplerBound = false;
	data.isWorldNormalSamplerBound = false;

	for (const auto* effect : effectChain)
	{
		if (!effect || !effect->IsActive())
			continue;

		data.isDepthSamplerBound |= effect->IsDepthSamplerUsed();
		data.isLinearDepthSamplerBound |= effect->IsLinearDepthSamplerUsed();
		data.isWorldNormalSamplerBound |= effect->IsWorldNormalSamplerUsed();

		if (data.isDepthSamplerBound &&
			data.isLinearDepthSamplerBound &&
			data.isWorldNormalSamplerBound)
		{
			break; // nothing more to gain
		}
	}

	EffectShaderPropertyProcessor propertyProcessor;
	if (data.isLinearDepthSamplerBound)
	{
		const PostEffectShaderLinearDepth* shaderLinearDepth = effectContextProxy->GetEffectCollection()->GetShaderLinearDepth();
		propertyProcessor.CollectUIValues(effectContextProxy->GetPostProcessData(), effectContextProxy, shaderLinearDepth, shaderLinearDepth->GetMaskIndex());
	}

	for (const auto& effect : effectChain)
	{
		if (!effect || !effect->IsActive())
		{
			continue;
		}

		FBComponent* effectComponent = effect->GetOwner() ? effect->GetOwner() : effectContextProxy->GetPostProcessData();
		propertyProcessor.CollectUIValues(effectComponent, effectContextProxy, effect, effect->GetMaskIndex());
		//effect->CollectUIValues(effectContextProxy);
	}

	// masks are found after the values are collected, the source effects (and their mask channels) are known then
	PrepareMasks(data, effectContextProxy);
}

void PostEffectChain::CollectMaskUsage(const PostEffectBufferShader* effect, PostEffectContextProxy* effectContextProxy,
	bool (&usedMasks)[PostPersistentData::NUMBER_OF_MASKS], const int depth) const
{
	constexpr int MAX_SOURCE_DEPTH{ 8 };
	if (!effect || depth > MAX_SOURCE_DEPTH)
		return;

	const int maskIndex = effect->GetMaskIndex();
	if (maskIndex >= 0 && maskIndex < PostPersistentData::NUMBER_OF_MASKS)
	{
		usedMasks[maskIndex] = true;
	}

	// effects connected as sources (render to texture inputs)
	const PostEffectBufferShader::SourceShadersMapConst sourceShaders = effect->GetSourceShadersConst(effectContextProxy);
	for (const ShaderPropertyValue* propValue : sourceShaders)
	{
		const EffectShaderUserObject* userObject = propValue->GetShaderUserObject<EffectShaderUserObject>();
		if (userObject && userObject->GetUserShaderPtr())
		{
			CollectMaskUsage(userObject->GetUserShaderPtr(), effectContextProxy, usedMasks, depth + 1);
		}
	}
}

void PostEffectChain::PrepareMasks(RenderData& data, PostEffectContextProxy* effectContextProxy)
{
	if (!mSettings->UseCompositeMasking || !mLastCamera || !HasAnyObjectMasked())
		return;

	// mask channels used by the chain, by built-in and user effects and by effects connected as sources
	bool usedMasks[PostPersistentData::NUMBER_OF_MASKS]{ false, false, false, false };

	if (mSettings->EnableMaskingForAllEffects)
	{
		const int globalMaskIndex = mSettings->GetGlobalMaskIndex();
		if (globalMaskIndex >= 0 && globalMaskIndex < PostPersistentData::NUMBER_OF_MASKS)
			usedMasks[globalMaskIndex] = true;
	}

	for (const PostEffectBufferShader* effect : data.mChain)
	{
		if (effect && effect->IsActive())
		{
			CollectMaskUsage(effect, effectContextProxy, usedMasks, 0);
		}
	}

	for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
	{
		const EMaskingChannel maskId = static_cast<EMaskingChannel>(i);
		if (!usedMasks[i] || !IsAnyObjectMaskedByMaskId(maskId))
			continue;

		data.isMaskBlurRequested |= mSettings->Masks[i].BlurMask;

		if (mSettings->Masks[i].UseMixWithMask && mSettings->Masks[i].MixWithMask != maskId)
		{
			const int maskIndex2 = static_cast<int>(mSettings->Masks[i].MixWithMask);
			if (maskIndex2 >= 0 && maskIndex2 < PostPersistentData::NUMBER_OF_MASKS)
			{
				data.isMaskMixRequested = true;
				data.maskRenderFlags[maskIndex2] = true;
			}
		}

		data.maskRenderFlags[i] = true;
		data.isMaskTextureBound = true;
	}

	if (data.isMaskTextureBound)
	{
		CollectMaskModelValues(data, effectContextProxy->GetEvaluateInfo());
	}
}

void PostEffectChain::CollectMaskModelValues(RenderData& data, FBEvaluateInfo* evaluateInfo)
{
	// a value per masked model, written into the mask .g channel (see RenderSceneMaskToTexture)
	FBScene* scene = FBSystem::TheOne().Scene;

	for (int i = 0, count = scene->Shaders.GetCount(); i < count; ++i)
	{
		if (!FBIS(scene->Shaders[i], FXMaskingShader))
			continue;
		FXMaskingShader* maskingShader = FBCast<FXMaskingShader>(scene->Shaders[i]);
		if (!maskingShader)
			continue;

		for (int j = 0, dstCount = maskingShader->GetDstCount(); j < dstCount; ++j)
		{
			FBPlug* dst = maskingShader->GetDst(j);
			if (!FBIS(dst, FBModel))
				continue;

			FBModel* model = static_cast<FBModel*>(dst);
			data.maskModelValues[model] = ComputeMaskModelValue(model, evaluateInfo);
		}
	}
}

float PostEffectChain::ComputeMaskModelValue(FBModel* model, FBEvaluateInfo* evaluateInfo)
{
	// the first material Emissive Factor, the mask is 8 bit so the value is scaled down and clamped
	if (!model || model->Materials.GetCount() == 0)
		return 0.0f;

	FBMaterial* material = model->Materials[0];
	if (!material)
		return 0.0f;

	double emissiveFactor = 0.0;
	if (evaluateInfo)
		material->EmissiveFactor.GetData(&emissiveFactor, sizeof(double), evaluateInfo);
	else
		emissiveFactor = material->EmissiveFactor;

	const float value = static_cast<float>(emissiveFactor) / MASK_VALUE_SCALE;
	return std::clamp(value, 0.0f, 1.0f);
}

void PostEffectChain::Synchronize()
{
	// swap
	// uint8_t oldIndex =
	mActiveDataIndex.fetch_xor(1, std::memory_order_acq_rel);
}

bool PostEffectChain::Render(
	PostEffectBuffers* buffers, 
	double systime, 
	PostEffectContextProxy* effectContextProxy)
{
	const uint8_t activeIndex = mActiveDataIndex.load(std::memory_order_acquire);
	RenderData& data = mRenderData[activeIndex];

	if (!data.isReady)
		return false;

	//
	// Start PostEffectChain task cycle profiling, 
	//
	FBProfilerHelper lProfiling(FBProfiling_TaskCycleIndex(PostEffectChain), effectContextProxy->GetEvaluateInfo(), FBGetRenderingTaskCycle());

	mIsCompressedDataReady = false;

	if (!buffers || !buffers->Ok() || !mSettings.Ok())
		return false;

	DoubleFramebufferRequestScope doubleBufferRequest(this, buffers);
	MaskFramebufferRequestScope maskRequest(this, buffers);

	// 2. prepare and render into masks
	auto effectCollection = effectContextProxy->GetEffectCollection();

	// the scene depth for a depth-tested mask
	const GLuint sceneDepthId = (doubleBufferRequest->GetPtr()) ? doubleBufferRequest->GetPtr()->GetDepthObject() : 0;

	for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
	{
		if (data.maskRenderFlags[i])
		{
			RenderSceneMaskToTexture(effectCollection->mShaderSceneMasked.get(), i, mSettings->Masks[i], buffers, data, sceneDepthId);
		}
	}

	// 3a. blur masks (if applied)

	if (data.isMaskBlurRequested)
	{
		for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
		{
			if (data.maskRenderFlags[i] && mSettings->Masks[i].BlurMask)
			{
				BlurMasksPass(i, buffers, effectCollection->mEffectBilateralBlur.get(), effectContextProxy);
			}
		}
	}

	// 3b. mix masks (if applied)
	if (data.isMaskMixRequested)
	{
		for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
		{
			if (!data.maskRenderFlags[i] || !mSettings->Masks[i].UseMixWithMask)
			{
				continue;
			}

			const int mask2 = static_cast<int>(mSettings->Masks[i].MixWithMask);

			if (mask2 >= 0 && mask2 < PostPersistentData::NUMBER_OF_MASKS
				&& i != mask2
				&& data.maskRenderFlags[mask2])
			{
				MixMasksPass(effectCollection->mEffectMix.get(), i, mask2, buffers, effectContextProxy);
			}
		}
	}

	// user option to show only mask result on a screen
	const int globalMaskingIndex = mSettings->GetGlobalMaskIndex();

	if (mSettings->DebugDisplyMasking)
	{
		FrameBuffer* doubleBuffer = doubleBufferRequest->GetPtr();

		BlitFBOToFBOCustomAttachment(maskRequest->GetFrameBuffer(), maskRequest->GetWidth(), maskRequest->GetHeight(), globalMaskingIndex,
			doubleBuffer->GetFrameBuffer(), doubleBuffer->GetWidth(), doubleBuffer->GetHeight(), doubleBufferRequest->GetWriteAttachment());
		doubleBufferRequest->Swap();
		return true;
	}

	// 5. bind textures of mask and depth for effects

	if (data.isMaskTextureBound)
	{
		const GLuint maskTextureId = maskRequest->GetColorObject(globalMaskingIndex);
		glActiveTexture(GL_TEXTURE0 + CommonEffect::MaskSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, maskTextureId);
		glActiveTexture(GL_TEXTURE0);
	}

	if (data.isDepthSamplerBound)
	{
		const GLuint depthId = doubleBufferRequest->GetPtr()->GetDepthObject();

		glActiveTexture(GL_TEXTURE0 + CommonEffect::DepthSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, depthId);
		glActiveTexture(GL_TEXTURE0);
	}

	// 6. in case of SSAO active, render a linear depth texture

	if (data.isLinearDepthSamplerBound)
	{
		auto* doubleBuffer = doubleBufferRequest->GetPtr();
		auto* depthEffect = effectCollection->mEffectDepthLinearize.get();
		if (doubleBuffer && depthEffect)
		{
			const GLuint depthId = doubleBuffer->GetDepthObject();
			if (depthId != 0)
			{
				constexpr bool makeDownscale = false;
				RenderLinearDepth(buffers, depthEffect, depthId, makeDownscale, effectContextProxy);
			}
		}
	}

	if (data.isWorldNormalSamplerBound)
	{
		RenderWorldNormals(buffers);
	}

	// compute effect chain with double buffer

	// DONE: when buffer is attached, buffer is used itself !
	bool lSuccess = false;
	const bool generateMips = mSettings->GenerateMipMaps;

	const std::vector<PostEffectBufferShader*>& effectChain = data.mChain;
	if (!effectChain.empty())
	{
		FrameBuffer* doubleBuffer = doubleBufferRequest->GetPtr();

		GLuint texid = doubleBuffer->GetColorObject(doubleBufferRequest->GetReadAttachment());
		const int w = doubleBuffer->GetWidth();
		const int h = doubleBuffer->GetHeight();

		// optional. generate mipmaps for the first target
		if (generateMips && texid > 0)
		{
			glBindTexture(GL_TEXTURE_2D, texid);
			glGenerateMipmap(GL_TEXTURE_2D);
			glBindTexture(GL_TEXTURE_2D, 0);
		}

		// rendered masks, an effect (or a source effect) with own mask channel binds it (see PostEffectBufferShader::Render)
		GLuint maskTextureIds[PostEffectRenderContext::MASK_COUNT]{ 0, 0, 0, 0 };
		static_assert(PostEffectRenderContext::MASK_COUNT == PostPersistentData::NUMBER_OF_MASKS, "mask count mismatch");
		for (int i = 0; i < PostPersistentData::NUMBER_OF_MASKS; ++i)
		{
			if (data.maskRenderFlags[i])
				maskTextureIds[i] = maskRequest->GetColorObject(i);
		}
		const GLuint globalMaskTextureId = (data.isMaskTextureBound) ? maskRequest->GetColorObject(globalMaskingIndex) : 0;

		// render each effect in order

		for (size_t effectIndex = 0; effectIndex < effectChain.size(); ++effectIndex)
		{
			// the chain is prepared in the evaluation, an effect could be destroyed since then (a deleted user effect object)
			const bool isEffectAlive = effectIndex < data.mChainLifetimes.size()
				&& !data.mChainLifetimes[effectIndex].expired();

			PostEffectBufferShader* effect = isEffectAlive ? effectChain[effectIndex] : nullptr;
			if (!effect || !effect->IsActive())
			{
				continue;
			}

			doubleBufferRequest->Swap(); // current written goes to read and we are ready to write from a shader

			const GLuint srcTex = doubleBuffer->GetColorObject(doubleBufferRequest->GetReadAttachment());
			const GLuint depthTex = doubleBuffer->GetDepthObject();
			
			PostEffectRenderContext renderContext;
			renderContext.buffers = buffers;
			renderContext.srcTextureId = srcTex;
			renderContext.depthTextureId = depthTex;
			renderContext.width = w;
			renderContext.height = h;
			renderContext.targetFramebuffer = doubleBuffer;
			renderContext.colorAttachment = doubleBufferRequest->GetWriteAttachment();
			renderContext.generateMips = generateMips;
			renderContext.userTextureSlot = CommonEffect::UserSamplerSlot;
			renderContext.isHistoryAllowed = true;
			std::copy(std::begin(maskTextureIds), std::end(maskTextureIds), std::begin(renderContext.maskTextureIds));
			renderContext.boundMaskTextureId = globalMaskTextureId;

			effect->Render(renderContext, effectContextProxy);
		}

		lSuccess = true;
	}

	// optional. send a preview packet if applied (rate - compress 25-30 frames per second)
	if (mSettings->OutputPreview)
	{
		SendPreview(buffers, systime);
	}

	// unbind additional texture slots (from depth, masks)

	if (data.isDepthSamplerBound)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::DepthSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	if (data.isLinearDepthSamplerBound)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::LinearDepthSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	if (data.isWorldNormalSamplerBound)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::WorldNormalSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, 0);
	}
	if (data.isMaskTextureBound)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::MaskSamplerSlot);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	glActiveTexture(GL_TEXTURE0);
	return lSuccess;
}