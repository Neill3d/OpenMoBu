#pragma once

/**	\file	posteffect_shader.h

Sergei <Neill3d> Solokhin 2025-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include "posteffect_rendercontext.h"
#include "posteffect_history.h"
#include "shaderproperty_generation.h"
#include <atomic>
#include <memory>
#include <unordered_map>
#include <filesystem>

// forward
class FrameBuffer;
class PostEffectBuffers;
class GLSLShaderProgram;
class ShaderPropertyStorage;
class PostEffectBufferShader;

/// <summary>
/// uniforms needed for a common effect functionality, masking, clipping, etc.
/// </summary>
namespace CommonEffect {
	inline constexpr GLint ColorSamplerSlot = 0;
	inline constexpr GLint DepthSamplerSlot = 1;
	inline constexpr GLint LinearDepthSamplerSlot = 2;
	inline constexpr GLint WorldNormalSamplerSlot = 3;
	/// <summary>
	/// glsl sampler slot binded for a mask texture
	/// </summary>
	inline constexpr GLint MaskSamplerSlot = 4;

	inline constexpr GLint HistorySamplerSlot = 5; //!< the effect output of its previous draw (historySampler)

	inline constexpr GLint UserSamplerSlot = 6; // for custom user texture input
};

// evaluate the property scheme, read property values and store them into effect shader property value storage
class EffectShaderPropertyProcessor
{
public:

	//! grab from UI all needed parameters to update effect state (uniforms) during evaluation
	// in case of evaluation, the method must be thread-safe
	// the property values should be written into the ShaderPropertyStorage (effectContext)
	bool CollectUIValues(FBComponent* component, PostEffectContextProxy* effectContext, const PostEffectBufferShader* effectShader, int maskIndex);

private:

};

/// <summary>
/// effect with one or more gpu shaders (number of variations, mostly 1)
/// to process the effects chain input image with a defined number of passes
/// </summary>
class PostEffectBufferShader
{
public:

	PostEffectBufferShader(FBComponent* ownerComponent);
	virtual ~PostEffectBufferShader();

	FBComponent* GetOwner() const { return mOwner; }

	//! expires when the effect is destroyed. A prepared effects chain and collected property values keep raw pointers
	//!  to effects (a user effect object could be deleted after the evaluation), they check the token before the use
	//!  (see PostEffectChain::Render, ShaderPropertyValue::GetShaderUserObject)
	//! NOTE: weak_ptr is thread-safe, the token could be taken in the evaluation thread
	using LifetimeToken = std::weak_ptr<const void>;
	LifetimeToken GetLifetimeToken() const { return mLifetime; }

	bool IsActive() const { return isActive; }
	void SetActive(const bool value) { isActive = value; }

	/// number of variations of the same effect, but with a different algorithm (for instance, 3 ways of making a lens flare effect)
	virtual int GetNumberOfVariations() const = 0;

	/// repeated call of the shader (define iPass uniform to distinguish)
	virtual int GetNumberOfPasses() const { return 1; }

	//! an effect public name
	virtual const char* GetName() const = 0;
	virtual uint32_t GetNameHash() const = 0;
	//! get a filename of vertex shader, for this effect. returns a relative filename
	virtual const char* GetVertexFname(const int variationIndex) const = 0;
	//! get a filename of a fragment shader, for this effect, returns a relative filename
	virtual const char* GetFragmentFname(const int variationIndex) const = 0;

	// does shader uses the scene depth sampler (part of a system input)
	virtual bool IsDepthSamplerUsed() const;
	// does shader uses the scene linear depth sampler (part of a system input)
	virtual bool IsLinearDepthSamplerUsed() const;

	virtual bool IsMaskSamplerUsed() const;
	// does shader read its own output of the previous draw (historySampler), it requests a history buffer
	virtual bool IsHistorySamplerUsed() const;
	virtual bool IsWorldNormalSamplerUsed() const;

	/// load and initialize shader from a specified location, vname and fname are computed absolute path
	bool Load(const int variationIndex, const std::filesystem::path& vname, const std::filesystem::path& fname, bool useShaderToyCompatibility=false);

	/// <summary>
	/// use \ref GetVertexFname and \ref GetFragmentFname to load a shader variance
	///  the shaderLocation is calculated from system paths, scene current path
	/// </summary>
	bool Load(const std::filesystem::path& shadersLocation, bool useShaderToyCompatibility=false);

	bool Load();

	//! get a pointer to a (current variance) shader program
	GLSLShaderProgram* GetShaderPtr();
	const GLSLShaderProgram* GetShaderPtr() const;

	/// <summary>
	/// the given buffer shader will process the given inputTextureId and write result into dst frame buffer
	/// @param dstBuffer defines which buffer render into
	/// @param colorAttachment defines which color attachment of the dstBuffer to render into
	/// @param inputTextureId defines the input texture to process
	/// </summary>
	void Render(PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext);

	// number of shaders in properties that are used as sources for this effect
	int GetNumberOfSourceShaders(const PostEffectContextProxy* effectContext) const;
	bool HasAnySourceShaders(const PostEffectContextProxy* effectContext) const;

	bool HasAnySourceTextures(const PostEffectContextProxy* effectContext) const;

	// get a source effect by index
	using SourceShadersMapConst = std::vector<const ShaderPropertyValue*>;
	const SourceShadersMapConst GetSourceShadersConst(PostEffectContextProxy* effectContext) const;

	using SourceShadersMap = std::vector<ShaderPropertyValue*>;
	SourceShadersMap GetSourceShaders(PostEffectContextProxy* effectContext) const;

	using SourceTexturesMap = std::vector<ShaderPropertyValue*>;
	SourceTexturesMap GetSourceTextures(PostEffectContextProxy* effectContext) const;

	// means that processing will use smaller size of a buffer
	void SetDownscaleMode(const bool value);
	bool IsDownscaleMode() const { return isDownscale; }

	// shader version, increments on every shader reload
	int GetVersion() const { return version; }

	// TODO: mask index is like a pre-defined input connection
	//! define internal mask channel index or -1 for default, it comes from a user input (UI)
	void SetMaskIndex(const int maskIndex) { mMaskIndex = maskIndex; }
	//! get defined mask channel index
	int GetMaskIndex() const { return mMaskIndex; }

protected:

	bool CheckShadersPath(const std::filesystem::path& path) const;

protected:
	friend class EffectShaderPropertyProcessor;
	friend class PostEffectRenderContext;

	
	// NOTE: the property scheme is rebuilt in the render thread (it needs a GL program to reflect uniforms),
	//  while the evaluation thread reads the scheme and its FBProperties at the same time.
	//  So the new scheme is used for rendering right away, but it gets associated with FBProperties
	//  and becomes visible for the evaluation only in \ref PublishPendingSchemes, when both pipelines are stopped.

	// NOTE: there is one scheme per variation. Every variation is a separate program with own uniform locations,
	//  so all schemes are rebuilt and published together and a variation switch doesn't need a rebuild

	using SchemeList = std::vector<std::shared_ptr<const ShaderPropertyScheme>>;
	SchemeList mRenderPropertySchemes; //!< property schemes to use in render thread, one per variation
	SchemeList mEvalPropertySchemes; //!< property schemes to use in evaluation thread, one per variation
	std::vector<std::shared_ptr<ShaderPropertyScheme>> mPendingPropertySchemes; //!< rebuilt schemes that are waiting to be published
	//!< a component to associate the pending scheme with (the owner or the post process data),
	//!<  it is validated when published, the component could be destroyed in between (file new)
	//!< NOTE: not an SDK handle on purpose, a shader could be destroyed after the SDK is shut down
	FBComponent* mPendingSchemeComponent{ nullptr };
	//!< the scene generation when the pending component was taken, an older one means the component could be destroyed
	uint32_t mPendingSchemeGeneration{ SceneGeneration::NotAssociated };
	//!< the scene generation of the published (evaluation) scheme, written in publish, read in the render thread
	std::atomic<uint32_t> mEvalSchemeGeneration{ SceneGeneration::NotAssociated };
	//!< render thread only, the scene generation of the last scheme rebuild, so a stale scheme is rebuilt once per generation
	uint32_t mRebuiltSchemeGeneration{ SceneGeneration::NotAssociated };

	// associate a pending scheme with FBProperties and make it visible for the evaluation thread
	virtual void PublishPendingScheme();

public:
	// add the shader into a list of shaders that are going to be processed in \ref PublishPendingSchemes
	void QueueSchemePublish();

protected:

	ShaderPropertyProxy UseMaskingProperty;
	//!< a common property of the component that selects a variation, it has no uniform
	ShaderPropertyProxy VariationProperty;

	// register common properties, like use masking, masking channel, top/bottom clipping, etc.
	void MakeCommonProperties(ShaderPropertyScheme* scheme);

	// register properties in the scheme, properties that could be not directly shader uniforms
	virtual void OnPopulateProperties(ShaderPropertyScheme* scheme) {}

	// user object can make new fb properties according to populated property scheme
	// NOTE: called in \ref PublishPendingSchemes, when both evaluation and rendering pipelines are stopped
	virtual void OnPropertySchemeUpdated(ShaderPropertyScheme* newScheme, const ShaderPropertyScheme* oldScheme) {}

	// the new scheme is associated with FBProperties and is about to be used for rendering
	virtual void OnPropertySchemeAssociated(const ShaderPropertyScheme* newScheme) {}

public:
	
	//! the property scheme of the current variation for the render thread (uniform locations, override uniforms)
	const ShaderPropertyScheme* GetPropertySchemePtr() const;
	//! the property scheme of the evaluated variation for the evaluation thread (collecting values from FBProperties)
	const ShaderPropertyScheme* GetEvalPropertySchemePtr() const;
	//! the property scheme of the given variation for the evaluation thread
	const ShaderPropertyScheme* GetEvalPropertySchemePtr(int variationIndex) const;
	//! number of evaluation schemes (variations) that are published
	int GetNumberOfEvalPropertySchemes() const { return static_cast<int>(mEvalPropertySchemes.size()); }

	/// process all shaders with a rebuilt property scheme. It makes and removes FBProperties (a UI change),
	///  so call it in the UI thread and only when the evaluation of effect contexts is blocked
	///  (see PostProcessingManager::PublishPendingSchemes)
	static void PublishPendingSchemes();
	/// is any shader waiting for its property scheme to be published
	static bool HasPendingSchemes();

	virtual int GetNumberOfProperties() const;
	virtual const ShaderProperty& GetProperty(int index) const;
	virtual const ShaderProperty* FindProperty(const std::string_view name) const;
	const ShaderProperty* FindPropertyByUniformName(const std::string_view name) const;

	//! is being called after \ref Load is succeed
	//!  so we could initialized some property or system uniform locations of the given variation program
	bool InitializeUniforms(ShaderPropertyScheme* scheme, int variationIndex);

	// apply default values to uniforms of the given variation program
	void UploadDefaultValues(ShaderPropertyScheme* scheme, int variationIndex);

	/**
	* When one of the uniforms is a texture which is connected to a result of another effect,
	* then in this procedure we are going to trigger the render of that effect to have the texture ready
	* @param skipTextureProperties can be useful for multipass uniform update, when textures are already bound
	*/
	void AutoUploadUniforms(const PostEffectRenderContext& renderContext,
		const PostEffectContextProxy* effectContext, bool skipTextureProperties);

