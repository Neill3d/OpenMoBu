
/** \file posteffect_shader_userobject.cxx

Sergei <Neill3d> Solokhin 2018-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

// Class declaration
#include "posteffect_shader_userobject.h"
#include "postprocessing_ini.h"
#include <vector>
#include <limits>
#include <ctime>
#include <filesystem>

#include "FileUtils.h"
#include "mobu_logging.h"

#include "postpersistentdata.h"
#include "posteffect_buffers.h"
#include <hashUtils.h>
#include "texture_usereffect.h"
#include "posteffect_shadervariations.h"
#include "posteffect_objectslot.h"
#include "posteffect_context.h"

// custom assets inserting



//--- FiLMBOX Registration & Implementation.
FBClassImplementation(EffectShaderUserObject);
FBUserObjectImplement(EffectShaderUserObject,
                        "User Object used to store a persistance data for one effect shader.",
						"cam_switcher_toggle.png");                                          //Register UserObject class
PostEffectFBElementClassImplementation(EffectShaderUserObject, "User Effect Shader", "cam_switcher_toggle.png");                  //Register to the asset system

namespace _EffectShaderUserObjectInternal
{
	// user effect objects, to update property visibility on a variation change (UI thread only)
	// NOTE: never destroyed on purpose, objects could be destroyed after function-local statics of the plugin
	std::vector<EffectShaderUserObject*>& GetInstances()
	{
		static auto* instances = new std::vector<EffectShaderUserObject*>();
		return *instances;
	}
};

////////////////////////////////////////////////////////////////////////////////
//

const char* FBPropertyBaseEnum<EEffectResolution>::mStrings[] = {
	"Original",
	"Downscale 1/2",
	"Downscale 1/4",
	0
};

const char* FBPropertyBaseEnum<EEffectBufferFormatProperty>::mStrings[] = {
	"RGBA8",
	"RGBA16F",
	0
};

/************************************************
 *  Constructor.
 ************************************************/
EffectShaderUserObject::EffectShaderUserObject(const char* pName, HIObject pObject)
	: FBUserObject(pName, pObject)
	, mText("")
{
    FBClassInit;

	// a new effect has to be loaded once it gets connected to a post processing data
	mReloadShaders = true;
}

void EffectShaderUserObject::ActionReloadShaders(HIObject pObject, bool value)
{
	EffectShaderUserObject* p = FBCast<EffectShaderUserObject>(pObject);
	if (p && value)
	{
		p->RequestShadersReload();
	}
}

void EffectShaderUserObject::ActionRemoveUnusedProperties(HIObject pObject, bool value)
{
	EffectShaderUserObject* p = FBCast<EffectShaderUserObject>(pObject);
	if (p && value)
	{
		p->RequestRemoveUnusedProperties();
	}
}

void EffectShaderUserObject::ActionOpenFolder(HIObject pObject, bool value)
{
	EffectShaderUserObject* p = FBCast<EffectShaderUserObject>(pObject);
	if (p && value)
	{
		p->DoOpenFolderWithShader();
	}
}

void EffectShaderUserObject::ActionExportShaderScheme(HIObject pObject, bool value)
{
	EffectShaderUserObject* p = FBCast<EffectShaderUserObject>(pObject);
	if (p && value)
	{
		p->DoExportShaderScheme();
	}
}

PostEffectBufferShader* EffectShaderUserObject::MakeANewClassInstance()
{
	return new UserBufferShader(this);
}

/************************************************
 *  FiLMBOX Constructor.
 ************************************************/
bool EffectShaderUserObject::FBCreate()
{
	mUserShader.reset(MakeANewClassInstance());

	// modify system behavoiur
	DisableObjectFlags(kFBFlagClonable);
	// a delete of the object could be undone
	// EXPERIMENT: with kFBFlagUndoable alone, a delete prints "[name] is not deletable!" (but works and can be undone),
	EnableObjectFlags(kFBFlagUndoable);
	
	FBPropertyPublish(this, UniqueClassId, "UniqueClassId", nullptr, nullptr);
	FBPropertyPublish(this, Active, "Active", nullptr, nullptr);
	
	FBPropertyPublish(this, Resolution, "Resolution", nullptr, nullptr);
	FBPropertyPublish(this, BufferFormat, "Buffer Format", nullptr, nullptr);

	//FBPropertyPublish(this, RenderToTexture, "Render To Texture", nullptr, nullptr);
	FBPropertyPublish(this, OutputVideo, "Output Video", nullptr, nullptr);

	FBPropertyPublish(this, VertexFile, "Vertex File", nullptr, nullptr);
	FBPropertyPublish(this, FragmentFile, "Shader File", nullptr, nullptr);
	FBPropertyPublish(this, UseShaderToyCompatibility, "ShaderToy Compatibility", nullptr, nullptr);
	FBPropertyPublish(this, UseVariations, "Use Variations", nullptr, nullptr);
	{
		// NOTE: a dynamic property, an enum list of a published property can't be changed
		// a variation is a static choice (like the lens flare type), switching programs is not meant to be animated
		constexpr bool isAnimatable{ false };
		constexpr bool isUser{ false };
		FBProperty* variationProperty = PropertyCreate(VARIATION_PROPERTY_NAME, FBPropertyType::kFBPT_enum, ANIMATIONNODE_TYPE_ENUM, isAnimatable, isUser, nullptr);
		if (variationProperty)
		{
			if (FBStringList* items = variationProperty->GetEnumStringList(true))
			{
				items->Add("Shader File");
				variationProperty->NotifyEnumStringListChanged();
			}
			PropertyAdd(variationProperty);
		}
		else
		{
			LOGE("[%s] failed to create the Variation property\n", LongName.AsString());
		}
	}
	FBPropertyPublish(this, VariationNames, "Variation Names", nullptr, nullptr);
	FBPropertyPublish(this, ReloadShaders, "Reload Shader", nullptr, ActionReloadShaders);
	FBPropertyPublish(this, RemoveUnusedProperties, "Remove Unused Properties", nullptr, ActionRemoveUnusedProperties);
	FBPropertyPublish(this, OpenFolder, "Open Folder", nullptr, ActionOpenFolder);
	FBPropertyPublish(this, ExportShaderScheme, "Export Shader Scheme", nullptr, ActionExportShaderScheme);
	FBPropertyPublish(this, Status, "Status", GetStatusText, nullptr);

	FBPropertyPublish(this, NumberOfPasses, "Number Of Passes", nullptr, nullptr);

	FBPropertyPublish(this, UseMasking, "Use Masking", nullptr, nullptr);
	FBPropertyPublish(this, MaskingChannel, "Masking Channel", nullptr, nullptr);

	Resolution = eEffectResolutionOriginal;
	BufferFormat = eEffectBufferFormatRGBA8;

	VertexFile = UserBufferShader::DEFAULT_VERTEX_SHADER_FILE;
	FragmentFile = UserBufferShader::DEFAULT_FRAGMENT_SHADER_FILE;
	UseShaderToyCompatibility = false;
	UseVariations = false;
	VariationNames = "";
	NumberOfPasses = 1;
	NumberOfPasses.SetMinMax(1.0, static_cast<double>(UserBufferShader::MAX_OBJECT_PASSES), true, true);

	//
	UniqueClassId.ModifyPropertyFlag(kFBPropertyFlagHideProperty, true);
	UniqueClassId.ModifyPropertyFlag(kFBPropertyFlagNotSavable, true);
	UniqueClassId.ModifyPropertyFlag(kFBPropertyFlagReadOnly, true);
	UniqueClassId = 57;

	Status.ModifyPropertyFlag(kFBPropertyFlagReadOnly, true);
	Status.ModifyPropertyFlag(kFBPropertyFlagNotSavable, true);
	
	// DONE: READ default values from config file !
	DefaultValues();

	// everything that exists at this point is not made from shader uniforms
	//  (properties of uniforms are made later on a shader load, or restored from a file)
	mStaticPropertyNames.clear();
	for (int i = 0; i < PropertyList.GetCount(); ++i)
	{
		if (FBProperty* prop = PropertyList[i])
		{
			mStaticPropertyNames.emplace(prop->GetName());
		}
	}

	_EffectShaderUserObjectInternal::GetInstances().push_back(this);
    return true;
}

