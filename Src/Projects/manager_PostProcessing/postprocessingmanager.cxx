
/** \file   postprocessing_manager.cxx

	Sergei <Neill3d> Solokhin 2018-2026

	GitHub page - https://github.com/Neill3d/OpenMoBu
	Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- Class declaration
#include <Windows.h>
#include <filesystem>
#include <shared_mutex>
#include <vector>
#include "postprocessingmanager.h"
#include "posteffect_contextmobu.h"
#include "posteffect_shader_userobject.h"
#include "postprocessing_helper.h"
#include "shaderproperty_generation.h"
#include "gl_texture_trace.h"

//--- Registration defines
#define POSTPROCESSING_MANAGER__CLASS POSTPROCESSING_MANAGER__CLASSNAME
#define POSTPROCESSING_MANAGER__NAME  POSTPROCESSING_MANAGER__CLASSSTR

//--- FiLMBOX implementation and registration
FBCustomManagerImplementation(POSTPROCESSING_MANAGER__CLASS);  // Manager class name.
FBRegisterCustomManager(POSTPROCESSING_MANAGER__CLASS);         // Manager class name.

#define RENDER_HUD_RECT_TOP				"RectangleTop"
#define RENDER_HUD_RECT_BOTTOM			"RectangleBottom"

// track the state of OpenGL viewport context
std::map<HGLRC, std::unique_ptr<PostProcessContextData>>	PostProcessingManager::gContextMap;
static std::shared_mutex gContextMapMutex;

PostProcessingManager *gManager = nullptr;

// define new task cycle index
FBProfiler_CreateTaskCycle(PostProcessRenderer, 0.5f, 0.9f, 0.9f);


bool GRenderAfterRender()
{
	if (nullptr != gManager && !gManager->skipRender)
	{
		return gManager->ExternalRenderAfterRender();
	}

	return false;
}

PostProcessingManager* GetPostProcessingManager()
{
	return gManager;
}

/*
source: DEBUG_SOURCE_X where X may be API,
SHADER_COMPILER, WINDOW_SYSTEM,
THIRD_PARTY, APPLICATION, OTHER
type: DEBUG_TYPE_X where X may be ERROR,
MARKER, OTHER, DEPRECATED_BEHAVIOR,
UNDEFINED_BEHAVIOR, PERFORMANCE,
PORTABILITY, {PUSH, POP}_GROUP
severity: DEBUG_SEVERITY_{HIGH, MEDIUM},
DEBUG_SEVERITY_{LOW, NOTIFICATION}
*/
void DebugOGL_Callback(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const char *message, const void*userParam)
{
	if (type == GL_DEBUG_TYPE_ERROR)
	{
		LOGE(">> ERROR!\n");
		LOGE("debug message - %s\n", message);
	}
}

/************************************************
 *  FiLMBOX Creation
 ************************************************/
bool PostProcessingManager::FBCreate()
{
	//
	// Register task cycle index in profiler.
	//
	FBProfiling_SetupTaskCycle(PostProcessRenderer);

	gManager = this;

	mLastSendTimeSecs = 0.0;

	mFirstRun = true;
	
	mIsSynced = false;

	mLastSyncTime = FBTime::Zero;
	mSyncDuration = FBTime(0, 0, 2);

#if BROADCAST_PREVIEW == 1
	mSendPreview = false;
	mSocketPort = 8885;
	mSendAddress.Set(192, 168, 0, 133, 8887);
#endif
	
	mSocketSender = nullptr;
	mSocketRecv = nullptr;

	mDoVideoClipTimewrap = false;
	skipRender = false;

    return true;
}

/************************************************
 *  FiLMBOX Destruction.
 ************************************************/
void PostProcessingManager::FBDestroy()
{
    // Free any user memory here.
	gManager = nullptr;
}


/************************************************
 *  Execution callback.
 ************************************************/
bool PostProcessingManager::Init()
{
	glewInit();

	//
#ifdef OGL_DEBUG
	glEnable(GL_DEBUG_OUTPUT);
	glDebugMessageCallback(DebugOGL_Callback, nullptr);
#endif

	LoadShaderTextInsertions();
    return true;
}

