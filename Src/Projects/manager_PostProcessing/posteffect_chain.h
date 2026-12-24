#pragma once

// posteffect_chain.h
/*
Sergei <Neill3d> Solokhin 2018-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE
*/

//--- SDK include
#include <fbsdk/fbsdk.h>

#include "GL/glew.h"

#include "graphics_framebuffer.h"
#include "postpersistentdata.h"
#include "posteffect_buffers.h"
#include "shaderproperty_storage.h"

#include "glslShaderProgram.h"
#include "Framebuffer.h"

#include "posteffectshader_bilateral_blur.h"
#include "posteffectshader_mix.h"

#include <atomic>
#include <memory>
#include <bitset>
#include <unordered_map>

// forward
class PostEffectBuffers;
class StandardEffectCollection;
class PostEffectContextMoBu;

/// <summary>
/// chain of post processing effects, apply effects in an order
/// </summary>
class PostEffectChain
{
public:
	PostEffectChain(PostPersistentData* pData);
	virtual ~PostEffectChain() = default;

	void Evaluate(PostEffectContextProxy* effectContextProxy);
	void Synchronize();

	void ChangeContext();
	/// drop the prepared chains of both buffers, they keep raw pointers to effects that could be destroyed
	///  (a deleted user effect object), the frame is not rendered until a next evaluation prepares a new chain
	/// NOTE: call it with the evaluation locked, the evaluation thread writes into the render data
	void ResetRenderData();
	/// w,h - local buffer size for processing, pCamera - current pane camera for processing
	bool IsReadyToRender() const;

	// diagnostics: a camera has been evaluated for the chain, and the data for rendering is ready
	bool HasEvaluatedCamera() const { return mLastCamera.load(std::memory_order_acquire) != nullptr; }
	bool IsActiveDataReady() const { return mRenderData[mActiveDataIndex.load(std::memory_order_acquire)].isReady; }

	bool BeginFrame(PostEffectBuffers* buffers);

	/// <summary>
	/// render each effect with a defined order
	/// </summary>
	bool Render(
		PostEffectBuffers* buffers, 
		double systemTime, 
		PostEffectContextProxy* effectContextProxy);

	bool IsCompressedDataReady() const
	{
		return mIsCompressedDataReady;
	}

	void SetPersistenceData(PostPersistentData* pData)
	{
		mSettings = pData;
	}
	
	PingPongData& GetPingPongData() { return mDoubleBufferPingPongData; }
	PingPongData* GetPingPongDataPtr() { return &mDoubleBufferPingPongData; }

protected:

	HdlFBPlugTemplate<PostPersistentData>	mSettings;
	std::atomic<FBCamera*> mLastCamera{ nullptr };

	// shaders to evaluate
	struct RenderData
	{
		// prepared effects to be processed during render
		std::vector<PostEffectBufferShader*>		mChain; 
		//! a token per mChain entry, an effect could be destroyed after the evaluation (a deleted user effect object)
		std::vector<std::weak_ptr<const void>>		mChainLifetimes;
		
		bool isReady = false;

		bool isMaskTextureBound = false;
		bool isMaskBlurRequested = false;
		bool isMaskMixRequested = false;

		bool maskRenderFlags[PostPersistentData::NUMBER_OF_MASKS] = { false, false, false, false };
		std::unordered_map<FBModel*, float> maskModelValues; //!< a value per masked model, written into the mask .g channel

		bool isDepthSamplerBound = false;
		bool isLinearDepthSamplerBound = false;
		bool isWorldNormalSamplerBound = false;

		void Reset()
		{
			isReady = false;
			mChain.clear();
			mChainLifetimes.clear();
		}
	};

	std::array<RenderData, 2> mRenderData; // thread-safe double buffered from evaluation thread

	// 0 or 1, which buffer is currently “active”
	std::atomic<uint8_t>					mActiveDataIndex{ 0 };

	
	bool							mIsCompressedDataReady{ false };
	double							mLastCompressTime{ 0.0 };

	PingPongData					mDoubleBufferPingPongData;

private:
	
	static uint32_t DOUBLE_BUFFER_NAME_KEY;
	static uint32_t MASK_BUFFER_NAME_KEY;
	static uint32_t DEPTH_LINEAR_BUFFER_NAME_KEY;

	/// <summary>
	/// prepare /ref mChain order of effects for rendering
	/// blurAndMix - index of effect where bilateral blur is requested (SSAO)
	/// blurAndMix2 - index of effect where bilateral blur and mix is requested (Bloom for ColorCorrection)
	/// </summary>
	/// <returns>true if chain of effects is not empty</returns>
	bool PrepareChainOrder(std::vector<PostEffectBufferShader*>& chain, StandardEffectCollection* collection);

	FrameBuffer* RequestMaskFrameBuffer(PostEffectBuffers* buffers);
	void ReleaseMaskFrameBuffer(PostEffectBuffers* buffers);
	
	friend class MaskFramebufferRequestScope;