/************************************************
 *  FiLMBOX Destructor.
 ************************************************/
void EffectShaderUserObject::FBDestroy()
{
	auto& instances = _EffectShaderUserObjectInternal::GetInstances();
	instances.erase(std::remove(instances.begin(), instances.end(), this), instances.end());

	mUserShader.reset(nullptr);
}

void EffectShaderUserObject::UpdateAllVariationPropertiesVisibility()
{
	for (EffectShaderUserObject* instance : _EffectShaderUserObjectInternal::GetInstances())
	{
		instance->UpdateVariationPropertiesVisibility(false);
		instance->UpdateNumberOfPassesProperty();

		// NOTE: the property view shows or hides a property only when it's rebuilt (see kFBPropertyFlagHideProperty),
		//  reselecting the object rebuilds it. It's done here, outside of the scheme publishing (evaluation is locked there)
		if (instance->mIsPropertyViewReloadPending)
		{
			instance->mIsPropertyViewReloadPending = false;
			if (instance->Selected)
			{
				instance->Selected = false;
				instance->Selected = true;
			}
		}
	}
}

void EffectShaderUserObject::UpdateNumberOfPassesProperty()
{
	const UserBufferShader* userShader = static_cast<const UserBufferShader*>(mUserShader.get());
	const int objectPassCount = (userShader) ? userShader->GetObjectPassCount() : -1;
	const bool isBySystem = (objectPassCount >= 0);

	if (isBySystem)
	{
		if (!mIsNumberOfPassesBySystem)
		{
			// the user value is kept, it comes back when the shader has no list slot anymore
			mUserNumberOfPasses = NumberOfPasses;
			mIsNumberOfPassesBySystem = true;
			NumberOfPasses.ModifyPropertyFlag(kFBPropertyFlagReadOnly, true);
			mIsPropertyViewReloadPending = true;
		}

		// one pass per connected object, one pass without objects (the same as UserBufferShader::GetNumberOfPasses)
		const int passCount = std::clamp(objectPassCount, 1, UserBufferShader::MAX_OBJECT_PASSES);
		if (NumberOfPasses != passCount)
		{
			NumberOfPasses = passCount;
		}
	}
	else if (mIsNumberOfPassesBySystem)
	{
		mIsNumberOfPassesBySystem = false;
		NumberOfPasses.ModifyPropertyFlag(kFBPropertyFlagReadOnly, false);
		NumberOfPasses = mUserNumberOfPasses;
		mIsPropertyViewReloadPending = true;
	}
}

void EffectShaderUserObject::UpdateVariationPropertiesVisibility(bool force)
{
	if (!mUserShader)
		return;

	// NOTE: evaluation schemes are replaced in the UI thread only (when pipelines are stopped), it's safe to read them here
	const int schemeCount = mUserShader->GetNumberOfEvalPropertySchemes();

	// the same fallback as in the evaluation, an out of range or a failed variation renders the shader file
	int selected = 0;
	if (FBProperty* variationProperty = FindVariationProperty())
	{
		variationProperty->GetData(&selected, sizeof(int));
	}
	if (selected < 0 || selected >= schemeCount || mUserShader->GetEvalPropertySchemePtr(selected)->IsEmpty())
	{
		selected = 0;
	}

	if (!force && selected == mVisibleVariation)
		return;
	mVisibleVariation = selected;

	const auto isUsedBy = [](const ShaderPropertyScheme* scheme, const char* name)
		{
			const ShaderProperty* shaderProperty = scheme->FindProperty(name);
			return shaderProperty && shaderProperty->IsGeneratedByUniform();
		};

	const ShaderPropertyScheme* selectedScheme = mUserShader->GetEvalPropertySchemePtr(selected);
	bool isChanged = false;

	for (int i = 0; i < PropertyList.GetCount(); ++i)
	{
		FBProperty* fbProperty = PropertyList[i];
		if (!fbProperty
			|| IsStaticPropertyName(fbProperty->GetName())
			|| fbProperty->IsUserProperty()
			|| fbProperty->IsReferenceProperty())
		{
			continue;
		}

		const char* name = fbProperty->GetName();
		const bool isUsedBySelected = isUsedBy(selectedScheme, name);

		bool isUsedByAny = isUsedBySelected;
		for (int j = 0; !isUsedByAny && j < schemeCount; ++j)
		{
			isUsedByAny = isUsedBy(mUserShader->GetEvalPropertySchemePtr(j), name);
		}

		// a property that no variation uses stays visible, it's reported as unused (see UpdateUnusedProperties)
		const bool doHide = isUsedByAny && !isUsedBySelected;
		const bool isHidden = (static_cast<int>(fbProperty->GetPropertyFlags()) & static_cast<int>(kFBPropertyFlagHideProperty)) != 0;
		if (doHide != isHidden)
		{
			fbProperty->ModifyPropertyFlag(kFBPropertyFlagHideProperty, doHide);
			isChanged = true;
		}
	}

	if (isChanged)
	{
		mIsPropertyViewReloadPending = true;
	}
}