bool PostProcessingManager::Open()
{
	LOGV("PostProcessing: build %s %s, gl texture trace level %d (see POSTPROCESSING_GL_TRACE)\n", __DATE__, __TIME__, GLTrace::Level());

	FBApplication& application = FBApplication::TheOne();
	FBSystem& system = FBSystem::TheOne();
	FBEvaluateManager& evaluateManager = FBEvaluateManager::TheOne();

	application.OnFileNew.Add(this, (FBCallback)&PostProcessingManager::EventFileNewBegin);
	application.OnFileNewCompleted.Add(this, (FBCallback)&PostProcessingManager::EventFileNew);
	application.OnFileMerge.Add(this, (FBCallback)&PostProcessingManager::EventFileMerge);
	application.OnFileOpen.Add(this, (FBCallback)&PostProcessingManager::EventFileOpen);
	application.OnFileOpenCompleted.Add(this, (FBCallback)&PostProcessingManager::EventFileOpenComplete);
#if(PRODUCT_VERSION >= 2018)
	application.OnOverrideFileOpen.Add(this, (FBCallback)&PostProcessingManager::EventFileOpenOverride);
#endif

	system.Scene->OnChange.Add(this, (FBCallback)&PostProcessingManager::EventSceneChange);

	system.OnUIIdle.Add(this, (FBCallback)&PostProcessingManager::OnUIIdle);

	system.OnVideoFrameRendering.Add(this, (FBCallback)&PostProcessingManager::OnVideoFrameRendering);
	evaluateManager.OnEvaluationPipelineEvent.Add(this, (FBCallback)&PostProcessingManager::OnPerFrameEvaluationPipelineCallback);
	evaluateManager.OnSynchronizationEvent.Add(this, (FBCallback)&PostProcessingManager::OnPerFrameSynchronizationCallback);
	evaluateManager.OnRenderingPipelineEvent.Add(this, (FBCallback)&PostProcessingManager::OnPerFrameRenderingPipelineCallback);

    return true;
}

void PostProcessingManager::LoadShaderTextInsertions()
{
	constexpr const char* KEYWORD_HEADER{ "INSERT: HEADER" };
	constexpr const char* KEYWORD_IMAGE_CROP{ "INSERT: APPLY_IMAGE_CROP" };
	constexpr const char* KEYWORD_MASKING{ "INSERT: APPLY_MASKING" };

	const std::filesystem::path INSERT_HEADER{ L"GLSL/insert_header.glslf" };
	const std::filesystem::path INSERT_IMAGE_CROP{ L"GLSL/insert_image_crop.glslf" };
	const std::filesystem::path INSERT_MASKING{ L"GLSL/insert_masking.glslf" };

	const auto loadInsertion = [](const char* keyword, const std::filesystem::path& requestedPath)
	{
		const auto filePath = FindEffectLocation(requestedPath);

		if (!filePath)
		{
			LOGE("Failed to locate shader insertion: %ls\n", requestedPath.c_str());
			return;
		}

		if (!GLSLShaderProgram::AddTextInsertionFromFile(keyword, *filePath))
		{
			LOGE("Failed to load shader insertion: %ls\n", filePath->c_str());
		}
	};

	loadInsertion(KEYWORD_HEADER, INSERT_HEADER);
	loadInsertion(KEYWORD_IMAGE_CROP, INSERT_IMAGE_CROP);
	loadInsertion(KEYWORD_MASKING, INSERT_MASKING);
}

void PostProcessingManager::LoadConfig()
{
	// 
	{
		FBConfigFile	lConfig("@PATCHES.txt");

		char buffer[64] = { 0 };
		sprintf_s(buffer, sizeof(char)* 64, "True");
		const char *cbuffer = buffer;
		bool lStatusAuto = lConfig.GetOrSet("Video Clip Timewrap", "Enable", cbuffer, "Put True/False to enable a video clip timewrap feature");

		if (true == lStatusAuto)
		{
			mDoVideoClipTimewrap = (0 == strcmp(cbuffer, "True"));
		}
	}
#if BROADCAST_PREVIEW == 1
	// read a preview udp config
	{
	FBConfigFile	lConfig("@PostProcessing.txt");
	FBString groupName("Send Preview");

	char buffer[64] = { 0 };
	sprintf_s(buffer, sizeof(char)* 64, "False");
	const char *cbuffer = buffer;
	bool lStatusAuto = lConfig.GetOrSet(groupName, "Enable", cbuffer, "Put True/False to send a preview by UDP");

	if (true == lStatusAuto)
	{
		mSendPreview = (0 == strcmp(cbuffer, "True"));
	}

	//
	sprintf_s(buffer, sizeof(char)* 64, "8885");
	cbuffer = buffer;
	lStatusAuto = lConfig.GetOrSet(groupName, "Port", cbuffer, "Defines a UDP socket port");

	if (true == lStatusAuto)
	{
		mSocketPort = atoi(cbuffer);
	}

	//
	sprintf_s(buffer, sizeof(char)* 64, "192.168.0.133");
	cbuffer = buffer;
	lStatusAuto = lConfig.GetOrSet(groupName, "Destination", cbuffer, "Defines an address where to send");

	if (true == lStatusAuto)
	{
		struct sockaddr_in sock;
		int addrSize = sizeof(struct sockaddr_in);
		memset(&sock, 0, addrSize);
		sock.sin_family = AF_INET;

		int rc = WSAStringToAddress((LPSTR)cbuffer, AF_INET, nullptr, (LPSOCKADDR)&sock, &addrSize);
		if (0 == rc)
		{
			mSendAddress.SetAddress(sock.sin_addr.S_un.S_un_b.s_b1, sock.sin_addr.S_un.S_un_b.s_b2, sock.sin_addr.S_un.S_un_b.s_b3,
				sock.sin_addr.S_un.S_un_b.s_b4);
		}
	}

	//
	sprintf_s(buffer, sizeof(char)* 64, "8886");
	cbuffer = buffer;
	lStatusAuto = lConfig.GetOrSet(groupName, "DestPort", cbuffer, "Defines a destination port");

	if (true == lStatusAuto)
	{
		int destport = atoi(cbuffer);
		mSendAddress.SetPortOnly(destport);
	}

}
#endif
}