protected:

	// upload system uniforms (resolution, time, camera, etc.) of the bound program, render thread only
	void	BindSystemUniforms(const PostEffectRenderContext& renderContext, const PostEffectContextProxy* effectContext) const;
	void	TryUseGlobalMasking(const PostEffectContextProxy* effectContext) const;
	// upload the iPass system uniform of the bound program, render thread only
	void	BindPassUniforms(int passIndex) const;

	inline GLint GetSystemUniformLoc(ShaderSystemUniform u) const noexcept {
		return GetPropertySchemePtr()->GetSystemUniformLoc(u);
	}

protected:

	// variations of post effect
	// NOTE: a variation is selected in the evaluation thread (see \ref GetVariationPropertyName) and it's stored
	//  together with the collected property values, so the render thread uses the program that matches the values

	int mCurrentVariation{ 0 }; //!< render thread, the variation of the shader program that is rendered
	mutable std::atomic<int> mEvalVariation{ 0 }; //!< evaluation thread, the variation that property values are collected for
	bool bIsNeedToUpdatePropertyScheme{ false };
	bool isActive{ true };
	// variations of shader program for the given effect
	std::vector<std::unique_ptr<GLSLShaderProgram>>	mVariations;
	//! uniform initializer values of each variation program, read once the program is linked (see Load, InitializeUniforms)
	std::vector<ShaderPropertyScheme::UniformInitialValues> mVariationInitialValues;

	//! evaluation thread, read the variation property (see \ref GetVariationPropertyName) of the component
	//!  the value is not clamped, an out of range or not loaded variation falls back to 0 in the caller
	int ReadVariationProperty(FBComponent* component, const PostEffectContextProxy* effectContext) const;

	//! render thread, select the variation of the program to render, an out of range index falls back to 0
	void SetCurrentVariation(const int index);
	inline int GetCurrentVariation() const noexcept { return mCurrentVariation; }
	//! evaluation thread, a variation that the property values are collected for
	inline int GetEvalVariation() const noexcept { return mEvalVariation.load(std::memory_order_acquire); }
	void FreeShaders();