bool EffectShaderUserObject::FbxRetrieve(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat)
{
	if (pStoreWhat == kFbxObjectStore::kCleanup)
	{
		RequestShadersReload();
	}

	return ParentClass::FbxRetrieve(pFbxObject, pStoreWhat);
}

bool EffectShaderUserObject::PlugNotify(FBConnectionAction pAction, FBPlug* pThis, int pIndex, FBPlug* pPlug, FBConnectionType pConnectionType, FBPlug* pNewPlug)
{
	if (FBIS(pPlug, EffectShaderUserObject))
	{
		if (pAction == kFBConnectedSrc)
		{
			ConnectSrc(pPlug);
		}
		else if (pAction == kFBDisconnectedSrc)
		{
			DisconnectSrc(pPlug);
		}
	}

	return ParentClass::PlugNotify(pAction, pThis, pIndex, pPlug, pConnectionType, pNewPlug);
}


bool EffectShaderUserObject::RequestShadersReload()
{
	mReloadShaders = true;
	for (int i=0; i<GetDstCount(); ++i)
	{
		FBPlug* dstPlug = GetDst(i);
		
		if (FBIS(dstPlug, PostPersistentData))
		{
			if (PostPersistentData* persistentData = static_cast<PostPersistentData*>(dstPlug))
			{
				constexpr const bool isExternal{ true };
				constexpr const bool propagateToCustomEffects{ false };

				persistentData->RequestShadersReload(isExternal, propagateToCustomEffects);
			}
		}
		else if (FBIS(dstPlug, TextureUserEffect))
		{
			if (TextureUserEffect* texture = static_cast<TextureUserEffect*>(dstPlug))
			{
				texture->OnUserEffectChanged();
			}
		}
		else if (FBIS(dstPlug, EffectShaderUserObject))
		{
			if (EffectShaderUserObject* effectShaderObj = static_cast<EffectShaderUserObject*>(dstPlug))
			{
				effectShaderObj->RequestShadersReload();
			}
		}
	}
	return true;
}

bool EffectShaderUserObject::CalculateShaderFilePaths(std::filesystem::path& vertexShaderPath, std::filesystem::path& fragmentShaderPath)
{
	const char* vertexRelativePath = VertexFile;

	if (!vertexRelativePath || !*vertexRelativePath)
	{
		LOGE("[%s] Vertex File property is empty!\n", LongName.AsString());
		return false;
	}

	const char* fragmentRelativePath = FragmentFile;

	if (!fragmentRelativePath || !*fragmentRelativePath)
	{
		LOGE("[%s] Fragment File property is empty!\n", LongName.AsString());
		return false;
	}

	const auto foundVertexPath = FindEffectLocation(std::filesystem::path(AnsiToWide(vertexRelativePath)));
	const auto foundFragmentPath = FindEffectLocation(std::filesystem::path(AnsiToWide(fragmentRelativePath)));

	if (!foundVertexPath || !foundFragmentPath)
	{
		LOGE("[%s] Failed to find shaders location for %s, %s!\n", LongName.AsString(), vertexRelativePath, fragmentRelativePath);
		return false;
	}

	vertexShaderPath = *foundVertexPath;
	fragmentShaderPath = *foundFragmentPath;

	LOGI("[%s] Vertex shader path: %ls\n", LongName.AsString(), vertexShaderPath.c_str());
	LOGI("[%s] Fragment shader path: %ls\n", LongName.AsString(), fragmentShaderPath.c_str());
	return true;
}

bool EffectShaderUserObject::DoReloadShaders()
{
	// The request is consumed even if the loading fails. A broken shader must not be retried every frame
	//  and must not block the rest of the post processing. The effect is going to be skipped in the chain
	//  and the Status property reports the error, a new attempt happens on the next reload request.
	// NOTE: the flag is cleared first, so a request that comes while we are loading is not lost.
	SetReloadShadersState(false);

	std::filesystem::path vertexPath;
	std::filesystem::path fragmentPath;

	if (!CalculateShaderFilePaths(vertexPath, fragmentPath))
	{
		mUserShader->SetActive(false);
		SetLoadState(EEffectLoadState::FileNotFound);
		return false;
	}

	constexpr int variationIndex = 0;
	if (!mUserShader->Load(variationIndex, vertexPath, fragmentPath, UseShaderToyCompatibility))
	{
		LOGE("[%s] Failed to load shaders for %ls, %ls!\n",
			LongName.AsString(), vertexPath.c_str(), fragmentPath.c_str());
		// NOTE: Load has already deactivated the shader
		SetLoadState(EEffectLoadState::LoadFailed);
		return false;
	}

	LoadVariations(vertexPath, fragmentPath);

	// reload connected input buffers, each of them reports its own state
	for (int i = 0; i < GetSrcCount(); ++i)
	{
		FBPlug* srcPlug = GetSrc(i);
		if (FBIS(srcPlug, EffectShaderUserObject))
		{
			if (EffectShaderUserObject* effectShaderObj = static_cast<EffectShaderUserObject*>(srcPlug))
			{
				effectShaderObj->DoReloadShaders();
			}
		}
	}

	// warnings are going to be counted once the property scheme is rebuilt (see UserBufferShader::OnPropertySchemeAssociated)
	SetWarningCount(0);
	SetLoadState(EEffectLoadState::Loaded);
	return true;
}

