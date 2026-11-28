
#pragma once

/** \file   PostProcessContextData.h

Sergei <Neill3d> Solokhin 2022-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- SDK include
#include <fbsdk/fbsdk.h>
#include <map>
#include <limits>
#include <filesystem>
#include <mutex>

#include "GL/glew.h"

#include "graphics_framebuffer.h"
#include "postpersistentdata.h"

#include "glslShaderProgram.h"
#include "Framebuffer.h"

#include "postprocessing_fonts.h"
#include "posteffect_buffers.h"
#include "posteffect_chain.h"
#include "posteffect_context.h"
#include "standardeffectcollection.h"
#include "shaderproperty_storage.h"

// keep track of begining / end render and recursive renders
struct RenderFrameGate
{
public:

	void Enter();
	void Leave();
	void Reset();

	bool IsFirstEnter() const;
	int GetEnterId() const { return mEnterId; }

	size_t mFrameId{ 0 };
	int mEnterId{ 0 };
};

/// <summary>
/// All post process render data for an ogl context
/// </summary>
struct PostProcessContextData
{
public:
	static const int MAX_PANE_COUNT = 4;

	FBTime				mStartSystemTime;
	double				mLastSystemTime{ std::numeric_limits<double>::max() };
	double				mLastLocalTime{ std::numeric_limits<double>::max() };

	bool			mIsTimeInitialized{ false };

	//
	int				mEvaluatePaneCount{ 0 }; // @see mEvaluatePanes
	int				mRenderPaneCount{ 0 }; // @see mRenderPanes
	//!< the scene generation when the render panes were collected (render thread), see SceneGeneration
	uint32_t		mRenderPanesGeneration{ 0 };
	//!< the scene generation of the evaluation panes, an older one means pane cameras and post process data could be destroyed
	uint32_t		mEvaluatePanesGeneration{ 0 };
	
	int				mSchematicViewIndex{ -1 }; // -1 in case there is no pane with schematic view
	//! the context renders a video (file rendering), see SetVideoRendering
	std::atomic<bool> mVideoRendering{ false };
	//! changes when a video rendering starts or ends, effect histories of one session are not valid in another
	std::atomic<uint32_t> mRenderSession{ 0 };
	//! evaluation of the effect contexts, the evaluation thread and the video frame preparation (render thread) must not overlap
	std::mutex		mEvaluateMutex;
	bool			mHasPostProcessing = false;
	std::atomic<bool> isReadyToEvaluate{ false };
	std::atomic<bool> isNeedToResetPaneSettings{ false };

	int				mViewport[4];		// x, y, width, height
	int				mViewerViewport[4];

	RenderFrameGate mFrameGate;

	// number of entering in render callback
	constexpr static int MAX_ATTACH_STACK = 10;
	GLint			mAttachedFBO[MAX_ATTACH_STACK]{ 0 };

	std::atomic<uint64_t> mSyncFrameStamp{ 0 };
	uint64_t mRenderFrameStamp{ 0 };

	//
	MainFrameBuffer						mMainFrameBuffer;

	std::unique_ptr<GLSLShaderProgram>	mShaderSimple;	//!< for simple blit quads on a screen

	struct SPaneData
	{
		PostEffectContextMoBu* fxContext{ nullptr };
		PostPersistentData* data{ nullptr };
		FBCamera* camera{ nullptr };
		int paneIndex{ -1 };

		bool hasValidCamera = false;
		bool isCameraChanged = false;
		bool hasPostProcess = false;

		bool IsValid() const
		{
			return (fxContext != nullptr) && (data != nullptr) && (camera != nullptr);
		}

		void Clear()
		{
			fxContext = nullptr;
			data = nullptr;
			camera = nullptr;
			paneIndex = -1;
			hasValidCamera = false;
			isCameraChanged = false;
			hasPostProcess = false;
		}
	};
	
	SPaneData	mEvaluatePanes[MAX_PANE_COUNT];	//!< choose a propriate settings according to a pane camera
	SPaneData	mRenderPanes[MAX_PANE_COUNT];
	std::array<std::unique_ptr<PostEffectContextMoBu>, MAX_PANE_COUNT> mFXContexts; //!< temporary contexts for each pane
	std::array<std::unique_ptr<PostEffectContextMoBu>, MAX_PANE_COUNT> mPendingFXContexts;

	// for each persistent data object we have a separate post fx context
	//std::unordered_map<PostPersistentData*, std::unique_ptr<PostEffectContextMoBu>>	mPostFXContextsMap;

	// build-in effects collection to be re-used per effect chain
	StandardEffectCollection standardEffectsCollection;

	// if each pane has different size (in practice should be not more then 2
	std::array< std::unique_ptr<PostEffectBuffers>, MAX_PANE_COUNT> mPaneEffectBuffers;
	
	void    Init();
	
	// NOTE: the manager keeps the video rendering state, a video could be rendered in another gl context
	//  than the one that is current when the video rendering begins, so each context data picks up
	//  the state when it renders (see PostProcessingManager::OnPerFrameRenderingPipelineCallback)
	void SetVideoRendering(bool isVideoRendering);
	bool IsVideoRendering() const { return mVideoRendering.load(std::memory_order_acquire); }

	// block the evaluation of effect contexts (for example while property schemes are published in the UI thread)
	std::unique_lock<std::mutex> LockEvaluation() { return std::unique_lock<std::mutex>(mEvaluateMutex); }

	// drop the prepared effect chains of all pane contexts (see PostEffectChain::ResetRenderData)
	// NOTE: call it with the evaluation locked (see LockEvaluation)
	void ResetRenderedEffectChains();

	bool HasPostProcessing() const { return mHasPostProcessing; }
	void UpdatePostProcessingFlag();
	

	// run in custom thread to evaluate the processing data
	void	Evaluate(FBTime systemTime, FBTime localTime, FBEvaluateInfo* pEvaluateInfoIn);
	void	Synchronize();

	void	RenderBeforeRender();
	bool	RenderAfterRender(FBTime systemTime, FBTime localTime, FBEvaluateInfo* pEvaluateInfoIn);

	// thread-safe, atomic read the ready to evaluate flag
	bool IsReadyToEvaluate() const;
	// thread-safe, atomic update the ready to evaluate flag
	void SetReadyToEvaluate(bool ready);

	bool IsNeedToResetPaneSettings() const;
	void SetNeedToResetPaneSettings(bool reset);

	
	void ReloadShaders(PostPersistentData* data, PostEffectContextMoBu* fxContext,
		FBEvaluateInfo* pEvaluateInfoIn, FBCamera* pCamera, const PostEffectContextProxy::Parameters& contextParameters);

private:
    bool EmptyGLErrorStack();

	void PrepareEachPaneCamera();
	bool PrepareEachPanePersistanceData();
	void PrepareEachPaneContext();
	void PreparePaneBuffers();

	// manager shaders
	bool	LoadSimpleBlitShader();
	bool CheckShadersPath(const std::filesystem::path& basePath) const;
	void	FreeShaders();

	void	FreeBuffers();

	void PrepareContextParameters(PostEffectContextProxy::Parameters& contextParametersOut, FBTime systemTime, FBTime localTime) const;
	void PrepareContextParametersForCamera(PostEffectContextProxy::Parameters& contextParametersOut, FBCamera* pCamera, int nPane) const;

	void RenderPane(FBEvaluateInfo* pEvaluateInfoIn, 
		SPaneData& pane, 
		PostEffectBuffers* paneBuffers, 
		PostEffectContextProxy::Parameters& params,
		GLuint fboInOut);

	// video rendering is not a real-time, every frame has to be processed. The evaluation thread is not used for
	//  the video, each frame is prepared (shaders, property schemes, evaluation, buffers) right before its rendering
	void PrepareVideoFrame(FBEvaluateInfo* pEvaluateInfoIn,
		SPaneData& pane,
		PostEffectBuffers* paneBuffers,
		const PostEffectContextProxy::Parameters& params);

	void BuffersPoolCollection();

	// once we load file, we should reset pane user object pointers 
	// and wait for next PrepPaneSettings call
	void	ResetPaneSettings();

	void	DrawHUD(int panex, int paney, int panew, int paneh, int vieww, int viewh);
	void	DrawHUDRect(FBHUDRectElement *pElem, int panex, int paney, int panew, int paneh, int vieww, int viewh);
#if defined(HUD_FONT)
	void	DrawHUDText(FBHUDTextElement *pElem, CFont *pFont, int panex, int paney, int panew, int paneh, int vieww, int viewh);
#endif
	void	FreeFonts();


#if defined(HUD_FONT)
	std::vector<CFont*>					mElemFonts;
#endif
	std::vector<FBHUDRectElement*>		mRectElements;
	std::vector<FBHUDTextElement*>		mTextElements;

};