void PostProcessingManager::OnUIIdle(HISender pSender, HKEvent pEvent)
{
	// a fallback for a merge (no completed event) and a cancelled file new / open,
	//  the file operations run in the UI thread, so an idle means the operation is over
	EndSceneChange();

	if (mFirstRun)
	{
		mFirstRun = false;

		//
		LoadConfig();

#if BROADCAST_PREVIEW == 1
		// open a socket
		if (nullptr == mSocketSender)
		{
			bool ret = OpenSocket(mSocketPort, mSocketPort, false);
			if (false == ret)
			{
				mSendPreview = false;
				mIsSynced = false;
				return;
			}
		}
#endif
	}

	mUIThreadId.store(GetCurrentThreadId());

	// rebuilt shader property schemes make, remove and associate FBProperties
	PublishPendingSchemes();

	// a selected variation of a user effect could be changed (or animated), show properties that it uses
	EffectShaderUserObject::UpdateAllVariationPropertiesVisibility();

	//
#if BROADCAST_PREVIEW == 1
	if (mSendPreview && nullptr != mSocketRecv)
	{
		FBTime sysTime(mSystem.SystemTime);

		if (mIsSynced)
		{
			if (sysTime - mLastSyncTime > mSyncDuration)
			{
				mIsSynced = false;
			}
		}
		
		// look for a registration packet to start sending images
		Network::Address address;
		int bytes_read = ((Network::Socket*)mSocketRecv)->Receive(address, mSendBuffer, MAX_UDP_BUFFER_SIZE);
		if (bytes_read > 3)
		{
			if (Network::CheckMagicNumber(mSendBuffer))
			{
				Network::CPacketHeader *pHeader = (Network::CPacketHeader*) mSendBuffer;

				if (PACKET_REASON_REGISTER == pHeader->reason
					|| PACKET_REASON_FEEDBACK == pHeader->reason)
				{
					mIsSynced = true;
					mSendAddress = address;
					mSendAddress.SetPortOnly(8886);
					mLastSyncTime = sysTime;
				}
			}
		}
	}
#endif
}

void PostProcessingManager::PublishPendingSchemes()
{
	if (!PostEffectBufferShader::HasPendingSchemes())
		return;

	// NOTE: making and removing FBProperties is a UI change, it must happen in the UI thread (here),
	//  and the evaluation thread reads the published schemes and their FBProperties, so the evaluation
	//  of every context is blocked while publishing
	std::shared_lock rlock(gContextMapMutex);

	std::vector<std::unique_lock<std::mutex>> evaluationLocks;
	evaluationLocks.reserve(gContextMap.size());
	for (auto& contextPair : gContextMap)
	{
		if (contextPair.second)
		{
			evaluationLocks.emplace_back(contextPair.second->LockEvaluation());
		}
	}

	PostEffectBufferShader::PublishPendingSchemes();
}

bool PostProcessingManager::Clear()
{
    return true;
}