	FrameBuffer* RequestDoubleFrameBuffer(PostEffectBuffers* buffers);
	void ReleaseDoubleFrameBuffer(PostEffectBuffers* buffers);

	friend class DoubleFramebufferRequestScope;

	/// <summary>
	/// render a linear depth (for SSAO)
	/// @param effect with a shader to render a linear depth
	/// @param makeDownscale - if true, the depth will be downscaled to half-size
	/// </summary>
	void RenderLinearDepth(PostEffectBuffers* buffers, 
		PostEffectBufferShader* effect, 
		const GLuint depthId, 
		bool makeDownscale, 
		PostEffectContextProxy* effectContextProxy);

	void RenderWorldNormals(PostEffectBuffers* buffers);

	/// <summary>
	/// when a blur is used in any of masks
	/// </summary>
	void BlurMasksPass(const int maskIndex, 
		PostEffectBuffers* buffers, 
		PostEffectShaderBilateralBlur* effect, 
		PostEffectContextProxy* effectContextProxy);

	/// <summary>
	/// mix masks = mask A * mask B
	///  result is written back to mask A color attachment
	/// </summary>
	void MixMasksPass(EffectShaderMix* shader, 
		const int maskindex, 
		const int maskIndex2, 
		PostEffectBuffers* buffers, 
		PostEffectContextProxy* effectContextProxy);

	/// <summary>
	/// send a packet with final post processed image
	/// </summary>
	void SendPreview(PostEffectBuffers* buffers, double systime);

	/// <summary>
	/// return true if there is any model with FXMaskingShader, so that we could render it into a masking texture
	/// </summary>
	bool HasAnyObjectMasked() const;

	/// <summary>
	/// return true if there is a model with FBMaskingShader, so that a defined mask channel there equal to a given one
	/// </summary>
	bool IsAnyObjectMaskedByMaskId(const EMaskingChannel maskId) const;

	/// <summary>
	/// the mask .g channel keeps the first material Emissive Factor divided by this scale (clamped to 0..1)
	/// </summary>
	static constexpr float MASK_VALUE_SCALE{ 4.0f };

	/// <summary>
	/// find mask channels used by the chain effects (built-in, user effects and effects connected as sources),
	///  fill mask render flags and per model mask values
	/// </summary>
	void PrepareMasks(RenderData& data, PostEffectContextProxy* effectContextProxy);
	void CollectMaskUsage(const PostEffectBufferShader* effect, PostEffectContextProxy* effectContextProxy,
		bool (&usedMasks)[PostPersistentData::NUMBER_OF_MASKS], const int depth) const;
	void CollectMaskModelValues(RenderData& data, FBEvaluateInfo* evaluateInfo);
	static float ComputeMaskModelValue(FBModel* model, FBEvaluateInfo* evaluateInfo);

	void RenderSceneMaskToTexture(GLSLShaderProgram* shader, const int maskIndex, PostPersistentData::SMaskProperties& maskProps, 
		PostEffectBuffers* buffers, const RenderData& data, const GLuint sceneDepthId);
};


/// <summary>
/// a local scope of request / release of framebuffer with MAX_MASKS (4) color attachment for masking
///  + 1 color attachment for intermediate processing
/// </summary>
class MaskFramebufferRequestScope
{
public:
	MaskFramebufferRequestScope(PostEffectChain* effectChainIn, PostEffectBuffers* buffersIn)
		: effectChain(effectChainIn)
		, buffers(buffersIn)
	{
		maskFB = effectChain->RequestMaskFrameBuffer(buffers);
	}

	FrameBuffer* GetFrameBufferPtr() { return maskFB; }

	FrameBuffer* operator->() {
		return maskFB;
	}

	FrameBuffer& operator*() {
		return *maskFB;
	}

	virtual ~MaskFramebufferRequestScope()
	{
		effectChain->ReleaseMaskFrameBuffer(buffers);
	}

private:
	PostEffectChain* effectChain;
	PostEffectBuffers* buffers;

	FrameBuffer* maskFB;
};

/// <summary>
/// a local scope of request / release of framebuffer with 2 color attachments and FramebufferPingPongHelper
/// </summary>
class DoubleFramebufferRequestScope
{
public:
	DoubleFramebufferRequestScope(PostEffectChain* effectChainIn, PostEffectBuffers* buffersIn)
		: effectChain(effectChainIn)
		, buffers(buffersIn)
		, doubleFB(*effectChain->RequestDoubleFrameBuffer(buffers))
		, pingPongHelper(doubleFB, effectChain->GetPingPongData())
	{}

	FramebufferPingPongHelper* GetPtr() { return &pingPongHelper; }

	FramebufferPingPongHelper* operator->() {
		return &pingPongHelper;
	}

	FramebufferPingPongHelper& operator*() {
		return pingPongHelper;
	}

	virtual ~DoubleFramebufferRequestScope()
	{
		effectChain->ReleaseDoubleFrameBuffer(buffers);
	}

private:
	PostEffectChain* effectChain;
	PostEffectBuffers* buffers;

	FrameBuffer& doubleFB;
	FramebufferPingPongHelper pingPongHelper;
};