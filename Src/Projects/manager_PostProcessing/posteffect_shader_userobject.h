
#pragma once

/** \file posteffect_shader_userobject.h

Sergei <Neill3d> Solokhin 2018-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- SDK include
#include <fbsdk/fbsdk.h>
#include "postprocessing_helper.h"
#include "posteffect_shader.h"

#include "glslShaderProgram.h"
#include <algorithm>
#include <atomic>
#include <vector>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

/*
* Render to texture or render to effects chain
*  In case of render to texture, the processing in stored in the post effect internal texture object
*   that object could be used as input for another effect
*  for example, the effect of screen space god rays require to render scene into a lighting texture (kind of downsampled bloom pass)
* 
* 
 system postfix for uniforms

 uniform float with
 _slider - double value with a range [0; 100]
 _flag - bool checkbox casted to float [0; 1]

 vec2
 _wstoss - convert vec3 property in world space into vec2 uniform in screen space

 vec3
 _color - color RGB picker

 vec4
 _color - color RGBA picker

*/

//--- Registration define

#define EFFECTSHADER_USEROBJECT__CLASSSTR	"EffectShaderUserObject"

/** Element Class implementation. (Asset system)
*	This should be placed in the source code file for a class.
*/
#define PostEffectFBElementClassImplementation(ClassName,AssetName,IconFileName)\
	HIObject RegisterElement##ClassName##Create(HIObject /*pOwner*/, const char* pName, void* /*pData*/){\
	ClassName* Class = new ClassName(pName); \
	Class->mAllocated = true; \