bool PostProcessingManager::Close()
{
	FBSystem& system = FBSystem::TheOne();
	FBEvaluateManager& evaluateManager = FBEvaluateManager::TheOne();
	FBApplication& application = FBApplication::TheOne();

	system.OnUIIdle.Remove(this, (FBCallback)&PostProcessingManager::OnUIIdle);

	evaluateManager.OnEvaluationPipelineEvent.Remove(this, (FBCallback)&PostProcessingManager::OnPerFrameEvaluationPipelineCallback);
	evaluateManager.OnSynchronizationEvent.Remove(this, (FBCallback)&PostProcessingManager::OnPerFrameSynchronizationCallback);
	evaluateManager.OnRenderingPipelineEvent.Remove(this, (FBCallback)&PostProcessingManager::OnPerFrameRenderingPipelineCallback);
	application.OnFileNew.Remove(this, (FBCallback)&PostProcessingManager::EventFileNewBegin);
	application.OnFileNewCompleted.Remove(this, (FBCallback)&PostProcessingManager::EventFileNew);
	application.OnFileMerge.Remove(this, (FBCallback)&PostProcessingManager::EventFileMerge);
	application.OnFileOpen.Remove(this, (FBCallback)&PostProcessingManager::EventFileOpen);
	application.OnFileOpenCompleted.Remove(this, (FBCallback)&PostProcessingManager::EventFileOpenComplete);
#if(PRODUCT_VERSION >= 2018)
	application.OnOverrideFileOpen.Remove(this, (FBCallback)&PostProcessingManager::EventFileOpenOverride);
#endif
	system.Scene->OnChange.Remove(this, (FBCallback)&PostProcessingManager::EventSceneChange);
	system.OnVideoFrameRendering.Remove(this, (FBCallback)&PostProcessingManager::OnVideoFrameRendering);

	//CloseSocket();

	// NOTE: context data (gl buffers, shaders, effect contexts) is intentionally not destroyed. Otherwise it would be
	//  destroyed with the static map when the plugin is unloaded, after gl contexts and the SDK are already shut down,
	//  and its destructors would call into them. It is also safe for a pipeline callback that could still be running.
	//  The process memory is released by the system on exit.
	mSyncContextData.store(nullptr, std::memory_order_release);
	mEvaluateContextData.store(nullptr, std::memory_order_release);
	{
		std::unique_lock wlock(gContextMapMutex);
		for (auto& contextPair : gContextMap)
		{
			contextPair.second.release();
		}
		gContextMap.clear();
	}

    return true;
}


void PostProcessingManager::StopEvaluationOfOutdatedPanes(bool isSceneChangeBegin)
{
	if (isSceneChangeBegin)
	{
		// NOTE: panes that the render thread collects during the change still point to the old scene components,
		//  the evaluation is off until the change ends (see EndSceneChange)
		SceneGeneration::BeginChange();
		skipRender = true;
	}

	// cached FBProperties of property schemes and evaluation panes (cameras, post process data) are not valid anymore
	SceneGeneration::Bump();

	std::vector<PostProcessContextData*> contexts;
	{
		std::shared_lock rlock(gContextMapMutex);
		contexts.reserve(gContextMap.size());
		for (auto& contextPair : gContextMap)
		{
			if (contextPair.second)
			{
				contexts.push_back(contextPair.second.get());
			}
		}
	}

	// NOTE: the evaluation checks the generation under its lock, so once the lock is taken here, an evaluation
	//  that is in progress is finished and a next one skips the outdated panes. The context data is never destroyed
	for (PostProcessContextData* contextData : contexts)
	{
		contextData->SetNeedToResetPaneSettings(true);
		std::unique_lock<std::mutex> evaluationLock = contextData->LockEvaluation();

		// the pane contexts are reset on a next Synchronize only, while a deleted component (a user effect object)
		//  is destroyed right after this event. A repaint before the Synchronize renders the prepared chain,
		//  and the next RenderBeforeRender marks the panes current again, so drop the chains here
		contextData->ResetRenderedEffectChains();
	}
}

void PostProcessingManager::EndSceneChange()
{
	if (!SceneGeneration::IsChanging())
		return;

	// panes collected during the change are outdated, the next render collects new ones and enables the evaluation
	if (SceneGeneration::EndChange())
	{
		std::shared_lock rlock(gContextMapMutex);
		for (auto& contextPair : gContextMap)
		{
			if (contextPair.second)
			{
				contextPair.second->SetNeedToResetPaneSettings(true);
			}
		}
	}
	skipRender = false;
}

void PostProcessingManager::EventFileNewBegin(HISender pSender, HKEvent pEvent)
{
	// nothing is destroyed yet
	StopEvaluationOfOutdatedPanes(true);
}

void PostProcessingManager::EventFileMerge(HISender pSender, HKEvent pEvent)
{
	// a merge could replace a post process data, a camera or a user effect object
	// NOTE: there is no merge completed event, the change ends on the next UI idle (see OnUIIdle)
	StopEvaluationOfOutdatedPanes(true);
}

void PostProcessingManager::EventFileNew(HISender pSender, HKEvent pEvent)
{
	EndSceneChange();
}

void PostProcessingManager::EventFileOpen(HISender pSender, HKEvent pEvent)
{
	// nothing is destroyed yet
	StopEvaluationOfOutdatedPanes(true);
}

void PostProcessingManager::EventFileOpenOverride(HISender pSender, HKEvent pEvent)
{
#if(PRODUCT_VERSION >= 2018)
	FBEventOverrideFileOpen lEvent(pEvent);
	SetCurrentFileOpenPath(lEvent.FilePath.AsString());
#endif
}