void EffectShaderUserObject::LoadVariations(const std::filesystem::path& vertexPath, const std::filesystem::path& fragmentPath)
{
	VariationsInfo info;

	// NOTE: without variations the saved names are kept untouched, so turning the option on again keeps the order
	if (UseVariations)
	{
		const std::vector<std::string> savedNames = ShaderVariations::SplitNames(VariationNames.AsString());
		const std::vector<std::string> foundNames = ShaderVariations::FindVariationNames(fragmentPath);
		info.names = ShaderVariations::MergeNames(savedNames, foundNames);
	}

	mUserShader->SetNumberOfVariationSlots(1 + static_cast<int>(info.names.size()));

	for (int i = 0; i < static_cast<int>(info.names.size()); ++i)
	{
		const int variationIndex = i + 1;
		const std::string& name = info.names[i];
		const std::filesystem::path variationPath = ShaderVariations::MakeVariationPath(fragmentPath, name);

		std::error_code error;
		if (!std::filesystem::is_regular_file(variationPath, error))
		{
			// a missing file keeps its index, so other variations are not renumbered
			LOGE("[%s] variation %s is not found (%ls)\n", LongName.AsString(), name.c_str(), variationPath.c_str());
			mUserShader->ResetVariation(variationIndex);
			info.failedNames.push_back(name);
			continue;
		}

		if (!mUserShader->Load(variationIndex, vertexPath, variationPath, UseShaderToyCompatibility))
		{
			LOGE("[%s] failed to load variation %s (%ls)\n", LongName.AsString(), name.c_str(), variationPath.c_str());
			mUserShader->ResetVariation(variationIndex);
			info.failedNames.push_back(name);
		}
	}

	// NOTE: a failed variation deactivates the shader in Load, the base shader is loaded, so the effect stays active
	mUserShader->SetActive(true);

	// items of the Variation enum, the shader file and its variations, a failed variation is marked
	std::vector<std::string> items;
	items.reserve(1 + info.names.size());
	items.push_back(fragmentPath.stem().string());
	for (const std::string& name : info.names)
	{
		items.push_back(ShaderVariations::ContainsName(info.failedNames, name) ? name + " (failed)" : name);
	}

	// properties are written in UI thread, when pipelines are stopped (see UserBufferShader::PublishPendingScheme)
	std::lock_guard<std::mutex> lock(mVariationsMutex);
	if (UseVariations)
	{
		mPendingVariationNames = ShaderVariations::JoinNames(info.names);
		mHasPendingVariationNames = true;
	}
	mPendingVariationItems = std::move(items);
	mHasPendingVariationItems = true;
	mVariationsInfo = std::move(info);
}

EffectShaderUserObject::VariationsInfo EffectShaderUserObject::GetVariationsInfo() const
{
	std::lock_guard<std::mutex> lock(mVariationsMutex);
	return mVariationsInfo;
}

void EffectShaderUserObject::ApplyPendingVariationNames()
{
	std::string names;
	std::vector<std::string> items;
	bool hasNames = false;
	bool hasItems = false;
	{
		std::lock_guard<std::mutex> lock(mVariationsMutex);
		hasNames = mHasPendingVariationNames;
		hasItems = mHasPendingVariationItems;
		names = std::move(mPendingVariationNames);
		items = std::move(mPendingVariationItems);
		mHasPendingVariationNames = false;
		mHasPendingVariationItems = false;
	}

	if (hasNames && names != VariationNames.AsString())
	{
		VariationNames = names.c_str();
	}

	if (!hasItems)
		return;

	FBProperty* variationProperty = FindVariationProperty();
	FBStringList* enumItems = (variationProperty) ? variationProperty->GetEnumStringList(true) : nullptr;
	if (!enumItems)
	{
		LOGE("[%s] Variation property %s, can't update the variation list\n", LongName.AsString(),
			(variationProperty) ? "has no enum list" : "is not found or is not an enum");
		return;
	}

	bool isChanged = (enumItems->GetCount() != static_cast<int>(items.size()));
	for (int i = 0; !isChanged && i < enumItems->GetCount(); ++i)
	{
		isChanged = (items[i] != enumItems->GetAt(i));
	}

	if (isChanged)
	{
		// NOTE: the value is an index, it stays the same, variation indices are kept by Variation Names
		enumItems->Clear();
		for (const std::string& item : items)
		{
			enumItems->Add(item.c_str());
		}
		variationProperty->NotifyEnumStringListChanged();
	}
	LOGI("[%s] Variation list has %d items: %s\n", LongName.AsString(), enumItems->GetCount(), ShaderVariations::JoinNames(items).c_str());
}

FBProperty* EffectShaderUserObject::FindVariationProperty()
{
	// NOTE: looked up by name, a scene load could replace the property made in FBCreate with a stored one
	FBProperty* variationProperty = PropertyList.Find(VARIATION_PROPERTY_NAME);
	return (variationProperty && variationProperty->GetPropertyType() == FBPropertyType::kFBPT_enum) ? variationProperty : nullptr;
}

bool EffectShaderUserObject::IsConnectedToPostProcessing(int depth)
{
	// protection from a cyclic connections
	constexpr int MAX_DEPTH{ 16 };
	if (depth > MAX_DEPTH)
		return false;

	for (int i = 0; i < GetDstCount(); ++i)
	{
		FBPlug* dstPlug = GetDst(i);

		if (FBIS(dstPlug, PostPersistentData) || FBIS(dstPlug, TextureUserEffect))
		{
			return true;
		}
		if (FBIS(dstPlug, EffectShaderUserObject))
		{
			if (EffectShaderUserObject* effectShaderObj = static_cast<EffectShaderUserObject*>(dstPlug))
			{
				if (effectShaderObj->IsConnectedToPostProcessing(depth + 1))
					return true;
			}
		}
	}
	return false;
}

std::string EffectShaderUserObject::ComposeStatusText()
{
	// without a connection the effect is never going to be loaded
	if (!IsConnectedToPostProcessing())
		return "Not connected";

	const EEffectLoadState state = GetLoadState();

	// waiting for the render thread to pick up a request
	if (IsNeedToReloadShaders())
		return (state == EEffectLoadState::NotLoaded) ? "Not loaded" : "Reload pending";

	switch (state)
	{
	case EEffectLoadState::Loaded:
	{
		std::string details;

		const VariationsInfo variations = GetVariationsInfo();
		if (!variations.names.empty())
		{
			const size_t loaded = variations.names.size() - variations.failedNames.size();
			details = std::to_string(loaded) + ((loaded == 1) ? " variation" : " variations");
			if (!variations.failedNames.empty())
			{
				details += ", failed: " + ShaderVariations::JoinNames(variations.failedNames);
			}
		}

		const int warnings = GetWarningCount();
		if (warnings > 0)
		{
			if (!details.empty())
				details += ", ";
			details += (warnings == 1) ? "1 warning" : std::to_string(warnings) + " warnings";
		}
		const int unused = GetUnusedPropertyCount();
		if (unused > 0)
		{
			if (!details.empty())
				details += ", ";
			details += (unused == 1) ? "1 unused property" : std::to_string(unused) + " unused properties";
		}
		// the base shader works, but a selected failed variation falls back to it
		const char* prefix = variations.failedNames.empty() ? "Ok" : "Variation error";
		return details.empty() ? std::string(prefix) : std::string(prefix) + " (" + details + ")";
	}
	case EEffectLoadState::FileNotFound:
		return "Error: shader file not found";
	case EEffectLoadState::LoadFailed:
		return "Error: failed to load shader";
	default:
		break;
	}
	return "Not loaded";
}