public:
	//! render thread, keep the given number of variation slots (programs of extra slots are released)
	void SetNumberOfVariationSlots(int count);
	//! render thread, release a program of the variation, the slot stays (a variation that has failed to load)
	void ResetVariation(int variationIndex);

protected:

	//! a program of the given variation or nullptr
	GLSLShaderProgram* GetVariationShaderPtr(int variationIndex) const;

	friend class ShaderPropertyWriter;

protected:

	FBComponent* mOwner{ nullptr }; //!< scene component which used to communicate with a user and a scene

private:
	std::shared_ptr<const void> mLifetime{ std::make_shared<char>('\0') }; //!< see GetLifetimeToken

protected:

	bool isDownscale{ false };
	int version{ 0 }; //!< keep track of resolution modifications, inc version everytime we change resolution
	std::atomic<uint32_t> mLoadGeneration{ 0 }; //!< a unique value of every shader load, an effect history of another load is not valid
	
	int mMaskIndex{ -1 }; //!< which mask channel the effect is use (-1 for a default, globally defined mask channel)

	//!< TODO: masking property in the UI, should we move it into input connection ?!
	virtual const char* GetUseMaskingPropertyName() const = 0;
	virtual const char* GetMaskingChannelPropertyName() const = 0;
	//!< an enum (or an int) property of the component that selects the variation (0 is the first one),
	//!<  nullptr for an effect with one variation. The property is a part of the common properties (see MakeCommonProperties)
	virtual const char* GetVariationPropertyName() const { return nullptr; }
	//!< if true, once shader is loaded, let's inspect all the uniforms and make properties from them
	virtual bool DoPopulatePropertiesFromUniforms() const = 0;

	
	// should be thread safe, write into effect context
	virtual bool OnCollectUI(PostEffectContextProxy* effectContext, int maskIndex) const { return true; }
	virtual void OnUniformsUploaded(int passIndex) {}

	//! bind effect shader program
	virtual bool Bind();
	//! unbind effect shader program
	virtual void UnBind();

	// we going to render all input connected effect shaders and prepare input connected textures
	void PreRender(PostEffectRenderContext& renderContextParent, PostEffectContextProxy* effectContext) const;

	// call at the beginning of the Render method
	virtual void OnRenderBegin(PostEffectRenderContext& renderContextParent, PostEffectContextProxy* effectContext) {}

	//! derived classes could have own preparation steps before each pass
	virtual bool OnRenderPassBegin(int passIndex, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext) { return true; }
	
	virtual void RenderPass(int passIndex, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext);

	// call at the end of the Render method
	virtual void OnRenderEnd(PostEffectRenderContext& renderContextParent, PostEffectContextProxy* effectContext) {}

	//
	// HISTORY of the effect output (historySampler)

	// a pixel format of the effect buffers: the history, the output as a source of another effect, the passes
	//  NOTE: an effect drawn in the effects chain writes into the chain buffer (RGBA8), its history keeps the format
	virtual EEffectBufferFormat GetBufferFormat() const { return EEffectBufferFormat::RGBA8; }

public:
	// a pixel format of the effect buffers (see GetBufferFormat), a source effect output is rendered in it
	[[nodiscard]] EEffectBufferFormat GetEffectBufferFormat() const { return GetBufferFormat(); }

private:

	// a history of the draw site, nullptr when the current shader doesn't read historySampler
	EffectHistory* RequestHistory(const PostEffectRenderContext& renderContext) const;
	// what the current draw depends on, a history drawn with other keys is not valid
	EffectHistoryKeys MakeHistoryKeys(const PostEffectContextProxy* effectContext) const;
	// bind the previous output and upload history* uniforms (they are "no history" values without a history)
	void BindHistory(const EffectHistory* history, uint64_t frameIndex, const EffectHistoryKeys& keys,
		const PostEffectContextProxy* effectContext) const;
	// the final pass goes into the history, then it's copied into the target of the effect
	void RenderFinalPass(int passIndex, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext,
		EffectHistory* history, uint64_t frameIndex, const EffectHistoryKeys& keys);
};