void PostProcessingManager::EventFileOpenComplete(HISender pSender, HKEvent pEvent)
{
#if(PRODUCT_VERSION < 2018)
	// NOTE: there is no OnOverrideFileOpen in 2017, the path is known only after the scene is loaded
	SetCurrentFileOpenPath(FBApplication::TheOne().FBXFileName.AsString());
#endif
	EndSceneChange();
}


void PostProcessingManager::EventSceneChange(HISender pSender, HKEvent pEvent)
{
	FBEventSceneChange sceneEvent(pEvent);

	switch (sceneEvent.Type)
	{
	case kFBSceneChangeRenamed:
	case kFBSceneChangeRenamedPrefix:
	case kFBSceneChangeRenamedUnique:
	case kFBSceneChangeRenamedUniquePrefix:
	{
		// a user effect keeps a hash of its name as a key of the effect property values
		FBComponent* components[] = { sceneEvent.Component, sceneEvent.ChildComponent };
		for (FBComponent* component : components)
		{
			// NOTE: FBCast does not validate the type, any renamed component would be reinterpreted as a user object
			if (component && component->Is(EffectShaderUserObject::TypeInfo))
			{
				static_cast<EffectShaderUserObject*>(component)->InvalidateNameHash();
			}
		}
	} break;
	// NOTE: a delete (FBDelete, the navigator, python) sends Detach only, Destroy is never sent for it (MoBu 2025),
	//  the component is still valid at Detach
	case kFBSceneChangeDetach:
	case kFBSceneChangeDestroy:
	{
		// property schemes could keep FBProperties of the destroyed component (merge replace, delete, python)
		FBComponent* components[] = { sceneEvent.Component, sceneEvent.ChildComponent };
		for (FBComponent* component : components)
		{
			// a camera and a post process data could be used by the evaluation panes
			// NOTE: a texture connected to an effect sampler is kept as a raw pointer in the collected property values,
			//  the prepared chains are dropped (see ResetRenderedEffectChains) and the next evaluation reads the connections again
			if (component && (component->Is(PostPersistentData::TypeInfo) || component->Is(EffectShaderUserObject::TypeInfo)
				|| component->Is(FBCamera::TypeInfo) || component->Is(FBTexture::TypeInfo)))
			{
				StopEvaluationOfOutdatedPanes(false);
				break;
			}
		}
	} break;
	default:
		break;
	}
}



PostProcessContextData* PostProcessingManager::GetCurrentContextData()
{
	HGLRC hContext = wglGetCurrentContext();
	if (!hContext)
		return nullptr;

	std::shared_lock lock(gContextMapMutex); // many readers allowed concurrently
	auto it = gContextMap.find(hContext);
	return it != gContextMap.end() ? it->second.get() : nullptr;
}

void PostProcessingManager::OnPerFrameSynchronizationCallback(HISender pSender, HKEvent pEvent)
{
	FBEventEvalGlobalCallback lFBEvent(pEvent);
	if (lFBEvent.GetTiming() == kFBGlobalEvalCallbackSyn)
	{
		const int enterId = mFrameGate.GetEnterId();
		ENSURE(enterId == 0);
		mFrameGate.Reset();

		///
		// This callback occurs when both rendering and evaluation pipeline are stopped,
		// plugin developer could add some lightweight scene modification tasks here
		// and no need to worry complicated thread issues.
		//

		// NOTE: property schemes are published in OnUIIdle, FBProperties must be made and removed in the UI thread
		if (!mIsSyncThreadLogged)
		{
			mIsSyncThreadLogged = true;
			LOGI("[PostProcessing] threads: synchronization callback %lu, UI idle %lu, rendering %lu\n",
				static_cast<unsigned long>(GetCurrentThreadId()), mUIThreadId.load(), mRenderThreadId.load());
		}

		if (PostProcessContextData* pContextData =
			mSyncContextData.load(std::memory_order_acquire))
		{
			pContextData->Synchronize();
			mEvaluateContextData.store(pContextData, std::memory_order_release);
		}
	}
}

void PostProcessingManager::OnPerFrameEvaluationPipelineCallback(HISender pSender, HKEvent pEvent)
{
	FBEventEvalGlobalCallback lFBEvent(pEvent);

	const FBGlobalEvalCallbackTiming timing = lFBEvent.GetTiming();
	
	if (timing == FBGlobalEvalCallbackTiming::kFBGlobalEvalCallbackAfterDAG)
	{
		// TODO: this is not context based, we have to evaluate once
		// and reuse in every context !
		if (PostProcessContextData* evalContext = mEvaluateContextData.load(std::memory_order_acquire))
		{
			FBEvaluateInfo* evalInfo = lFBEvent.GetEvaluateInfo();
			FBTime systemTime = evalInfo->GetSystemTime();
			FBTime localTime = evalInfo->GetLocalTime();

			evalContext->Evaluate(systemTime, localTime, evalInfo);
		}
	}
}


