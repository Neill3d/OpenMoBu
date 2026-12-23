/**	\file	posteffect_contextmobu.cpp

Sergei <Neill3d> Solokhin 2025-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include "posteffect_contextmobu.h"

#include <algorithm>
#include <limits>
#include <ctime>

#include "posteffect_chain.h"
#include "shaderproperty_storage.h"
#include "standardeffectcollection.h"


PostEffectContextMoBu::PostEffectContextMoBu(FBCamera* cameraIn,
	FBComponent* userObjectIn, 
	PostPersistentData* postProcessDataIn, 
	FBEvaluateInfo* pEvaluateInfoIn, 
	StandardEffectCollection* effectCollectionIn,
	const PostEffectContextProxy::Parameters& parametersIn)
		: postProcessData(postProcessDataIn)
		, standardEffects(effectCollectionIn)
		, effectChain(postProcessDataIn)
{
	UpdateContextParameters(mCache[0], cameraIn, pEvaluateInfoIn, parametersIn);
	mCache[1] = mCache[0];
}

StandardEffectCollection* PostEffectContextMoBu::GetEffectCollection() const noexcept
{
	return standardEffects;
}

const PostEffectContextProxy::Cache& PostEffectContextMoBu::GetReadCache() const
{
	const PostEffectContextProxy::Cache& c = mCache[mReadIndex.load(std::memory_order_acquire)];
	return c;
}
PostEffectContextProxy::Cache& PostEffectContextMoBu::GetWriteCache()
{
	const uint32_t writeIndex = 1 - mReadIndex.load(std::memory_order_acquire);
	return mCache[writeIndex];
}
void PostEffectContextMoBu::SwapCacheIndices()
{
	mReadIndex.fetch_xor(1, std::memory_order_acq_rel);
}

PostPersistentData* PostEffectContextMoBu::GetPostProcessData() const
{ 
	return postProcessData; 
}

const PostEffectChain* PostEffectContextMoBu::GetFXChain() const 
{ 
	return &effectChain; 
}
PostEffectChain* PostEffectContextMoBu::GetFXChain() { 
	return &effectChain; 
}
const ShaderPropertyStorage* PostEffectContextMoBu::GetShaderPropertyStorage() const 
{ 
	return &shaderPropertyStorage; 
}
ShaderPropertyStorage* PostEffectContextMoBu::GetShaderPropertyStorage() 
{ 
	return &shaderPropertyStorage; 
}

void PostEffectContextMoBu::UpdateContextParameters(PostEffectContextProxy::Cache& cacheOut, FBCamera* cameraIn, FBEvaluateInfo* pEvaluateInfoIn, const PostEffectContextProxy::Parameters& parametersIn)
{
	cacheOut.camera = cameraIn;
	cacheOut.parameters = parametersIn;
	PrepareCache(cacheOut, cameraIn, pEvaluateInfoIn);
}

void PostEffectContextMoBu::Evaluate(
	FBEvaluateInfo* pEvaluateInfoIn, 
	FBCamera* cameraIn, 
	const PostEffectContextProxy::Parameters& parametersIn)
{
	UpdateContextParameters(GetWriteCache(), cameraIn, pEvaluateInfoIn, parametersIn);
	
	PostEffectContextProxy proxy(
		cameraIn,
		pEvaluateInfoIn,
		standardEffects,
		postProcessData,
		&effectChain,
		&shaderPropertyStorage.GetWriteEffectMap(),
		GetWriteCache());

	effectChain.Evaluate(&proxy);
}

void PostEffectContextMoBu::Synchronize()
{
	SwapCacheIndices();
	effectChain.Synchronize();
	shaderPropertyStorage.CommitWrite(0);
}

void PostEffectContextMoBu::ChangeContext()
{
	mRenderMotion = RenderMotionState();
	effectChain.ChangeContext();
	shaderPropertyStorage.Clear();
}

bool PostEffectContextMoBu::IsReadyToRender() const
{
	return effectChain.IsReadyToRender();
}

bool PostEffectContextMoBu::IsAnyReloadShadersRequested() const
{
	if (!standardEffects || !postProcessData)
	{
		return false;
	}

	return (standardEffects->IsNeedToReloadShaders()
		|| postProcessData->IsNeedToReloadShaders(false)
		|| postProcessData->IsExternalReloadRequested());
}

bool PostEffectContextMoBu::ReloadShaders()
{
	if (!standardEffects || !postProcessData)
	{
		return false;
	}

	// standard effects
	constexpr const bool propagateToUserEffects = false;
	if (postProcessData->IsNeedToReloadShaders(propagateToUserEffects)
		|| standardEffects->IsNeedToReloadShaders())
	{
		postProcessData->DoReloadShaders();
		standardEffects->ChangeContext();
		effectChain.ChangeContext();
		if (!standardEffects->ReloadShaders())
		{
			return false;
		}
	}

	// user effects
	// NOTE: a broken user shader must not stop the post processing as a whole, that effect reports an error
	//  in its Status property and is skipped in the chain. The request flag is always consumed here,
	//  otherwise the context would be waiting for the reload forever.

	if (postProcessData->IsExternalReloadRequested())
	{
		postProcessData->ReloadUserEffects();
	}

	return true;
}

bool PostEffectContextMoBu::Render(FBEvaluateInfo* pEvaluateInfoIn, PostEffectBuffers* buffers)
{
	if (!effectChain.IsReadyToRender())
	{
		return false;
	}

	const PostEffectContextProxy::Cache& cache = GetReadCache();
	const double time = cache.parameters.localTime;

	PostEffectContextProxy proxy(
		cache.camera,
		pEvaluateInfoIn,
		standardEffects,
		postProcessData,
		&effectChain,
		&shaderPropertyStorage.GetReadEffectMap(),
		cache);

	UpdateRenderMotion(cache);
	proxy.SetPrevFrameModelViewProjMatrixF(mRenderMotion.prevFrameModelViewProj);

	return effectChain.Render(buffers, time, &proxy);
}

void PostEffectContextMoBu::UpdateRenderMotion(const PostEffectContextProxy::Cache& cache)
{
	// NOTE: prevFrameModelViewProj is the camera one animation frame before the current time. The real-time playback
	//  draws the viewer at its own rate (several draws per animation frame, or dropped frames), so the matrix
	//  is interpolated between the rendered frames around that time. A motion over a fixed time is stable,
	//  a motion between two draws close in time would be amplified with all its noise.
	//  A redraw of the same time (a pause, an idle redraw) keeps the matrix, so a paused frame looks like
	//  the same frame in a file render. Any other change (a jump, a step back, a camera change, a camera moved
	//  during a pause) starts a new motion, the current matrix is used then (no motion)

	RenderMotionState& state = mRenderMotion;
	std::vector<RenderMotionState::Sample>& samples = state.samples;

	const float* current = cache.modelViewProjF;
	const double localTime = cache.parameters.localTime;
	const double frameDuration = std::max(cache.parameters.frameDuration, 1e-6);

	const bool isSameCamera = !samples.empty() && state.camera == cache.camera;
	bool isReset = !isSameCamera;

	if (isSameCamera)
	{
		const RenderMotionState::Sample& last = samples.back();
		if (last.localTime == localTime)
		{
			if (std::equal(current, current + 16, last.modelViewProj))
			{
				return; // the same frame is drawn again
			}
			isReset = true; // the camera is moved without a playback
		}
		else
		{
			// NOTE: a small tolerance, a time of a frame is not exact in seconds
			const double timeStep = localTime - last.localTime;
			isReset = timeStep < 0.0 || timeStep > frameDuration * (RenderMotionState::MAX_FRAME_STEP + 0.01);
		}
	}

	if (isReset)
	{
		samples.clear();
	}

	RenderMotionState::Sample sample;
	sample.localTime = localTime;
	std::copy(current, current + 16, sample.modelViewProj);
	if (samples.size() >= RenderMotionState::MAX_SAMPLES)
	{
		samples.erase(samples.begin());
	}
	samples.push_back(sample);
	state.camera = cache.camera;

	// keep one sample at or before the target time, the samples after it are needed for the next frames
	const double targetTime = localTime - frameDuration;
	while (samples.size() > 2 && samples[1].localTime <= targetTime)
	{
		samples.erase(samples.begin());
	}

	if (samples.size() < 2)
	{
		std::copy(current, current + 16, state.prevFrameModelViewProj);
		return;
	}

	const RenderMotionState::Sample& a = samples[0];
	const RenderMotionState::Sample& b = samples[1];

	if (a.localTime <= targetTime)
	{
		// the target time is between the two oldest samples
		const double span = b.localTime - a.localTime;
		const float t = (span > 0.0) ? static_cast<float>((targetTime - a.localTime) / span) : 1.0f;
		for (int i = 0; i < 16; ++i)
		{
			state.prevFrameModelViewProj[i] = a.modelViewProj[i] + (b.modelViewProj[i] - a.modelViewProj[i]) * t;
		}
	}
	else
	{
		// the motion has started less than a frame ago, the oldest sample is the best we have (a shorter motion, no extrapolation)
		std::copy(a.modelViewProj, a.modelViewProj + 16, state.prevFrameModelViewProj);
	}
}


void PostEffectContextMoBu::PrepareCache(PostEffectContextProxy::Cache& cacheOut, FBCamera* camera, FBEvaluateInfo* pEvaluateInfoIn)
{
	if (!camera)
	{
		// NOTE: the cache is double buffered, reset camera values to "no camera" defaults
		//  instead of keeping the values from two frames ago
		PostEffectContextProxy::Cache defaults;
		defaults.parameters = cacheOut.parameters;
		defaults.userObject = cacheOut.userObject;
		cacheOut = defaults;
		PrepareDate(cacheOut);
		return;
	}

	PrepareDate(cacheOut);

	double zNear{ 1.0 }, zFar{ 1000.0 };
	camera->NearPlaneDistance.GetData(&zNear, sizeof(double), pEvaluateInfoIn);
	camera->FarPlaneDistance.GetData(&zFar, sizeof(double), pEvaluateInfoIn);
	cacheOut.zNear = static_cast<float>(zNear);
	cacheOut.zFar = static_cast<float>(zFar);

	FBCameraType cameraType{ FBCameraType::kFBCameraTypePerspective };
	camera->Type.GetData(&cameraType, sizeof(FBCameraType), pEvaluateInfoIn);
	cacheOut.isCameraOrtho = (cameraType == FBCameraType::kFBCameraTypeOrthogonal);

	camera->GetVector(cacheOut.cameraPosition, kModelTranslation, true, pEvaluateInfoIn);
	for (int i = 0; i < 3; ++i)
		cacheOut.cameraPositionF[i] = static_cast<float>(cacheOut.cameraPosition[i]);

	// NOTE: during the playback GetCameraMatrix (model-view, model-view-projection) can return the matrix of
	//  an earlier evaluation (on ~3% of the draws), while the camera transform is evaluated for this frame.
	//  A motion between such frames is uneven, the model-view matrix is built from the evaluated camera transform
	//  instead. It matches GetCameraMatrix on the other draws
	camera->GetCameraMatrix(cacheOut.projection, FBCameraMatrixType::kFBProjection, pEvaluateInfoIn);

	ComputeModelView(cacheOut.modelView, camera, cacheOut.cameraPosition, pEvaluateInfoIn);
	FBMatrixMult(cacheOut.modelViewProj, cacheOut.projection, cacheOut.modelView);
	FBMatrixInverse(cacheOut.invModelViewProj, cacheOut.modelViewProj);

	for (int i = 0; i < 16; ++i)
	{
		cacheOut.modelViewF[i] = static_cast<float>(cacheOut.modelView[i]);
		cacheOut.projectionF[i] = static_cast<float>(cacheOut.projection[i]);
		cacheOut.modelViewProjF[i] = static_cast<float>(cacheOut.modelViewProj[i]);
		cacheOut.invModelViewProjF[i] = static_cast<float>(cacheOut.invModelViewProj[i]);
		// NOTE: no motion during the evaluation, see UpdateRenderMotion for the rendered frames
		cacheOut.prevFrameModelViewProjF[i] = cacheOut.modelViewProjF[i];
	}

	ComputeCameraLens(cacheOut.cameraLens, camera, cacheOut.modelView, cacheOut.projection,
		cacheOut.parameters.h, cacheOut.isCameraOrtho, pEvaluateInfoIn);
}

void PostEffectContextMoBu::ComputeModelView(FBMatrix& modelViewOut, FBCamera* camera, const FBVector3d& position, FBEvaluateInfo* pEvaluateInfoIn)
{
	// a world transform of the camera without a scale
	FBMatrix world;
	// NOTE: FBCamera has its own GetMatrix in 2017-2018 which hides the model one
	static_cast<FBModel*>(camera)->GetMatrix(world, kModelRotation, true, pEvaluateInfoIn);
	world[12] = position[0];
	world[13] = position[1];
	world[14] = position[2];
	world[15] = 1.0;

	FBMatrix worldToCamera;
	FBMatrixInverse(worldToCamera, world);

	// a MotionBuilder camera looks along its local +X axis with +Y up and +Z right,
	//  the OpenGL view space looks along -Z with +Y up and +X right
	FBMatrix cameraToView;
	for (int i = 0; i < 16; ++i)
		cameraToView[i] = 0.0;
	cameraToView[2 * 4 + 0] = 1.0;  // view x = camera z
	cameraToView[1 * 4 + 1] = 1.0;  // view y = camera y
	cameraToView[0 * 4 + 2] = -1.0; // view z = -camera x
	cameraToView[15] = 1.0;

	FBMatrixMult(modelViewOut, cameraToView, worldToCamera);
}

void PostEffectContextMoBu::PrepareDate(PostEffectContextProxy::Cache& cacheOut)
{
	std::time_t now = std::time(nullptr);
	std::tm localTime;
	localtime_s(&localTime, &now);  // now should be of type std::time_t

	const float secondsSinceMidnight = static_cast<float>(localTime.tm_hour * 3600 + localTime.tm_min * 60 + localTime.tm_sec);
	cacheOut.iDate[0] = static_cast<float>(localTime.tm_year + 1900);
	cacheOut.iDate[1] = static_cast<float>(localTime.tm_mon + 1);
	cacheOut.iDate[2] = static_cast<float>(localTime.tm_mday);
	cacheOut.iDate[3] = secondsSinceMidnight;
}