const char* EffectShaderUserObject::GetStatusText(HIObject pObject)
{
	EffectShaderUserObject* p = FBCast<EffectShaderUserObject>(pObject);
	if (!p)
		return "";

	p->mStatusText = p->ComposeStatusText();
	return p->mStatusText.c_str();
}

bool OpenExplorerFolder(const std::filesystem::path& path)
{
	if (!std::filesystem::exists(path))
		return false;

	// We open the folder, not the file
	std::filesystem::path folder = path;
	if (std::filesystem::is_regular_file(path))
		folder = path.parent_path();

#if defined(_WIN32)
	std::string winPath = folder.string();
	std::replace(winPath.begin(), winPath.end(), '/', '\\');
	std::string cmd = "explorer \"" + winPath + "\"";
#elif defined(__APPLE__)
	std::string cmd = "open \"" + folder.string() + "\"";
#else  // Linux / Unix
	std::string cmd = "xdg-open \"" + folder.string() + "\"";
#endif

	return system(cmd.c_str()) == 0;
}

bool EffectShaderUserObject::DoOpenFolderWithShader()
{
	const char* fragmentRelativePath = FragmentFile;

	if (!fragmentRelativePath || !*fragmentRelativePath)
	{
		LOGE("[%s] Shader File property is empty!\n", LongName.AsString());
		return false;
	}

	const auto shaderPath = FindEffectLocation(std::filesystem::path(AnsiToWide(fragmentRelativePath)));
	if (!shaderPath)
	{
		LOGE("[%s] Failed to find shader for relative path %s!\n", LongName.AsString(), fragmentRelativePath);
		return false;
	}

	if (!OpenExplorerFolder(*shaderPath))
	{
		LOGE("[%s] Failed to open folder for %ls\n", LongName.AsString(), shaderPath->c_str());
		return false;
	}

	return true;
}

bool EffectShaderUserObject::DoExportShaderScheme()
{
	namespace fs = std::filesystem;

	const char* fragmentRelativePath = FragmentFile;

	if (!fragmentRelativePath || !*fragmentRelativePath)
	{
		LOGE("[%s] Shader File property is empty!\n", LongName.AsString());
		return false;
	}

	const auto shaderPath = FindEffectLocation(fs::path(AnsiToWide(fragmentRelativePath)));

	if (!shaderPath)
	{
		LOGE("[%s] Failed to find shader for relative path %s!\n", LongName.AsString(), fragmentRelativePath);
		return false;
	}

	const char* objectName = GetFullName();

	if (!objectName || !*objectName)
		return false;

	if (!mUserShader)
		return false;

	// one file per variation: <object>.json for the shader file, <object>_<variation>.json for variations
	const VariationsInfo variations = GetVariationsInfo();
	bool isOk = true;

	for (int i = 0; i < mUserShader->GetNumberOfEvalPropertySchemes(); ++i)
	{
		const ShaderPropertyScheme* scheme = mUserShader->GetEvalPropertySchemePtr(i);
		if (!scheme || scheme->IsEmpty())
			continue;

		fs::path outputPath = shaderPath->parent_path() / fs::path(AnsiToWide(objectName));
		if (i > 0 && i <= static_cast<int>(variations.names.size()))
		{
			outputPath += L"_";
			outputPath += fs::path(AnsiToWide(variations.names[i - 1].c_str()));
		}
		outputPath += L".json";
		outputPath = outputPath.lexically_normal();

		if (!scheme->ExportToJSON(outputPath))
		{
			LOGE("[%s] Failed to export shader scheme to %ls\n", LongName.AsString(), outputPath.c_str());
			isOk = false;
		}
	}

	return isOk;
}

void EffectShaderUserObject::DefaultValues()
{}

// NOTE: the type of a made property has to be in sync with ShaderProperty::ShaderPropertyToFBPropertyType,
//  otherwise GetOrMakeProperty would see a type mismatch on every shader reload and recreate the property.
//  That is why the choice is based on property flags and not on a uniform name substring.

FBProperty* EffectShaderUserObject::MakePropertyInt(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_int, ANIMATIONNODE_TYPE_INTEGER, false, isUser, nullptr);
	if (!newProp)
		return nullptr;

	PropertyAdd(newProp);
	return newProp;
}

FBProperty* EffectShaderUserObject::MakePropertyFloat(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = nullptr;

	if (prop.HasFlag(PropertyFlag::IsFlag))
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_bool, ANIMATIONNODE_TYPE_BOOL, true, isUser, nullptr);
	}
	else
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_double, ANIMATIONNODE_TYPE_NUMBER, true, isUser, nullptr);

		if (newProp && prop.HasFlag(PropertyFlag::IsClamped100))
		{
			newProp->SetMinMax(0.0, 100.0);
		}
	}

	if (!newProp)
		return nullptr;

	PropertyAdd(newProp);
	return newProp;
}

FBProperty* EffectShaderUserObject::MakePropertyVec2(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = nullptr;

	if (prop.HasFlag(PropertyFlag::ConvertWorldToScreenSpace))
	{
		// a property for world position that is going to be converted into screen space position
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_Vector3D, ANIMATIONNODE_TYPE_VECTOR, true, isUser, nullptr);
	}
	else
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_Vector2D, ANIMATIONNODE_TYPE_VECTOR, true, isUser, nullptr);
	}

	if (!newProp)
		return nullptr;

	PropertyAdd(newProp);
	return newProp;
}

FBProperty* EffectShaderUserObject::MakePropertyVec3(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = nullptr;

	if (prop.HasFlag(PropertyFlag::IsColor))
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_ColorRGB, ANIMATIONNODE_TYPE_COLOR, true, isUser, nullptr);
	}
	else
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_Vector3D, ANIMATIONNODE_TYPE_VECTOR, true, isUser, nullptr);
	}

	if (!newProp)
		return nullptr;

	PropertyAdd(newProp);
	return newProp;
}