/////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// OnPerRenderingPipelineCallback


void PostProcessingManager::CheckForAContextChange()
{
	HGLRC hContext = wglGetCurrentContext();
	if (!hContext)
		return;

	// fast path: context already exists (the common case every frame)
	{
		std::shared_lock rlock(gContextMapMutex);
		if (gContextMap.count(hContext))
			return;
	}

	// slow path: new context, take exclusive lock and insert
	std::unique_lock wlock(gContextMapMutex);
	auto& entry = gContextMap.try_emplace(hContext, nullptr).first->second;
	if (!entry) // double-check after acquiring exclusive lock
	{
		entry = std::make_unique<PostProcessContextData>();
		entry->Init();
		LOGI("PostProcessing: created context data for HGLRC=%p\n", (void*)hContext);
		GLTrace::ProbeSharing("new context data");
	}
}

void PostProcessingManager::OnPerFrameRenderingPipelineCallback(HISender pSender, HKEvent pEvent)
{
	if (skipRender)
		return;

	FBEventEvalGlobalCallback lFBEvent(pEvent);

	// check for a context change here
	if (lFBEvent.GetTiming() == kFBGlobalEvalCallbackBeforeRender)
	{
		mFrameGate.Enter();
	}
	else if (lFBEvent.GetTiming() == kFBGlobalEvalCallbackAfterRender)
	{
		mFrameGate.Leave();
	}
	if (mFrameGate.IsFirstEnter())
	{
		CheckForAContextChange();
	}

	PostProcessContextData* pContextData = GetCurrentContextData();
	if (!pContextData)
		return;
	
	switch (lFBEvent.GetTiming())
	{
	case kFBGlobalEvalCallbackBeforeRender:
		{
			mRenderThreadId.store(GetCurrentThreadId());
			mSyncContextData.store(pContextData, std::memory_order_release);
			pContextData->SetVideoRendering(mVideoRendering.load(std::memory_order_acquire));
			pContextData->RenderBeforeRender();
			
			if (mDoVideoClipTimewrap)
			{
				PrepVideoClipsTimeWrap();
			}
		} break;
	case kFBGlobalEvalCallbackAfterRender:
		{
			FBProfilerHelper lProfiling(FBProfiling_TaskCycleIndex(PostProcessRenderer), FBGetDisplayInfo(), FBGetRenderingTaskCycle());

			FBEvaluateInfo* evalInfo = lFBEvent.GetEvaluateInfo();
			FBTime systemTime = evalInfo->GetSystemTime();
			FBTime localTime = evalInfo->GetLocalTime();

			pContextData->RenderAfterRender(systemTime, localTime, evalInfo);
		} break;

	default:
		break;
	}
}


bool PostProcessingManager::ExternalRenderAfterRender()
{
	FBProfilerHelper lProfiling(FBProfiling_TaskCycleIndex(PostProcessRenderer), FBGetDisplayInfo(), FBGetRenderingTaskCycle());

	if (PostProcessContextData* pContextData = GetCurrentContextData())
	{
		FBSystem& system = FBSystem::TheOne();
		FBTime systemTime = system.SystemTime;
		FBTime localTime = system.LocalTime;

		return pContextData->RenderAfterRender(systemTime, localTime, FBGetDisplayInfo());
	}
	return false;
}

void PostProcessingManager::OnVideoFrameRendering(HISender pSender, HKEvent pEvent)
{
	FBEventVideoFrameRendering levent(pEvent);

	if (levent.GetState() == FBEventVideoFrameRendering::eBeginRendering)
	{
		// NOTE: the video is not necessarily rendered in the gl context that is current here,
		//  the context data that renders the video picks up the state in OnPerFrameRenderingPipelineCallback
		mVideoRendering.store(true, std::memory_order_release);
		GLTrace::ProbeSharing("video begin");

		LOGI("[PP VIDEO] manager: video rendering begins, current gl context %p, evaluate data %p\n",
			(void*)wglGetCurrentContext(), (void*)mEvaluateContextData.load(std::memory_order_acquire));
		// turn off preview mode and switch quality settings if needed
		PushUpperLowerClipForEffects();
	}
	else if (levent.GetState() == FBEventVideoFrameRendering::eEndRendering)
	{
		mVideoRendering.store(false, std::memory_order_release);
		GLTrace::ProbeSharing("video end");

		LOGI("[PP VIDEO] manager: video rendering ends, current gl context %p\n", (void*)wglGetCurrentContext());

		// the context that is current here gets back to the real-time mode right away, others on their next render
		if (PostProcessContextData* pContextData = GetCurrentContextData())
		{
			pContextData->SetVideoRendering(false);
		}
		// turn on back preview mode and display quality settings
		PopUpperLowerClipForEffects();
	}
}