if (Class->FBCreate()){\
	__FBRemoveModelFromScene(Class->GetHIObject()); /* Hack in MoBu2013, we shouldn't add object to the scene/entity automatically*/\
	return Class->GetHIObject(); \
}\
else {\
	delete Class; \
	return NULL;\
}\
	}\
		FBLibraryModule(ClassName##Element){\
		FBRegisterObject(ClassName##R2, "Browsing/Templates/Shading Elements", AssetName, "", RegisterElement##ClassName##Create, true, IconFileName); \
		}

// forward
class EffectShaderUserObject;



enum EEffectResolution
{
	eEffectResolutionOriginal,
	eEffectResolutionDownscale2x,
	eEffectResolutionDownscale4x
};

// a pixel format of the effect buffers (the history, the output as a source of another effect, the passes)
enum EEffectBufferFormatProperty
{
	eEffectBufferFormatRGBA8,
	eEffectBufferFormatRGBA16F
};

/// result of the last shader loading attempt.
/// It is written by the thread that loads shaders (render thread) and read from UI, so it is kept as a plain value
enum class EEffectLoadState : int
{
	NotLoaded,		//!< a shader was never loaded
	Loaded,			//!< a shader is compiled and a property scheme is built
	FileNotFound,	//!< vertex or fragment file is not defined or could not be located
	LoadFailed		//!< shader files are found, but a compile or link has failed
};

////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/// <summary>
/// internal buffer shader that is going to be conneced to an internal post effect 
/// </summary>

class UserBufferShader : public PostEffectBufferShader
{
public:

	UserBufferShader(EffectShaderUserObject* UserObject);
	virtual ~UserBufferShader() = default;

	/// the base shader and its variation files (see ShaderVariations), the number of loaded slots
	virtual int GetNumberOfVariations() const override { return std::max(1, static_cast<int>(mVariations.size())); }

	//! an effect public name
	virtual const char* GetName() const override;
	uint32_t GetNameHash() const override;
	//! get a filename of vertex shader, for this effect. returns a relative filename
	virtual const char* GetVertexFname(const int variationIndex) const override;
	//! get a filename of a fragment shader, for this effect, returns a relative filename
	virtual const char* GetFragmentFname(const int variationIndex) const override;

	/// new feature to have several passes for a specified effect
	virtual int GetNumberOfPasses() const override;

	//! a list object slot defines the number of passes, read it from the collected values
	void OnRenderBegin(PostEffectRenderContext& renderContextParent, PostEffectContextProxy* effectContext) override;

	//! list object slot values of the pass object
	virtual bool OnRenderPassBegin(const int pass, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext) override;

	//! Buffer Format of the user object
	virtual EEffectBufferFormat GetBufferFormat() const override;

protected:
	friend class EffectShaderUserObject;
	
	static constexpr const char* SHADER_NAME = "User Effect";
	static uint32_t SHADER_NAME_HASH;

	static constexpr const char* DEFAULT_VERTEX_SHADER_FILE = "/GLSL/simple130.glslv";
	static constexpr const char* DEFAULT_FRAGMENT_SHADER_FILE = "/GLSL/test.glslf";

	//!< scene object, data container and interaction with the end user
	EffectShaderUserObject* mUserObject{ nullptr };
	
	virtual const char* GetUseMaskingPropertyName() const override;
	virtual const char* GetMaskingChannelPropertyName() const override;
	//!< if true, once shader is loaded, let's inspect all the uniforms and make properties from them
	virtual bool DoPopulatePropertiesFromUniforms() const override { return true; }

	//! grab from UI all needed parameters to update effect state (uniforms) during evaluation
	virtual bool OnCollectUI(PostEffectContextProxy* effectContext, int maskIndex) const override;

	//! the Variation enum property of the user object
	const char* GetVariationPropertyName() const override;

	//! a callback event to process a property added, so that we could make and associate component's FBProperty with it
	virtual void OnPropertySchemeUpdated(ShaderPropertyScheme* newScheme, const ShaderPropertyScheme* oldScheme) override;
	//! publish pending schemes or process a request to remove unused properties
	virtual void PublishPendingScheme() override;

private:
	//! property types claimed by variations during one publish, a uniform of another variation
	//!  with the same name and a different type is skipped (a property can't have two types)
	std::unordered_map<uint32_t, FBPropertyType> mClaimedPropertyTypes;

	//! number of objects connected to list object slots (one pass per object), -1 without a list slot
	//!  written in the render thread, read in UI to show the number in the Number Of Passes property
	std::atomic<int> mObjectPassCount{ -1 };

public:
	//! a number of passes defined by list object slots, -1 when the user defines the number of passes
	int GetObjectPassCount() const { return mObjectPassCount.load(std::memory_order_acquire); }

	//! an upper limit of passes made by a list object slot
	static constexpr int MAX_OBJECT_PASSES{ 64 };
};

////////////////////////////////////////////////////////////////////////////////////////////////////////////////
/// <summary>
/// A user object for one shader user object
///  that is designed to be connected to post processing effect
/// </summary>
class EffectShaderUserObject : public FBUserObject 
{
    //--- FiLMBOX declaration.
	FBClassDeclare(EffectShaderUserObject, FBUserObject)
	FBDeclareUserObject(EffectShaderUserObject)

public:
	//! a constructor
	EffectShaderUserObject(const char *pName = nullptr, HIObject pObject = nullptr);

    //--- FiLMBOX Construction/Destruction,
    virtual bool FBCreate() override;        //!< FiLMBOX Creation function.
    virtual void FBDestroy() override;       //!< FiLMBOX Destruction function.
	virtual bool FbxRetrieve(FBFbxObject* pFbxObject, kFbxObjectStore pStoreWhat) override;

	virtual bool PlugNotify(FBConnectionAction pAction, FBPlug* pThis, int pIndex, FBPlug* pPlug, FBConnectionType pConnectionType, FBPlug* pNewPlug) override;

public: // PROPERTIES

	FBPropertyInt				UniqueClassId;
	FBPropertyAnimatableBool	Active;
	
	// texture is going to use the source chain size
	// TODO: customize the size, to have a downsample option, upsample option and custom defined size option
	
	FBPropertyBaseEnum<EEffectResolution> Resolution;
	//! RGBA8 or RGBA16F for the effect buffers: the history (historySampler), the output as a source of another effect,
	//!  the passes. An effect in the effects chain writes into the chain buffer (RGBA8), its history keeps the format
	FBPropertyBaseEnum<EEffectBufferFormatProperty> BufferFormat;

	FBPropertyListObject		OutputVideo; //!< in case of render to texture, let's expose it in the FBVideoMemory

	FBPropertyString			VertexFile;   //!< vertex shader file to evaluate
	FBPropertyString			FragmentFile; //!< fragment shader file to evaluate

	FBPropertyAction			ReloadShaders;
	FBPropertyAction			RemoveUnusedProperties; //!< remove properties of uniforms that the current shader doesn't use
	FBPropertyAction			OpenFolder; // open a folder where the shader file is located (if found)
	FBPropertyAction			ExportShaderScheme;
	FBPropertyString			Status; //!< read only, a short text about the shader state: Not connected, Not loaded, Reload pending, Ok, Error
	FBPropertyBool				GenerateMipMaps;
	FBPropertyAction			ResetToDefault;

	FBPropertyBool				UseMasking;
	FBPropertyBaseEnum<EMaskingChannel>	MaskingChannel;
	
	FBPropertyInt				NumberOfPasses; //!< define in how many passes the shader should be executed (global variable iPass)

	// compile fragment shader with a ShaderToy compatibility
	FBPropertyBool				UseShaderToyCompatibility;

	// variations are files next to the shader file, named <shader>_<name>, for example blur_soft.glslf for blur.glslf
	FBPropertyBool				UseVariations; //!< look for variation files on a shader reload
	FBPropertyString			VariationNames; //!< saved order of variation names, so an added or a missing file doesn't renumber others

	//! an enum "Variation" (not animatable) is a dynamic property (an enum list of variation names is filled on a shader load),
	//!  the first item is the shader file, others follow the order of Variation Names
	static constexpr const char* VARIATION_PROPERTY_NAME = "Variation";
	FBProperty* FindVariationProperty();

public:

	bool RequestShadersReload();
	bool DoReloadShaders();
	bool DoOpenFolderWithShader();
	bool DoExportShaderScheme();

	// calculate absolute paths for vertex and fragment shaders
	// return false in case a given effect file is not found under the expected location
	bool CalculateShaderFilePaths(std::filesystem::path& vertexShaderPath, std::filesystem::path& fragmentShaderPath);

	bool IsNeedToReloadShaders() const { return mReloadShaders; }
	void SetReloadShadersState(bool state) { mReloadShaders = state; }

	// the shader loading result, thread-safe. Shown to the user in the Status property
	EEffectLoadState GetLoadState() const { return mLoadState.load(std::memory_order_acquire); }
	void SetLoadState(EEffectLoadState state) { mLoadState.store(state, std::memory_order_release); }
	// number of non-critical problems found while the property scheme was made (skipped uniforms, etc.)
	int GetWarningCount() const { return mWarningCount.load(std::memory_order_acquire); }
	void SetWarningCount(int count) { mWarningCount.store(count, std::memory_order_release); }

	// properties made from shader uniforms are kept when a uniform is gone (or stripped by the compiler as unused),
	//  so that the value and animation survive a shader edit. They are removed on the user request only.
	bool RequestRemoveUnusedProperties();
	bool IsRemoveUnusedPropertiesRequested() const { return mRemoveUnusedRequested.load(std::memory_order_acquire); }
	// number of shader properties that the current shader doesn't use
	int GetUnusedPropertyCount() const { return mUnusedPropertyCount.load(std::memory_order_acquire); }
	// count (and remove if requested) properties that none of the given schemes (variations) use, call when pipelines are stopped
	void UpdateUnusedProperties(const std::vector<const ShaderPropertyScheme*>& schemes, bool doRemove);

	/// UI thread, hide properties of uniforms that other variations have, but the selected variation doesn't use.
	///  Properties are kept (with values and animation), so they come back on a switch to a variation that uses them.
	///  @param force update even if the selected variation hasn't changed (a new property scheme is published)
	void UpdateVariationPropertiesVisibility(bool force);
	/// UI thread, for every user effect object, a selected variation could be changed
	static void UpdateAllVariationPropertiesVisibility();

	/// UI thread, a list object slot defines the number of passes, show it in Number Of Passes (read only),
	///  the user value is restored when the passes are not defined by a list slot anymore
	void UpdateNumberOfPassesProperty();

	// a property that is published by the object itself (not made from a shader uniform)
	bool IsStaticPropertyName(const char* name) const;

	// variations found on the last shader load, thread-safe
	struct VariationsInfo
	{
		std::vector<std::string> names; //!< names of variations 1.., the variation 0 is the shader file
		std::vector<std::string> failedNames; //!< variations that are missing or have failed to compile
	};
	VariationsInfo GetVariationsInfo() const;
	// UI thread, when pipelines are stopped, write the merged variation names into the Variation Names property
	//  and update the Variation enum items
	void ApplyPendingVariationNames();

	// a hash of the object full name, the key of effect property values. It is cached,
	//  because it is requested several times per frame from evaluation and render threads
	uint32_t GetNameHash() const;
	// the object is renamed, the hash is going to be recalculated on a next request
	void InvalidateNameHash() { mNameHashDirty.store(true, std::memory_order_release); }

	// is the effect (directly or through other effects) connected to a post processing data
	bool IsConnectedToPostProcessing(int depth = 0);
	// compose a text for the Status property
	std::string ComposeStatusText();

	PostEffectBufferShader* GetUserShaderPtr() const { return mUserShader.get(); }

	//! own mask channel of the effect (Use Masking and Masking Channel), -1 for the global mask
	int GetOwnMaskIndex() { return (UseMasking) ? static_cast<int>(MaskingChannel.AsInt()) : -1; }
	//! write the own mask channel into the user shader, the render binds that mask (see PostEffectBufferShader::Render)
	void UpdateUserShaderMaskIndex()
	{
		if (mUserShader)
			mUserShader->SetMaskIndex(GetOwnMaskIndex());
	}

	// recalculate width and height based on shader resolution option
	void RecalculateWidthAndHeight(int& w, int& h) const;

protected:

	friend class ToolPostProcessing;
	friend class UserBufferShader;

    FBString			mText;
	// NOTE: a new effect is waiting for the first load. The flag is written from the render thread and read from UI
	std::atomic<bool>	mReloadShaders{ true };
	std::atomic<EEffectLoadState>	mLoadState{ EEffectLoadState::NotLoaded };
	std::atomic<int>	mWarningCount{ 0 };
	std::atomic<int>	mUnusedPropertyCount{ 0 };
	std::atomic<bool>	mRemoveUnusedRequested{ false };

	mutable std::atomic<uint32_t>	mNameHash{ 0 };
	mutable std::atomic<bool>		mNameHashDirty{ true };
	mutable std::mutex				mNameHashMutex;
	std::string			mStatusText; //!< storage for a string that is returned from the Status property getter

	// NOTE: variations are loaded in the render thread, the info is read from UI
	mutable std::mutex	mVariationsMutex;
	VariationsInfo		mVariationsInfo;
	std::string			mPendingVariationNames; //!< merged names to write into the Variation Names property
	bool				mHasPendingVariationNames{ false };
	std::vector<std::string> mPendingVariationItems; //!< items of the Variation enum
	bool				mHasPendingVariationItems{ false };

	int					mVisibleVariation{ -1 }; //!< UI thread, a variation that property visibility is updated for
	bool				mIsPropertyViewReloadPending{ false }; //!< UI thread, hidden flags are changed, reselect to rebuild the property view

	bool				mIsNumberOfPassesBySystem{ false }; //!< UI thread, Number Of Passes shows a number of list slot objects
	int					mUserNumberOfPasses{ 1 }; //!< UI thread, a user value of Number Of Passes, restored when the system releases it

	// load variation files of the shader, the base shader is already loaded as the variation 0
	void LoadVariations(const std::filesystem::path& vertexPath, const std::filesystem::path& fragmentPath);

	//! names of properties published in FBCreate, shader uniforms must not touch them
	std::unordered_set<std::string> mStaticPropertyNames;
	
	std::unique_ptr<PostEffectBufferShader>		mUserShader;
	
	virtual PostEffectBufferShader* MakeANewClassInstance();

	void	DefaultValues();
	void	LoadFromConfig(const char *sessionFilter=nullptr);
	void	LoadFarValueFromConfig();

	FBProperty* MakePropertyInt(const ShaderProperty& prop);
	FBProperty* MakePropertyFloat(const ShaderProperty& prop);
	FBProperty* MakePropertyVec2(const ShaderProperty& prop);
	FBProperty* MakePropertyVec3(const ShaderProperty& prop);
	FBProperty* MakePropertyVec4(const ShaderProperty& prop);
	FBProperty* MakePropertySampler(const ShaderProperty& prop);
	FBProperty* MakePropertyObjectSlot(const ShaderProperty& prop);

	FBProperty* GetOrMakeProperty(const ShaderProperty& prop);
	//! a made property takes the default value of the shader property (the uniform initializer, see ShaderPropertyScheme::ReadUniformInitialValues)
	void SetInitialPropertyValue(FBProperty* fbProperty, const ShaderProperty& prop);

	static void ActionReloadShaders(HIObject pObject, bool value);
	static void ActionRemoveUnusedProperties(HIObject pObject, bool value);
	static void ActionOpenFolder(HIObject pObject, bool value);
	static void ActionExportShaderScheme(HIObject pObject, bool value);

	//! a getter of the read only Status property
	static const char* GetStatusText(HIObject pObject);
};