FBProperty* EffectShaderUserObject::MakePropertyVec4(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = nullptr;

	if (prop.HasFlag(PropertyFlag::IsColor))
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_ColorRGBA, ANIMATIONNODE_TYPE_COLOR_RGBA, true, isUser, nullptr);
	}
	else
	{
		newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_Vector4D, ANIMATIONNODE_TYPE_VECTOR_4, true, isUser, nullptr);
	}

	if (!newProp)
		return nullptr;

	PropertyAdd(newProp);
	return newProp;
}

FBProperty* EffectShaderUserObject::MakePropertySampler(const ShaderProperty& prop)
{
	constexpr const bool isUser{ false };
	FBProperty* newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_object, ANIMATIONNODE_TYPE_OBJECT, false, isUser, nullptr);
	if (FBPropertyListObject* listObjProp = FBCast<FBPropertyListObject>(newProp))
	{
		//listObjProp->SetFilter(FBTexture::GetInternalClassId() | EffectShaderUserObject::GetInternalClassId());
		listObjProp->SetSingleConnect(true);

		PropertyAdd(newProp);
		return newProp;
	}
	return nullptr;
}

uint32_t EffectShaderUserObject::GetNameHash() const
{
	// NOTE: double-checked, a reader that sees a clean flag sees the hash stored before the flag was cleared
	if (mNameHashDirty.load(std::memory_order_acquire))
	{
		std::lock_guard<std::mutex> lock(mNameHashMutex);
		if (mNameHashDirty.load(std::memory_order_acquire))
		{
			const char* fullName = const_cast<EffectShaderUserObject*>(this)->GetFullName();
			mNameHash.store(xxhash32(fullName ? fullName : ""), std::memory_order_release);
			mNameHashDirty.store(false, std::memory_order_release);
		}
	}
	return mNameHash.load(std::memory_order_acquire);
}

bool EffectShaderUserObject::IsStaticPropertyName(const char* name) const
{
	return name && mStaticPropertyNames.find(name) != mStaticPropertyNames.end();
}

bool EffectShaderUserObject::RequestRemoveUnusedProperties()
{
	if (!mUserShader)
		return false;

	// NOTE: properties are associated with the property scheme, they are removed
	//  when evaluation and rendering pipelines are stopped (see UserBufferShader::PublishPendingScheme)
	mRemoveUnusedRequested.store(true, std::memory_order_release);
	mUserShader->QueueSchemePublish();
	return true;
}

void EffectShaderUserObject::UpdateUnusedProperties(const std::vector<const ShaderPropertyScheme*>& schemes, bool doRemove)
{
	std::vector<FBProperty*> unusedProperties;

	for (int i = 0; i < PropertyList.GetCount(); ++i)
	{
		FBProperty* fbProperty = PropertyList[i];
		if (!fbProperty)
			continue;

		// keep properties of the object itself and properties added by a user (not made from uniforms)
		if (IsStaticPropertyName(fbProperty->GetName())
			|| fbProperty->IsUserProperty()
			|| fbProperty->IsReferenceProperty())
		{
			continue;
		}

		const char* propertyName = fbProperty->GetName();
		const bool isUsed = std::any_of(schemes.cbegin(), schemes.cend(), [propertyName](const ShaderPropertyScheme* scheme)
			{
				const ShaderProperty* shaderProperty = scheme->FindProperty(propertyName);
				return shaderProperty && shaderProperty->IsGeneratedByUniform();
			});
		if (isUsed)
			continue;

		unusedProperties.push_back(fbProperty);
	}

	if (doRemove)
	{
		for (FBProperty* fbProperty : unusedProperties)
		{
			LOGI("[%s] remove unused property %s\n", LongName.AsString(), fbProperty->GetName());
			PropertyRemove(fbProperty);
		}
		unusedProperties.clear();
	}

	mUnusedPropertyCount.store(static_cast<int>(unusedProperties.size()), std::memory_order_release);
}

FBProperty* EffectShaderUserObject::MakePropertyObjectSlot(const ShaderProperty& prop)
{
	// a slot to connect one scene model (any model, a light gives also a color and an intensity)
	// NOTE: no class filter on purpose (the same as in MakePropertySampler), a filter on a dynamic property
	//  is suspected of a heap failure on application exit (kbrowsing.dll). A non-model connection is ignored in ReadObjectSlot
	constexpr const bool isUser{ false };
	FBProperty* newProp = PropertyCreate(prop.GetName(), FBPropertyType::kFBPT_object, ANIMATIONNODE_TYPE_OBJECT, false, isUser, nullptr);
	if (FBPropertyListObject* listObjProp = FBCast<FBPropertyListObject>(newProp))
	{
		// a list slot (<name>_objects) takes several models, one per pass
		listObjProp->SetSingleConnect(!prop.HasFlag(PropertyFlag::IsObjectList));

		PropertyAdd(newProp);
		return newProp;
	}
	return nullptr;
}