void PostProcessingManager::PrepVideoClipsTimeWrap()
{
	FBSystem& system = FBSystem::TheOne();
	FBScene *pScene = system.Scene;

	for (int i = 0, count = pScene->VideoClips.GetCount(); i < count; ++i)
	{
		FBVideoClip *pVideoClip = pScene->VideoClips[i];

		if (!pVideoClip || FBIS(pVideoClip, FBVideoMemory))
			continue;

		const int firstFrame = pVideoClip->StartFrame;
		const int stopFrame = pVideoClip->StopFrame;

		if (firstFrame != stopFrame && stopFrame > 0)
		{
			FBPropertyDouble *prop = (FBPropertyDouble*)pVideoClip->PropertyList.Find("VideoTimeWrap");
			FBPropertyInt	*lastUpdateProp = (FBPropertyInt*)pVideoClip->PropertyList.Find("vtwLast");
			FBPropertyInt	*updateStepProp = (FBPropertyInt*)pVideoClip->PropertyList.Find("vtwStep");
			FBPropertyBool	*enableProp = (FBPropertyBool*)pVideoClip->PropertyList.Find("vtwEnable");

			if (nullptr != enableProp && 0 == enableProp->AsInt())
			{
				continue;
			}

			int lastUpdate = -1;
			int step = 1;

			if (nullptr != lastUpdateProp)
				lastUpdate = lastUpdateProp->AsInt();
			if (nullptr != updateStepProp)
				step = updateStepProp->AsInt();

			if (nullptr != prop && true == prop->IsAnimated())
			{
				FBPropertyAnimatableDouble *animprop = (FBPropertyAnimatableDouble*)prop;

				FBTime currTime = system.LocalTime;
				double dvalue;

				animprop->GetAnimationNode()->Evaluate(&dvalue, currTime);

				FBTime offsetTime(0, 0, 0, (int)dvalue);
				
				if (lastUpdate == -1 || abs((int)dvalue - lastUpdate) >= step)
				{
					int width = pVideoClip->Width;
					int height = pVideoClip->Height;
					FBVideoFormat format;
					pVideoClip->Format.GetData(&format, sizeof(FBVideoFormat));

					GLenum glFormat = GL_RGB;

					switch (format)
					{
					case kFBVideoFormat_ARGB_32:
						glFormat = GL_RGBA;
						break;
					case kFBVideoFormat_BGRA_32:
						glFormat = GL_BGRA;
						break;
					case kFBVideoFormat_ABGR_32:
						glFormat = GL_ABGR_EXT;
						break;
					case kFBVideoFormat_RGBA_32:
						glFormat = GL_RGBA;
						break;
					default:
						glFormat = GL_RGB;
					}

					unsigned char *buffer = pVideoClip->GetImage((int)dvalue);

					GLuint texId = pVideoClip->GetTextureID();

					if (texId > 0)
					{
						glBindTexture(GL_TEXTURE_2D, texId);

						int red, green, blue, alpha;
						int internalFormat;

						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_RED_SIZE, &red);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_GREEN_SIZE, &green);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_BLUE_SIZE, &blue);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_ALPHA_SIZE, &alpha);
						glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &internalFormat);

						glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, glFormat, GL_UNSIGNED_BYTE, buffer);

						glBindTexture(GL_TEXTURE_2D, 0);

					}

					if (nullptr != lastUpdateProp)
						lastUpdateProp->SetInt((int)dvalue);
				}
			}
		}
	}
}

/*
bool Manager_PostProcessing::OpenSocket(const int portSend, const int portRecv, bool blocking)
{
	bool lResult = false;

	mSocketSender = new Network::Socket();
	if (mSocketSender)
	{
		lResult = ((Network::Socket*)mSocketSender)->Open(8881, true);
	}

	//
	mSocketRecv = new Network::Socket();
	if (mSocketRecv)
	{
		lResult = ((Network::Socket*)mSocketRecv)->Open(8885, false);
	}

	return lResult;
}

void Manager_PostProcessing::CloseSocket()
{
	if (mSocketSender)
	{
		((Network::Socket*)mSocketSender)->Close();
		delete mSocketSender;
		mSocketSender = nullptr;
	}

	//
	if (mSocketRecv)
	{
		((Network::Socket*)mSocketRecv)->Close();
		delete mSocketRecv;
		mSocketRecv = nullptr;
	}
}

void Manager_PostProcessing::SendPreview(PostEffectBuffers *buffers)
{
	FBTime sysTime = mSystem.SystemTime;
	const double sysTimeSecs = sysTime.GetSecondDouble();

	// for debug
	//mIsSynced = true;
	//mSendAddress.Set(192, 168, 1, 76, 8886);
#if BROADCAST_PREVIEW == 1
	if (true == mIsSynced && true == mEffectChain.IsCompressedDataReady() && nullptr != mSocketSender)
	{
		// DONE: we should send header as well with (w, h, aspect, etc.)

		if (mLastSendTimeSecs == 0.0 || (sysTimeSecs - mLastSendTimeSecs) > 0.05)	// 0.05
		{

			// header
			unsigned char *ptr = mSendBuffer;
			Network::FillBufferWithHeader(ptr, PACKET_REASON_IMAGE, (float)sysTimeSecs);
			ptr += sizeof(Network::CPacketHeader);

			Network::CPacketImageHeader *header = (Network::CPacketImageHeader*) ptr;
			buffers->MapCompressedData((float)sysTimeSecs, *header);

			unsigned char *imageData = buffers->GetCompressedData();
			unsigned int imageSize = buffers->GetCompressedSize();

			// DONE: send in tiles

			const int tileSize = DEFAULT_TILE_SIZE;
			const int numberOfTiles = 1 + imageSize / tileSize;	// 1k for each tile

			header->numTiles = numberOfTiles;
			header->tileSize = tileSize;

			unsigned int packetsize = sizeof(Network::CPacketHeader) + sizeof(Network::CPacketImageHeader);

			int bytes_send = ((Network::Socket*)mSocketSender)->Send(mSendAddress, mSendBuffer, packetsize);
			if (bytes_send != packetsize)
			{
				FBTrace("[Post processing send image] Failed to send a udp header\n");
			}

			// send tiles
			((Network::CPacketHeader*)mSendBuffer)->reason = PACKET_REASON_IMAGE_TILE;

			
			for (int i = 0; i < numberOfTiles; ++i)
			{
				ptr = mSendBuffer + sizeof(Network::CPacketHeader);

				Network::CPacketImageTile *tileHeader = (Network::CPacketImageTile*) ptr;
				tileHeader->tileCount = numberOfTiles;
				tileHeader->tileIndex = i;

				const unsigned char *tileData = imageData + tileSize * i;
				unsigned int iTileSize = imageSize - tileSize * i;
				if (iTileSize > tileSize)
					iTileSize = tileSize;

				tileHeader->tileSize = iTileSize;
				tileHeader->tileOffset = tileSize * i;

				ptr = ptr + sizeof(Network::CPacketImageTile);

				memcpy(ptr, tileData, iTileSize);

				packetsize = sizeof(Network::CPacketHeader) + sizeof(Network::CPacketImageTile) + iTileSize;

				bytes_send = ((Network::Socket*)mSocketSender)->Send(mSendAddress, mSendBuffer, packetsize);
				if (bytes_send != packetsize)
				{
					FBTrace("[Post processing send image] Failed to send a udp packet\n");
				}
			}

			mLastSendTimeSecs = sysTimeSecs;
		}

	}
#endif
}
*/
void PostProcessingManager::PushUpperLowerClipForEffects()
{
	FBSystem& system = FBSystem::TheOne();
	FBScene *pScene = system.Scene;

	// let's find a clip values

	double lower = -1.0;
	double upper = -1.0;

	for (int i = 0, count = pScene->HUDs.GetCount(); i < count; ++i)
	{
		FBHUD *pHud = pScene->HUDs[i];

		for (int j = 0, elemCount = pHud->Elements.GetCount(); j < elemCount; ++j)
		{
			if (FBIS(pHud->Elements[j], FBHUDRectElement))
			{
				FBHUDRectElement *pelem = (FBHUDRectElement*) pHud->Elements[j];

				if (nullptr != strstr(pelem->Name, RENDER_HUD_RECT_BOTTOM))
				{
					lower = pelem->Height;
				}
				else if (nullptr != strstr(pelem->Name, RENDER_HUD_RECT_TOP))
				{
					upper = pelem->Height;
				}
			}
		}
	}

	//
	
	for (int i = 0, count = pScene->UserObjects.GetCount(); i < count; ++i)
	{
		if (FBIS(pScene->UserObjects[i], PostPersistentData))
		{
			PostPersistentData *pData = (PostPersistentData*)pScene->UserObjects[i];

			if (true == pData->Active && true == pData->AutoClipFromHUD)
			{
				pData->PushClipSettings(upper, lower);
			}
		}
	}
}

void PostProcessingManager::PopUpperLowerClipForEffects()
{
	FBSystem& system = FBSystem::TheOne();
	FBScene *pScene = system.Scene;
	//

	for (int i = 0, count = pScene->UserObjects.GetCount(); i < count; ++i)
	{
		if (FBIS(pScene->UserObjects[i], PostPersistentData))
		{
			PostPersistentData *pData = (PostPersistentData*)pScene->UserObjects[i];

			if (true == pData->Active && true == pData->AutoClipFromHUD)
			{
				pData->PopClipSettings();
			}
		}
	}
}