FBProperty* EffectShaderUserObject::GetOrMakeProperty(const ShaderProperty& prop)
{
	// a uniform must not touch (remove, re-type or take over) a property of the object itself
	if (IsStaticPropertyName(prop.GetName()))
	{
		LOGE("[%s] uniform %s has the same name as a property of the effect object, skip it\n", LongName.AsString(), prop.GetName());
		return nullptr;
	}

	FBProperty* fbProperty = PropertyList.Find(prop.GetName());
	const FBPropertyType fbPropertyType = ShaderProperty::ShaderPropertyToFBPropertyType(prop);

	// NOTE: check not only user property, but also a property type !
	if (fbProperty && fbProperty->GetPropertyType() == fbPropertyType)
	{
		// a shader could change a single slot into a list slot (or back), connections are kept
		if (prop.HasFlag(PropertyFlag::IsObjectSlot) && FBIS(fbProperty, FBPropertyListObject))
		{
			if (FBPropertyListObject* listObjProp = FBCast<FBPropertyListObject>(fbProperty))
			{
				listObjProp->SetSingleConnect(!prop.HasFlag(PropertyFlag::IsObjectList));
			}
		}
		return fbProperty;
	}

	if (fbProperty && fbProperty->IsUserProperty())
	{
		// a custom property that a user has added, it is not ours to remove
		LOGE("[%s] uniform %s has the same name as a user property of another type, skip it\n", LongName.AsString(), prop.GetName());
		return nullptr;
	}

	if (fbProperty)
	{
		// the uniform has changed its type (shader was modified), a property can't be re-typed,
		//  remove the old one first, otherwise two properties with the same name are going to live in the property list
		//  and the property scheme could get associated with the outdated one
		LOGI("[%s] property %s has changed its type, re-creating it\n", LongName.AsString(), prop.GetName());
		PropertyRemove(fbProperty);
		fbProperty = nullptr;
	}

	// base on type, make a custom property
	switch (prop.GetType())
	{
	case EPropertyType::INT:
		fbProperty = MakePropertyInt(prop);
		break;
	case EPropertyType::FLOAT:
		fbProperty = MakePropertyFloat(prop);
		break;
	case EPropertyType::VEC2:
		fbProperty = MakePropertyVec2(prop);
		break;
	case EPropertyType::VEC3:
		fbProperty = (prop.HasFlag(PropertyFlag::IsObjectSlot)) ? MakePropertyObjectSlot(prop) : MakePropertyVec3(prop);
		break;
	case EPropertyType::VEC4:
		fbProperty = MakePropertyVec4(prop);
		break;
	case EPropertyType::TEXTURE:
		fbProperty = MakePropertySampler(prop);
		break;
	default:
		LOGE("[%s] not supported prop type for %s uniform\n", LongName.AsString(), prop.GetName());
	}

	if (!fbProperty)
	{
		LOGE("[%s] failed to make a property for %s uniform\n", LongName.AsString(), prop.GetName());
		return nullptr;
	}

	// a new property starts with the uniform initializer value (uniform float glow = 60.0;)
	// NOTE: only a made property, an existing one keeps its value (a value of a scene, a user change)
	SetInitialPropertyValue(fbProperty, prop);
	return fbProperty;
}

void EffectShaderUserObject::SetInitialPropertyValue(FBProperty* fbProperty, const ShaderProperty& prop)
{
	// see SetDefaultValueFromInitializer, these properties don't take the uniform value
	if (prop.HasFlag(PropertyFlag::IsObjectSlot) || prop.HasFlag(PropertyFlag::ConvertWorldToScreenSpace))
		return;

	const ShaderPropertyValue& defaultValue = prop.GetDefaultValue();
	const float* data = defaultValue.GetFloatData();
	const size_t count = defaultValue.GetNumberOfFloats();
	if (!data || count == 0)
		return;

	switch (fbProperty->GetPropertyType())
	{
	case FBPropertyType::kFBPT_int:
	{
		int ivalue = static_cast<int>(data[0]);
		fbProperty->SetData(&ivalue);
	} break;
	case FBPropertyType::kFBPT_bool:
	{
		bool bvalue = (data[0] != 0.0f);
		fbProperty->SetData(&bvalue);
	} break;
	case FBPropertyType::kFBPT_double:
	case FBPropertyType::kFBPT_Vector2D:
	case FBPropertyType::kFBPT_Vector3D:
	case FBPropertyType::kFBPT_ColorRGB:
	case FBPropertyType::kFBPT_Vector4D:
	case FBPropertyType::kFBPT_ColorRGBA:
	{
		double values[4]{ 0.0, 0.0, 0.0, 0.0 };
		for (size_t i = 0; i < count && i < 4; ++i)
		{
			values[i] = static_cast<double>(data[i]);
		}
		fbProperty->SetData(values);
	} break;
	default:
		break;
	}
}

/////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// UserBufferShader

uint32_t UserBufferShader::SHADER_NAME_HASH = xxhash32(UserBufferShader::SHADER_NAME);

UserBufferShader::UserBufferShader(EffectShaderUserObject* UserObject)
	: PostEffectBufferShader(UserObject)
	, mUserObject(UserObject)
{}

const char* UserBufferShader::GetName() const
{
	return (mUserObject) ? mUserObject->GetFullName() : SHADER_NAME;
}

uint32_t UserBufferShader::GetNameHash() const
{
	return (mUserObject) ? mUserObject->GetNameHash() : SHADER_NAME_HASH;
}

const char* UserBufferShader::GetUseMaskingPropertyName() const 
{
	return (mUserObject) ? mUserObject->UseMasking.GetName() : "Use Masking"; 
}
const char* UserBufferShader::GetMaskingChannelPropertyName() const 
{ 
	return (mUserObject) ? mUserObject->MaskingChannel.GetName() : "Masking Channel"; 
}

// NOTE: all variations share the vertex shader
const char* UserBufferShader::GetVertexFname(const int variationIndex) const
{
	return (mUserObject) ? mUserObject->VertexFile.AsString() : DEFAULT_VERTEX_SHADER_FILE;
}
//! get a filename of a fragment shader, for this effect, returns a relative filename
// NOTE: it's the base shader file (the variation 0). Variation files are found next to it
//  and loaded with absolute paths, see EffectShaderUserObject::LoadVariations
const char* UserBufferShader::GetFragmentFname(const int variationIndex) const
{
	return (mUserObject) ? mUserObject->FragmentFile.AsString() : DEFAULT_FRAGMENT_SHADER_FILE;
}

/// new feature to have several passes for a specified effect
int UserBufferShader::GetNumberOfPasses() const
{
	// a list object slot makes one pass per connected object, one pass without objects (the slot values are empty then)
	const int objectPassCount = GetObjectPassCount();
	if (objectPassCount >= 0)
		return std::clamp(objectPassCount, 1, MAX_OBJECT_PASSES);

	return (mUserObject) ? mUserObject->NumberOfPasses : 1;
}

void UserBufferShader::OnRenderBegin(PostEffectRenderContext& renderContextParent, PostEffectContextProxy* effectContext)
{
	const int objectPassCount = (effectContext)
		? ShaderPropertyStorage::ReadPassCount(effectContext->GetEffectPropertyValueMap(GetNameHash()))
		: -1;
	mObjectPassCount.store(objectPassCount, std::memory_order_release);
}

bool UserBufferShader::OnRenderPassBegin(const int pass, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext)
{
	// NOTE: iPass is uploaded by the base class (see BindPassUniforms)
	if (GetObjectPassCount() < 0 || !effectContext)
		return true;

	const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(GetNameHash());
	if (!readMap)
		return true;

	// a list slot and its companions keep a value per object, override the uniforms with the object of the pass
	for (const ShaderPropertyValue& value : *readMap)
	{
		int componentCount = 0;
		switch (value.GetType())
		{
		case EPropertyType::FLOAT:
		case EPropertyType::BOOL:
			componentCount = 1;
			break;
		case EPropertyType::VEC3:
			componentCount = 3;
			break;
		default:
			continue;
		}

		float passValue[4]{ 0.0f, 0.0f, 0.0f, 0.0f };
		if (!GetObjectSlotPassValue(value, componentCount, pass, passValue))
			continue;

		ShaderPropertyValue overrideValue(value);
		if (componentCount == 1)
			overrideValue.SetValue(passValue[0]);
		else
			overrideValue.SetValue(passValue[0], passValue[1], passValue[2]);

		renderContext.OverrideUniformValue(overrideValue);
	}

	return true;
}

void UserBufferShader::OnPropertySchemeUpdated(ShaderPropertyScheme* newScheme, const ShaderPropertyScheme* oldScheme)
{
	if (!newScheme || !mUserObject)
		return;

	// NOTE: properties of uniforms that the new shader doesn't have (or the compiler has stripped as unused)
	//  are kept, so a value and animation survive a shader edit. They are counted in UpdateUnusedProperties
	//  and removed with the Remove Unused Properties action only.

	// NOTE: variations with a uniform of the same name share one property, so a value is kept on a variation switch

	std::vector<uint32_t> skippedProperties;

	for (const auto& prop : newScheme->GetProperties())
	{
		if (!prop.IsGeneratedByUniform())
			continue;

		// a property can't have two types, the first variation with the uniform defines the type
		//  and the uniform of a different type in another variation is skipped
		const FBPropertyType fbPropertyType = ShaderProperty::ShaderPropertyToFBPropertyType(prop);
		const auto claimed = mClaimedPropertyTypes.find(prop.GetNameHash());
		if (claimed != mClaimedPropertyTypes.end() && claimed->second != fbPropertyType)
		{
			LOGE("[%s] uniform %s has a different type in another variation, skip it\n", mUserObject->LongName.AsString(), prop.GetName());
			skippedProperties.push_back(prop.GetNameHash());
			continue;
		}

		if (!mUserObject->GetOrMakeProperty(prop))
		{
			skippedProperties.push_back(prop.GetNameHash());
			continue;
		}
		mClaimedPropertyTypes.emplace(prop.GetNameHash(), fbPropertyType);
	}

	// a uniform that has no own property (a name conflict) must not read a value of another property
	for (const uint32_t nameHash : skippedProperties)
	{
		if (ShaderProperty* prop = newScheme->FindPropertyByHash(nameHash))
		{
			prop->SetFlag(PropertyFlag::SKIP, true);
			newScheme->AddWarning();
		}
	}
}

void UserBufferShader::PublishPendingScheme()
{
	const bool hasPendingSchemes = !mPendingPropertySchemes.empty();

	// property types are claimed across all variations of one publish (see OnPropertySchemeUpdated)
	mClaimedPropertyTypes.clear();
	PostEffectBufferShader::PublishPendingScheme();
	mClaimedPropertyTypes.clear();

	if (!mUserObject)
		return;

	mUserObject->ApplyPendingVariationNames();

	if (hasPendingSchemes)
	{
		// new schemes could have other uniforms, show properties of the selected variation
		constexpr bool force{ true };
		mUserObject->UpdateVariationPropertiesVisibility(force);
	}

	std::vector<const ShaderPropertyScheme*> schemes;
	int warnings = 0;
	for (int i = 0; i < GetNumberOfEvalPropertySchemes(); ++i)
	{
		const ShaderPropertyScheme* scheme = GetEvalPropertySchemePtr(i);
		if (scheme && !scheme->IsEmpty())
		{
			schemes.push_back(scheme);
			warnings += scheme->GetNumberOfWarnings();
		}
	}

	if (hasPendingSchemes)
	{
		// warnings of all variations, the schemes are ready and associated with FBProperties
		mUserObject->SetWarningCount(warnings);
	}

	bool doRemove = mUserObject->IsRemoveUnusedPropertiesRequested();
	mUserObject->mRemoveUnusedRequested.store(false, std::memory_order_release);

	// without a loaded shader every property looks unused, never remove them in that case
	const ShaderPropertyScheme* baseScheme = GetEvalPropertySchemePtr(0);
	const bool isLoaded = (mUserObject->GetLoadState() == EEffectLoadState::Loaded) && baseScheme && !baseScheme->IsEmpty();
	if (!isLoaded)
	{
		if (doRemove)
		{
			LOGE("[%s] shader is not loaded, skip removing unused properties\n", mUserObject->LongName.AsString());
		}
		return;
	}

	// NOTE: a property is used when any variation uses it. Properties of a failed variation look unused,
	//  they are counted, but never removed until every variation is loaded
	if (doRemove && !mUserObject->GetVariationsInfo().failedNames.empty())
	{
		LOGE("[%s] some variations are not loaded, skip removing unused properties\n", mUserObject->LongName.AsString());
		doRemove = false;
	}
	mUserObject->UpdateUnusedProperties(schemes, doRemove);
}

const char* UserBufferShader::GetVariationPropertyName() const
{
	// NOTE: without Use Variations there is one variation slot, any value falls back to the shader file
	return EffectShaderUserObject::VARIATION_PROPERTY_NAME;
}

//! grab from UI all needed parameters to update effect state (uniforms) during evaluation
bool UserBufferShader::OnCollectUI(PostEffectContextProxy* effectContext, int maskIndex) const
{
	// NOTE: system uniforms are uploaded in the render thread, see PostEffectBufferShader::Render
	return true;
}

EEffectBufferFormat UserBufferShader::GetBufferFormat() const
{
	// NOTE: read in the render thread, like Resolution (see RecalculateWidthAndHeight)
	if (!mUserObject)
		return EEffectBufferFormat::RGBA8;

	const EEffectBufferFormatProperty format = mUserObject->BufferFormat;
	return (format == eEffectBufferFormatRGBA16F) ? EEffectBufferFormat::RGBA16F : EEffectBufferFormat::RGBA8;
}

void EffectShaderUserObject::RecalculateWidthAndHeight(int& w, int& h) const
{
	switch (Resolution)
	{
	case eEffectResolutionDownscale2x:
		w = w / 2;
		h = h / 2;
		break;
	case eEffectResolutionDownscale4x:
		w = w / 4;
		h = h / 4;
		break;
	}
	w = std::max(1, w);
	h = std::max(1, h);
}
