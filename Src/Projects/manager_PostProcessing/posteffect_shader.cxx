
/**	\file	posteffect_shader.cxx

Sergei <Neill3d> Solokhin 2025-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- Class declaration
#include "postpersistentdata.h"
#include "posteffect_buffers.h"
#include "posteffect_context.h"
#include "shaderproperty_storage.h"
#include "mobu_logging.h"
#include "hashUtils.h"
#include "FileUtils.h"
#include "ShaderToyShaderProgram.h"
#include "posteffect_shader_userobject.h"
#include "posteffect_objectslot.h"
#include "gl_texture_trace.h"
#include "posteffect_scenetexture.h"

#include <algorithm>
#include <mutex>
#include <vector>

namespace _PostEffectBufferShaderInternal
{
	// shaders with a rebuilt property scheme that is waiting to be published
	// NOTE: the registry is never destroyed on purpose, shaders are destroyed during the application exit
	//  (static context data, scene objects) and could outlive function-local statics of the plugin
	std::mutex& GetPendingMutex()
	{
		static std::mutex* m = new std::mutex();
		return *m;
	}
	std::vector<PostEffectBufferShader*>& GetPendingShaders()
	{
		static auto* shaders = new std::vector<PostEffectBufferShader*>();
		return *shaders;
	}

	// a post process data is a scene user object, check that it still exists before using a stored pointer
	bool IsUserObjectInScene(const FBComponent* component)
	{
		FBScene* scene = FBSystem::TheOne().Scene;
		if (!component || !scene)
			return false;

		for (int i = 0, count = scene->UserObjects.GetCount(); i < count; ++i)
		{
			if (scene->UserObjects[i] == component)
				return true;
		}
		return false;
	}
};

/////////////////////////////////////////////////////////////////////////
// PostEffectBufferShader

PostEffectBufferShader::PostEffectBufferShader(FBComponent* ownerIn)
	: mOwner(ownerIn)
{
	// NOTE: there is always at least one (empty) scheme, so scheme accessors never return nullptr
	mRenderPropertySchemes.push_back(std::make_shared<const ShaderPropertyScheme>());
	mEvalPropertySchemes = mRenderPropertySchemes;
}

const ShaderPropertyScheme* PostEffectBufferShader::GetPropertySchemePtr() const
{
	const int index = (mCurrentVariation >= 0 && mCurrentVariation < static_cast<int>(mRenderPropertySchemes.size()))
		? mCurrentVariation : 0;
	return mRenderPropertySchemes[index].get();
}

const ShaderPropertyScheme* PostEffectBufferShader::GetEvalPropertySchemePtr() const
{
	return GetEvalPropertySchemePtr(GetEvalVariation());
}

const ShaderPropertyScheme* PostEffectBufferShader::GetEvalPropertySchemePtr(int variationIndex) const
{
	const int index = (variationIndex >= 0 && variationIndex < static_cast<int>(mEvalPropertySchemes.size()))
		? variationIndex : 0;
	return mEvalPropertySchemes[index].get();
}

int PostEffectBufferShader::ReadVariationProperty(FBComponent* component, const PostEffectContextProxy* effectContext) const
{
	if (!GetVariationPropertyName())
		return 0;

	// NOTE: every variation has the common properties, the first scheme is always there
	const ShaderPropertyScheme* scheme = GetEvalPropertySchemePtr(0);
	const ShaderProperty* shaderProperty = (scheme) ? scheme->GetProperty(VariationProperty) : nullptr;
	if (!shaderProperty)
		return 0;

	// scene components could be destroyed since the scheme was associated, find the property by name then
	FBProperty* fbProperty = (scheme->IsAssociationCurrent())
		? shaderProperty->GetFBProperty()
		: ShaderPropertyScheme::FindFBProperty(component, *shaderProperty);

	if (!fbProperty)
		return 0;

	const FBPropertyType fbType = fbProperty->GetPropertyType();
	if (fbType != FBPropertyType::kFBPT_enum && fbType != FBPropertyType::kFBPT_int)
		return 0;

	int variation = 0;
	fbProperty->GetData(&variation, sizeof(int), effectContext ? effectContext->GetEvaluateInfo() : nullptr);
	return variation;
}

GLSLShaderProgram* PostEffectBufferShader::GetVariationShaderPtr(int variationIndex) const
{
	if (variationIndex >= 0 && variationIndex < static_cast<int>(mVariations.size()))
		return mVariations[variationIndex].get();
	return nullptr;
}

PostEffectBufferShader::~PostEffectBufferShader()
{
	{
		using namespace _PostEffectBufferShaderInternal;
		std::lock_guard<std::mutex> lock(GetPendingMutex());
		auto& shaders = GetPendingShaders();
		shaders.erase(std::remove(begin(shaders), end(shaders), this), end(shaders));
	}

	FreeShaders();
}

void PostEffectBufferShader::QueueSchemePublish()
{
	using namespace _PostEffectBufferShaderInternal;
	std::lock_guard<std::mutex> lock(GetPendingMutex());
	auto& shaders = GetPendingShaders();
	if (std::find(begin(shaders), end(shaders), this) == end(shaders))
	{
		shaders.push_back(this);
	}
}

void PostEffectBufferShader::PublishPendingSchemes()
{
	using namespace _PostEffectBufferShaderInternal;
	// NOTE: the lock is kept while publishing, so a shader can't be destroyed in the middle of it
	std::lock_guard<std::mutex> lock(GetPendingMutex());
	auto& shaders = GetPendingShaders();
	for (PostEffectBufferShader* shader : shaders)
	{
		shader->PublishPendingScheme();
	}
	shaders.clear();
}

bool PostEffectBufferShader::HasPendingSchemes()
{
	using namespace _PostEffectBufferShaderInternal;
	std::lock_guard<std::mutex> lock(GetPendingMutex());
	return !GetPendingShaders().empty();
}

void PostEffectBufferShader::PublishPendingScheme()
{
	if (mPendingPropertySchemes.empty())
		return;

	// the owner lives as long as the shader, the post process data could be destroyed after the scheme was built
	FBComponent* component = mPendingSchemeComponent;
	bool isAssociationValid = true;
	if (component && component != GetOwner())
	{
		if (!SceneGeneration::IsCurrent(mPendingSchemeGeneration))
		{
			// a scene change after the scheme was built, the component could be destroyed and a new one could get its address,
			//  the scheme stays not associated and it's rebuilt for the current component (see Render)
			component = nullptr;
			isAssociationValid = false;
		}
		else if (!_PostEffectBufferShaderInternal::IsUserObjectInScene(component))
		{
			component = nullptr;
		}
	}

	const uint32_t generation = isAssociationValid ? SceneGeneration::Current() : SceneGeneration::NotAssociated;

	SchemeList newEvalSchemes;
	newEvalSchemes.reserve(mPendingPropertySchemes.size());

	for (size_t i = 0; i < mPendingPropertySchemes.size(); ++i)
	{
		ShaderPropertyScheme* newScheme = mPendingPropertySchemes[i].get();
		const ShaderPropertyScheme* oldScheme = (i < mEvalPropertySchemes.size()) ? mEvalPropertySchemes[i].get() : nullptr;

		// user object could make new FBProperties according to the new scheme
		OnPropertySchemeUpdated(newScheme, oldScheme);
		newScheme->AssociateFBProperties(component);
		OnPropertySchemeAssociated(newScheme);

		newScheme->SetAssociatedGeneration(generation);
		newEvalSchemes.push_back(std::move(mPendingPropertySchemes[i]));
	}

	mEvalPropertySchemes = std::move(newEvalSchemes);
	mEvalSchemeGeneration.store(generation, std::memory_order_release);
	mPendingPropertySchemes.clear();
	mPendingSchemeComponent = nullptr;
	mPendingSchemeGeneration = SceneGeneration::NotAssociated;
}

void PostEffectBufferShader::MakeCommonProperties(ShaderPropertyScheme* scheme)
{
	if (const char* maskingPropName = GetUseMaskingPropertyName())
	{
		scheme->AddProperty(ShaderProperty("Mask Texture", "maskSampler", nullptr))
			.SetFlag(PropertyFlag::SYSTEM, true)
			.SetType(EPropertyType::TEXTURE)
			.SetRequired(false)
			.SetDefaultValue(CommonEffect::MaskSamplerSlot);

		UseMaskingProperty = scheme->AddProperty(ShaderProperty(maskingPropName, "useMasking", nullptr))
			.SetFlag(PropertyFlag::SYSTEM, true)
			.SetFlag(PropertyFlag::IsFlag, true)
			.SetRequired(false)
			.SetType(EPropertyType::FLOAT)
			.GetProxy();
	}
	
	// a variation selector, the value is read before collecting other values (see EffectShaderPropertyProcessor::CollectUIValues),
	//  so it's never uploaded as a uniform
	if (const char* variationPropName = GetVariationPropertyName())
	{
		VariationProperty = scheme->AddProperty(ShaderProperty(variationPropName, "", nullptr))
			.SetFlag(PropertyFlag::SYSTEM, true)
			.SetFlag(PropertyFlag::SKIP, true)
			.SetType(EPropertyType::INT)
			.SetRequired(false)
			.GetProxy();
	}

	scheme->AddProperty(ShaderProperty(PostPersistentData::UPPER_CLIP, "upperClip", nullptr))
		.SetFlag(PropertyFlag::SYSTEM, true)
		.SetType(EPropertyType::FLOAT)
		.SetRequired(false)
		.SetScale(0.01f);

	scheme->AddProperty(ShaderProperty(PostPersistentData::LOWER_CLIP, "lowerClip", nullptr))
		.SetFlag(PropertyFlag::SYSTEM, true)
		.SetType(EPropertyType::FLOAT)
		.SetRequired(false)
		.SetFlag(PropertyFlag::INVERT_VALUE, true)
		.SetScale(0.01f);

}

const char* PostEffectBufferShader::GetName() const
{
	return "empty";
}

// load and initialize shader from a specified location

void PostEffectBufferShader::SetCurrentVariation(const int index)
{
	// NOTE: every variation has own property scheme, a switch doesn't need a scheme rebuild
	//  a variation that has failed to load has no program, the first variation is used instead
	const GLSLShaderProgram* shader = GetVariationShaderPtr(index);
	mCurrentVariation = (shader && shader->IsValid()) ? index : 0;
}
namespace _PostEffectShaderInternal
{
	// a unique value of every shader load of any effect, see mLoadGeneration
	std::atomic<uint32_t> gLoadCounter{ 0 };

	uint32_t NextLoadGeneration()
	{
		return gLoadCounter.fetch_add(1, std::memory_order_acq_rel) + 1;
	}
};

void PostEffectBufferShader::FreeShaders()
{
	mVariations.clear();
	mVariationInitialValues.clear();
	mLoadGeneration.store(_PostEffectShaderInternal::NextLoadGeneration(), std::memory_order_release);
}

void PostEffectBufferShader::SetNumberOfVariationSlots(const int count)
{
	mVariations.resize(static_cast<size_t>(std::max(1, count)));
	bIsNeedToUpdatePropertyScheme = true;
}

void PostEffectBufferShader::ResetVariation(const int variationIndex)
{
	if (variationIndex < 0)
		return;

	if (variationIndex >= static_cast<int>(mVariations.size()))
	{
		mVariations.resize(static_cast<size_t>(variationIndex) + 1);
	}
	mVariations[variationIndex].reset();
	if (variationIndex < static_cast<int>(mVariationInitialValues.size()))
	{
		mVariationInitialValues[variationIndex].clear();
	}
	bIsNeedToUpdatePropertyScheme = true;
	mLoadGeneration.store(_PostEffectShaderInternal::NextLoadGeneration(), std::memory_order_release);
}


bool PostEffectBufferShader::Load(const int variationIndex, const std::filesystem::path& vname, const std::filesystem::path& fname, bool useShaderToyCompatibility)
{
	if (variationIndex < 0 || vname.empty() || fname.empty())
	{
		LOGE("[PostEffectBufferShader %s]: load shader with a provided wrong index or vertex / fragment path \n", GetName());
		SetActive(false);
		return false;
	}

	const bool isIndexExisting = (variationIndex < static_cast<int>(mVariations.size()));
	if (isIndexExisting)
	{
		mVariations[variationIndex].reset();
	}
	if (variationIndex < static_cast<int>(mVariationInitialValues.size()))
	{
		mVariationInitialValues[variationIndex].clear();
	}

	std::unique_ptr<GLSLShaderProgram> shader = (useShaderToyCompatibility) 
		? std::make_unique<ShaderToyShaderProgram>()
		: std::make_unique<GLSLShaderProgram>();

	if (!shader->LoadShaders(vname, fname))
	{
		LOGE("[PostEffectBufferShader %s]: failed to load variation %d (%ls, %ls)\n",
			GetName(), variationIndex, vname.c_str(), fname.c_str());
		SetActive(false);
		return false;
	}

	// NOTE: a slot index is the variation index, skipped slots (failed variations) stay empty
	if (!isIndexExisting)
	{
		mVariations.resize(static_cast<size_t>(variationIndex) + 1);
	}
	mVariations[variationIndex].swap(shader);

	// NOTE: the program is just linked, no value is uploaded yet, uniforms have their initializer values
	if (variationIndex >= static_cast<int>(mVariationInitialValues.size()))
	{
		mVariationInitialValues.resize(static_cast<size_t>(variationIndex) + 1);
	}
	mVariationInitialValues[variationIndex] = ShaderPropertyScheme::ReadUniformInitialValues(mVariations[variationIndex]->GetProgramObj());

	bIsNeedToUpdatePropertyScheme = true;
	mLoadGeneration.store(_PostEffectShaderInternal::NextLoadGeneration(), std::memory_order_release);
	SetActive(true);
	return true;
}

bool PostEffectBufferShader::Load(const std::filesystem::path& shadersLocation, bool useShaderToyCompatibility)
{
	if (shadersLocation.empty())
		return false;

	for (int i = 0; i < GetNumberOfVariations(); ++i)
	{
		const char* vertexName = GetVertexFname(i);
		const char* fragmentName = GetFragmentFname(i);

		if (!vertexName || !*vertexName || !fragmentName || !*fragmentName)
		{
			return false;
		}

		// relative_path() tolerates existing names such as
		// "/GLSL/simple130.glslv".
		const std::filesystem::path vertexRelativePath = std::filesystem::path(AnsiToWide(vertexName)).relative_path();
		const std::filesystem::path fragmentRelativePath = std::filesystem::path(AnsiToWide(fragmentName)).relative_path();

		const std::filesystem::path vertexPath = (shadersLocation / vertexRelativePath).lexically_normal();
		const std::filesystem::path fragmentPath = (shadersLocation / fragmentRelativePath).lexically_normal();

		if (!Load(i, vertexPath, fragmentPath, useShaderToyCompatibility))
		{
			return false;
		}
	}

	return true;
}

bool PostEffectBufferShader::CheckShadersPath(const std::filesystem::path& basePath) const
{
	if (basePath.empty() || GetNumberOfVariations() <= 0)
		return false;

	const char* shaderNames[] = {
		GetVertexFname(0),
		GetFragmentFname(0)
	};

	LOGV("[CheckShadersPath] testing path %ls\n", basePath.c_str());

	for (const char* shaderName : shaderNames)
	{
		if (!shaderName || !*shaderName)
			return false;

		// Handles existing names beginning with "/GLSL".
		const std::filesystem::path relativePath = std::filesystem::path(AnsiToWide(shaderName)).relative_path();
		const std::filesystem::path fullPath = (basePath / relativePath).lexically_normal();

		std::error_code error;
		const bool exists = std::filesystem::is_regular_file(fullPath, error);

		if (!exists)
		{
			LOGV("[CheckShadersPath] %ls was not found for the %s shader\n", fullPath.c_str(), GetName());
			return false;
		}
	}

	return true;
}

bool PostEffectBufferShader::Load()
{
	const int variationCount = GetNumberOfVariations();

	if (variationCount <= 0)
		return false;

	for (int i = 0; i < variationCount; ++i)
	{
		const char* vertexName = GetVertexFname(i);
		const char* fragmentName = GetFragmentFname(i);

		if (!vertexName || !*vertexName || !fragmentName || !*fragmentName)
		{
			LOGE("[PostEffectBufferShader %s]: empty shader filename for variation %d\n", GetName(), i);
			return false;
		}

		const auto vertexPath = FindEffectLocation(std::filesystem::path(AnsiToWide(vertexName)));
		const auto fragmentPath = FindEffectLocation(std::filesystem::path(AnsiToWide(fragmentName)));

		if (!vertexPath || !fragmentPath)
		{
			LOGE("[PostEffectBufferShader %s]: failed to find variation %d shaders (%s, %s)\n", GetName(), i, vertexName, fragmentName);
			return false;
		}

		if (!Load(i, *vertexPath, *fragmentPath))
			return false;
	}

	return true;
}

bool EffectShaderPropertyProcessor::CollectUIValues(FBComponent* component, PostEffectContextProxy* effectContext, const PostEffectBufferShader* effectShader, int maskIndex)
{
	if (!component || !effectShader || !effectContext)
		return false;

	// the variation is selected here and it's passed to the render thread together with the values,
	//  values keep uniform locations of the variation program (see PostEffectBufferShader::Render)
	int variation = effectShader->ReadVariationProperty(component, effectContext);
	if (variation < 0 || variation >= effectShader->GetNumberOfEvalPropertySchemes())
	{
		variation = 0;
	}
	// a variation that has failed to load has an empty scheme, the first variation is rendered instead
	if (variation > 0 && effectShader->GetEvalPropertySchemePtr(variation)->IsEmpty())
	{
		variation = 0;
	}
	effectShader->mEvalVariation.store(variation, std::memory_order_release);

	const ShaderPropertyScheme* propertyScheme = effectShader->GetEvalPropertySchemePtr(variation);

	if (!propertyScheme || propertyScheme->IsEmpty())
		return false;

	ShaderPropertyStorage::EffectMap* effectMap = effectContext->GetEffectPropertyMap();
	if (!effectMap)
		return false;

	const uint32_t nameHash = effectShader->GetNameHash();
	ShaderPropertyStorage::PropertyValueMap& writeMap = (*effectMap)[nameHash];
	
	writeMap.clear();
	writeMap.reserve(propertyScheme->GetNumberOfProperties() + 1);
	ShaderPropertyStorage::WriteVariation(writeMap, variation);

	// a scene model connected to an object slot is read once, a slot and its companion uniforms share it
	ObjectSlotCache objectSlots;

	// NOTE: scene components could be destroyed since the scheme was associated (file new / open, merge, delete),
	//  cached FBProperties must not be touched then. Properties are found by name in the given component
	//  until the scheme is rebuilt and published again, a frame or two after the scene change
	const bool isAssociationCurrent = propertyScheme->IsAssociationCurrent();
	FBComponent* lookupComponent = (isAssociationCurrent) ? nullptr : component;

	for (const auto& shaderProperty : propertyScheme->GetProperties())
	{
		ShaderPropertyValue value(shaderProperty.GetDefaultValue());

		if (shaderProperty.HasFlag(PropertyFlag::IsObjectCompanion))
		{
			const ObjectSlotList slotList = objectSlots.Get(propertyScheme, shaderProperty.GetObjectSlotNameHash(), effectContext, lookupComponent);
			WriteObjectSlotListValue(value, slotList, shaderProperty.GetObjectSlotField());
			writeMap.emplace_back(std::move(value));
			continue;
		}

		if (!shaderProperty.HasFlag(PropertyFlag::SKIP))
		{
			FBProperty* fbProperty = (isAssociationCurrent)
				? shaderProperty.GetFBProperty()
				: ShaderPropertyScheme::FindFBProperty(lookupComponent, shaderProperty);

			if (fbProperty)
			{
				const FBPropertyType fbType = fbProperty->GetPropertyType();
				if (fbType == FBPropertyType::kFBPT_object && shaderProperty.HasFlag(PropertyFlag::IsObjectSlot))
				{
					// a scene model, the uniform gets its world position
					const ObjectSlotList slotList = objectSlots.Get(propertyScheme, shaderProperty.GetNameHash(), effectContext, lookupComponent);
					WriteObjectSlotListValue(value, slotList, ObjectSlotField::Position);
				}
				else if (fbType == FBPropertyType::kFBPT_object)
				{
					shaderProperty.ReadTextureConnections(value, fbProperty);
					if (value.GetType() == EPropertyType::SHADER_USER_OBJECT
						&& value.GetShaderUserObject<EffectShaderUserObject>())
					{
						EffectShaderUserObject* shaderUserObject = value.GetShaderUserObject<EffectShaderUserObject>();

						if (shaderUserObject && shaderUserObject->GetUserShaderPtr())
						{
							// a source effect renders with its own mask channel
							shaderUserObject->UpdateUserShaderMaskIndex();
							CollectUIValues(shaderUserObject, effectContext, shaderUserObject->GetUserShaderPtr(), maskIndex);
						}
					}
				}

				ShaderProperty::ReadFBPropertyValue(fbProperty, value, shaderProperty, effectContext, maskIndex);
			}
		}

		if (value.GetType() == EPropertyType::NONE)
		{
			LOGE("[EffectShaderPropertyProcessor] property %s has no value and will be skipped\n", shaderProperty.GetName());
			continue;
		}

		writeMap.emplace_back(std::move(value));
	}

	// TODO:
	/*
	if (UseMaskingProperty && effectContext->GetPostProcessData()
		&& effectContext->GetPostProcessData()->EnableMaskingForAllEffects)
	{
		ShaderPropertyValue value(UseMaskingProperty->GetDefaultValue());
		VERIFY(value.GetNameHash() != 0);
		value.SetValue(true);
		VERIFY(ShaderPropertyStorage::CheckPropertyExists(writeMap, value.GetNameHash()) == false);
		writeMap.emplace_back(std::move(value));
	}
	*/

	// a list object slot makes one pass per connected object, the render thread reads the number with the values
	if (objectSlots.GetListObjectCount() >= 0)
	{
		ShaderPropertyStorage::WritePassCount(writeMap, objectSlots.GetListObjectCount());
	}

	return effectShader->OnCollectUI(effectContext, maskIndex);
}

int PostEffectBufferShader::GetNumberOfSourceShaders(const PostEffectContextProxy* effectContext) const
{
	int count = 0;
	const uint32_t effectNameHash = GetNameHash();
	if (const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(effectNameHash))
	{
		for (const ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::SHADER_USER_OBJECT
				&& value.GetShaderUserObject<EffectShaderUserObject>())
			{
				++count;
			}
		}
	}
	
	return count;
}

bool PostEffectBufferShader::HasAnySourceShaders(const PostEffectContextProxy* effectContext) const
{
	const uint32_t nameHash = GetNameHash();// nameContext.GetNameHash();
	if (const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash))
	{
		for (const ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::SHADER_USER_OBJECT
				&& value.GetShaderUserObject<EffectShaderUserObject>())
			{
				return true;
			}
		}
	}

	return false;
}

bool PostEffectBufferShader::HasAnySourceTextures(const PostEffectContextProxy* effectContext) const
{
	const uint32_t nameHash = GetNameHash();
	if (const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash))
	{
		for (const ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::TEXTURE
				&& value.GetTexture<FBTexture>())
			{
				return true;
			}
		}
	}

	return false;
}

const PostEffectBufferShader::SourceShadersMapConst PostEffectBufferShader::GetSourceShadersConst(PostEffectContextProxy* effectContext) const
{
	SourceShadersMapConst sourceShaders;

	const uint32_t nameHash = GetNameHash();
	if (const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash))
	{
		for (const ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::SHADER_USER_OBJECT
				&& value.GetShaderUserObject<EffectShaderUserObject>())
			{
				sourceShaders.emplace_back(&value);
			}
		}
	}
	
	return sourceShaders;
}

PostEffectBufferShader::SourceShadersMap PostEffectBufferShader::GetSourceShaders(PostEffectContextProxy* effectContext) const
{
	SourceShadersMap sourceShaders;

	const uint32_t nameHash = GetNameHash();
	if (ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash))
	{
		for (ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::SHADER_USER_OBJECT
				&& value.GetShaderUserObject<EffectShaderUserObject>())
			{
				sourceShaders.emplace_back(&value);
			}
		}
	}

	return sourceShaders;
}

PostEffectBufferShader::SourceTexturesMap PostEffectBufferShader::GetSourceTextures(PostEffectContextProxy* effectContext) const
{
	SourceTexturesMap sourceTextures;

	const uint32_t nameHash = GetNameHash();
	if (ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash))
	{
		for (ShaderPropertyValue& value : *readMap)
		{
			if (value.GetType() == EPropertyType::TEXTURE
				&& value.GetTexture<FBTexture>())
			{
				sourceTextures.emplace_back(&value);
			}
		}
	}

	return sourceTextures;
}

GLSLShaderProgram* PostEffectBufferShader::GetShaderPtr() {
	if (mCurrentVariation >= 0 && mCurrentVariation < static_cast<int>(mVariations.size()))
		return mVariations[mCurrentVariation].get();
	return nullptr;
}

const GLSLShaderProgram* PostEffectBufferShader::GetShaderPtr() const {
	if(mCurrentVariation >= 0 && mCurrentVariation < static_cast<int>(mVariations.size()))
		return mVariations[mCurrentVariation].get();
	return nullptr;
}

void PostEffectBufferShader::RenderPass(int passIndex, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext)
{
	// bind an input source image for processing by the effect

	glBindTexture(GL_TEXTURE_2D, renderContext.srcTextureId);

	if (renderContext.generateMips)
	{
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	}
	else
	{
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	}

	// apply effect into dst buffer
	renderContext.targetFramebuffer->Bind(renderContext.colorAttachment);

	drawOrthoQuad2d(renderContext.width, renderContext.height);
	
	renderContext.targetFramebuffer->UnBind(renderContext.generateMips);
}

void PostEffectBufferShader::PreRender(PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext) const
{
	//
	// pre-process source textures

	PostEffectBufferShader::SourceTexturesMap sourceTextures = GetSourceTextures(effectContext);

	// bind sampler from a media resource texture
	for (ShaderPropertyValue* propValue : sourceTextures)
	{
		FBTexture* texture = propValue->GetTexture<FBTexture>();
		if (!texture)
			continue;

		// NOTE: TextureOGLId is not trusted, a scene texture is initialized again on a switch of the gl context
		//  (the viewer, a file render), see SceneTextureTracker
		int textureId = static_cast<int>(SceneTextureTracker::Acquire(texture));

		if (GLTrace::Enabled())
		{
			GLTrace::ProbeOnContextChange("PreRender");
			FBVideo* video = texture->Video;
			const FBVideoClip* clip = FBIS(video, FBVideoClip) ? static_cast<FBVideoClip*>(video) : nullptr;
			GLTrace::CheckSceneTexture(texture->LongName, static_cast<GLuint>(textureId),
				clip ? static_cast<int>(clip->Width) : 0, clip ? static_cast<int>(clip->Height) : 0);
		}

		if (textureId > 0)
		{
			// DONE: write value to the associated shader property
			GLint userTextureSlot = renderContext.userTextureSlot;
			
			// TODO: this value is probably not used!
			propValue->SetValue(userTextureSlot);
			renderContext.OverrideUniform(GetPropertySchemePtr(), { -1, propValue->GetNameHash() }, static_cast<float>(userTextureSlot));

			glActiveTexture(GL_TEXTURE0 + userTextureSlot);
			glBindTexture(GL_TEXTURE_2D, textureId);
			glActiveTexture(GL_TEXTURE0);

			// update index of a next free slot
			renderContext.userTextureSlot = userTextureSlot + 1;
		}
	}

	//
	// pre-process source shaders

	PostEffectBufferShader::SourceShadersMap sourceShaders = GetSourceShaders(effectContext);

	for (ShaderPropertyValue* propValue : sourceShaders)
	{
		EffectShaderUserObject* userObject = propValue->GetShaderUserObject<EffectShaderUserObject>();
		PostEffectBufferShader* bufferShader = userObject->GetUserShaderPtr();
		if (!bufferShader)
			continue;

		if (userObject->IsNeedToReloadShaders())
		{
			if (!userObject->DoReloadShaders())
			{
				continue;
			}
		}

		// bind sampler from another rendered buffer shader
		// NOTE: the pool doesn't compare formats, a format is a part of the name
		const EEffectBufferFormat sourceFormat = bufferShader->GetEffectBufferFormat();
		const std::string bufferName = std::string(GetName()) + "_" + std::string(userObject->LongName)
			+ GetBufferFormatNameSuffix(sourceFormat);
		const uint32_t bufferNameKey = xxhash32(bufferName);

		int effectW = renderContext.width;
		int effectH = renderContext.height;
		userObject->RecalculateWidthAndHeight(effectW, effectH);

		PostEffectBuffers* buffers = renderContext.buffers;
		constexpr bool autoResize = false;
		FrameBuffer* buffer = buffers->RequestFramebuffer(bufferNameKey, effectW, effectH, PostEffectBuffers::GetFlagsForSingleColorBuffer(), 1, autoResize,
			[sourceFormat](FrameBuffer* framebuffer) {
				SetFramebufferColorFormat(framebuffer, 1, sourceFormat);
			});

		// NOTE: a separate name, the source effect renders into its own buffer with its own size
		PostEffectRenderContext sourceContext(renderContext);

		sourceContext.width = effectW;
		sourceContext.height = effectH;
		sourceContext.targetFramebuffer = buffer;
		sourceContext.colorAttachment = 0;
		sourceContext.ClearOverrideUniforms();
		// a source effect has its own history for every effect that reads it
		sourceContext.historySiteKey = xxhash32(bufferName + "_history");

		bufferShader->Render(sourceContext, effectContext);
		
		const GLuint bufferTextureId = buffer->GetColorObject();
		//buffers->ReleaseFramebuffer(bufferNameKey);

		// DONE: write value to the associated shader property
		GLint userTextureSlot = renderContext.userTextureSlot;
		
		// TODO: this value is probably not used!
		propValue->SetValue(userTextureSlot);
		renderContext.OverrideUniform(GetPropertySchemePtr(), { -1, propValue->GetNameHash() }, static_cast<float>(userTextureSlot));
		// bind input buffers
		glActiveTexture(GL_TEXTURE0 + userTextureSlot);
		glBindTexture(GL_TEXTURE_2D, bufferTextureId);
		glActiveTexture(GL_TEXTURE0);

		// update index of a next free slot
		renderContext.userTextureSlot = userTextureSlot + 1;
	}
}

// dstBuffer - main effects chain target and it's current target colorAttachment
void PostEffectBufferShader::Render(PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext)
{
	// the program has to match the variation the property values were collected for (see EffectShaderPropertyProcessor)
	if (effectContext)
	{
		SetCurrentVariation(ShaderPropertyStorage::ReadVariation(effectContext->GetEffectPropertyValueMap(GetNameHash())));
	}

	if (!GetShaderPtr() || !GetShaderPtr()->IsValid())
		return;

	if (GetNumberOfPasses() == 0)
		return;
	
	OnRenderBegin(renderContext, effectContext);
	
	const uint32_t sceneGeneration = SceneGeneration::Current();
	if (!bIsNeedToUpdatePropertyScheme
		&& mEvalSchemeGeneration.load(std::memory_order_acquire) != sceneGeneration
		&& mRebuiltSchemeGeneration != sceneGeneration)
	{
		// scene components could be destroyed since the scheme was associated (file new / open, merge, delete),
		//  rebuild it to associate with the current components
		bIsNeedToUpdatePropertyScheme = true;
	}

	if (bIsNeedToUpdatePropertyScheme)
	{
		// change context, reload shader, we have to re-initialize property schemes of all variations with new ones
		const int variationCount = std::max(1, static_cast<int>(mVariations.size()));

		SchemeList newRenderSchemes;
		std::vector<std::shared_ptr<ShaderPropertyScheme>> newPendingSchemes;
		newRenderSchemes.reserve(variationCount);
		newPendingSchemes.reserve(variationCount);

		for (int i = 0; i < variationCount; ++i)
		{
			std::shared_ptr<ShaderPropertyScheme> newPropertyScheme = std::make_shared<ShaderPropertyScheme>();

			// a variation that has failed to load gets an empty scheme, the evaluation falls back to the first variation then
			const GLSLShaderProgram* variationShader = GetVariationShaderPtr(i);
			if (variationShader && variationShader->IsValid())
			{
				MakeCommonProperties(newPropertyScheme.get());
				OnPopulateProperties(newPropertyScheme.get());
				InitializeUniforms(newPropertyScheme.get(), i);
			}

			newRenderSchemes.push_back(newPropertyScheme);
			newPendingSchemes.push_back(std::move(newPropertyScheme));
		}

		// new schemes are used for rendering right away, FBProperties are made and associated
		//  when both pipelines are stopped (see PublishPendingSchemes)
		mPendingSchemeComponent = GetOwner() ? GetOwner() : effectContext->GetPostProcessData();
		mPendingSchemeGeneration = sceneGeneration;
		mRebuiltSchemeGeneration = sceneGeneration;
		mRenderPropertySchemes = std::move(newRenderSchemes);
		mPendingPropertySchemes = std::move(newPendingSchemes);
		QueueSchemePublish();

		bIsNeedToUpdatePropertyScheme = false;
	}
	
	PreRender(renderContext, effectContext);

	// an own mask channel of the effect, the bound mask is restored at the end (sources are rendered with own masks in PreRender)
	struct MaskRestoreScope
	{
		PostEffectRenderContext& context;
		GLuint prevTextureId{ 0 };
		bool active{ false };
		~MaskRestoreScope()
		{
			if (!active)
				return;
			glActiveTexture(GL_TEXTURE0 + CommonEffect::MaskSamplerSlot);
			glBindTexture(GL_TEXTURE_2D, prevTextureId);
			glActiveTexture(GL_TEXTURE0);
			context.boundMaskTextureId = prevTextureId;
		}
	} maskRestoreScope{ renderContext };

	if (mMaskIndex >= 0 && mMaskIndex < PostEffectRenderContext::MASK_COUNT)
	{
		const GLuint maskTextureId = renderContext.maskTextureIds[mMaskIndex];
		if (maskTextureId != 0 && maskTextureId != renderContext.boundMaskTextureId)
		{
			glActiveTexture(GL_TEXTURE0 + CommonEffect::MaskSamplerSlot);
			glBindTexture(GL_TEXTURE_2D, maskTextureId);
			glActiveTexture(GL_TEXTURE0);

			// nested renders (sub-effects of this effect) restore to this mask
			maskRestoreScope.prevTextureId = renderContext.boundMaskTextureId;
			maskRestoreScope.active = true;
			renderContext.boundMaskTextureId = maskTextureId;
		}
	}

	if (!Bind())
	{
		return;
	}

	PostEffectRenderContext renderContextPass = renderContext;
	PostEffectBuffers* buffers = renderContext.buffers;
	
	// system uniforms, properties uniforms, could trigger other effects to render
	BindSystemUniforms(renderContext, effectContext);

	// the output of the previous draw at this site (historySampler), the final pass writes the current one
	const uint64_t frameIndex = (buffers) ? buffers->GetFrameIndex() : 0;
	EffectHistory* history = RequestHistory(renderContext);
	const EffectHistoryKeys historyKeys = MakeHistoryKeys(effectContext);
	BindHistory(history, frameIndex, historyKeys, effectContext);

	if (GetNumberOfPasses() == 1)
	{
		constexpr int passIndex{ 0 };
		OnRenderPassBegin(passIndex, renderContextPass, effectContext); // override uniforms could be updated here
		BindPassUniforms(passIndex);

		constexpr bool skipTextureUniforms = false;
		AutoUploadUniforms(renderContextPass, effectContext, skipTextureUniforms);
		TryUseGlobalMasking(effectContext);
		OnUniformsUploaded(passIndex);

		// last one goes into dst buffer
		const int finalPassIndex = GetNumberOfPasses() - 1;
		RenderFinalPass(finalPassIndex, renderContextPass, effectContext, history, frameIndex, historyKeys);
	}
	else
	{
		const int finalPassIndex = GetNumberOfPasses() - 1;

		// intermediate passes go into a buffer of the effect format
		// NOTE: the pool doesn't compare formats, a format is a part of the name
		const EEffectBufferFormat passesFormat = GetBufferFormat();
		const std::string bufferName = std::string(GetName()) + "_passes" + GetBufferFormatNameSuffix(passesFormat);
		const uint32_t bufferNameKey = xxhash32(bufferName);

		constexpr int numberOfColorAttachments = 2;
		constexpr bool autoResize = false;
		FrameBuffer* buffer = buffers->RequestFramebuffer(bufferNameKey, renderContext.width, renderContext.height, PostEffectBuffers::GetFlagsForSingleColorBuffer(), numberOfColorAttachments, autoResize,
			[passesFormat, numberOfColorAttachments](FrameBuffer* framebuffer) {
				SetFramebufferColorFormat(framebuffer, numberOfColorAttachments, passesFormat);
			});
		PingPongData pingPongData;
		FramebufferPingPongHelper pingPongHelper(*buffer, pingPongData);
		GLuint srcTextureId = renderContext.srcTextureId;

		for (int passIndex = 0; passIndex < finalPassIndex; ++passIndex)
		{
			renderContextPass = renderContext;
			renderContextPass.srcTextureId = srcTextureId;
			renderContextPass.targetFramebuffer = pingPongHelper.GetPtr();
			renderContextPass.colorAttachment = pingPongHelper.GetWriteAttachment();

			// here the derived class could update some property values for the given pass
			OnRenderPassBegin(passIndex, renderContextPass, effectContext);
			BindPassUniforms(passIndex);

			const bool skipTextureUniforms = (passIndex > 0); // only for the first pass we use the original input texture
			AutoUploadUniforms(renderContextPass, effectContext, skipTextureUniforms);
			TryUseGlobalMasking(effectContext);
			OnUniformsUploaded(passIndex);

			RenderPass(passIndex, renderContextPass, effectContext);

			//
			pingPongHelper.Swap();

			// the input for the next pass
			srcTextureId = pingPongHelper.GetPtr()->GetColorObject(pingPongHelper.GetReadAttachment());
		}

		// final pass into the destination buffer
		renderContextPass = renderContext;
		renderContextPass.srcTextureId = srcTextureId;

		OnRenderPassBegin(finalPassIndex, renderContextPass, effectContext);
		BindPassUniforms(finalPassIndex);
		AutoUploadUniforms(renderContextPass, effectContext, false);
		TryUseGlobalMasking(effectContext);
		OnUniformsUploaded(finalPassIndex);

		RenderFinalPass(finalPassIndex, renderContextPass, effectContext, history, frameIndex, historyKeys);
	}

	UnBind();

	if (history)
	{
		glActiveTexture(GL_TEXTURE0 + CommonEffect::HistorySamplerSlot);
		glBindTexture(GL_TEXTURE_2D, 0);
		glActiveTexture(GL_TEXTURE0);
	}

	OnRenderEnd(renderContext, effectContext);
}

EffectHistory* PostEffectBufferShader::RequestHistory(const PostEffectRenderContext& renderContext) const
{
	// NOTE: a history exists only for a shader (a variation) that reads historySampler,
	//  an unused sampler is stripped by the compiler and has no location
	if (!renderContext.isHistoryAllowed || !renderContext.buffers
		|| GetSystemUniformLoc(ShaderSystemUniform::HISTORY_SAMPLER_2D) < 0)
	{
		return nullptr;
	}

	const uint32_t siteKey = (renderContext.historySiteKey != 0)
		? renderContext.historySiteKey
		: xxhash32(std::string(GetName()) + "_history");

	return renderContext.buffers->RequestHistory(siteKey, renderContext.width, renderContext.height, GetBufferFormat());
}

EffectHistoryKeys PostEffectBufferShader::MakeHistoryKeys(const PostEffectContextProxy* effectContext) const
{
	EffectHistoryKeys keys;
	if (effectContext)
	{
		keys.camera = effectContext->GetCamera();
		keys.postProcessData = effectContext->GetPostProcessData();
		keys.renderSession = effectContext->GetRenderSession();
	}
	keys.sceneGeneration = SceneGeneration::Current();
	keys.shaderGeneration = mLoadGeneration.load(std::memory_order_acquire);
	keys.variation = GetCurrentVariation();
	return keys;
}

void PostEffectBufferShader::BindHistory(const EffectHistory* history, uint64_t frameIndex, const EffectHistoryKeys& keys,
	const PostEffectContextProxy* effectContext) const
{
	// NOTE: without a history the "no history" values are uploaded in BindSystemUniforms
	if (!history || !effectContext || !GetShaderPtr())
		return;

	const GLuint programId = GetShaderPtr()->GetProgramObj();
	const EffectHistoryRecord& record = history->GetPreviousRecord(frameIndex);

	const EHistoryState state = EffectHistoryValidity::Check(record.hasContent, record.keys, record.localTime,
		keys, effectContext->GetLocalTime(), effectContext->GetFrameDuration());
	const bool isValid = (state == EHistoryState::Valid);

	glActiveTexture(GL_TEXTURE0 + CommonEffect::HistorySamplerSlot);
	glBindTexture(GL_TEXTURE_2D, history->GetPreviousTexture(frameIndex));
	glActiveTexture(GL_TEXTURE0);

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_VALID); loc >= 0)
	{
		glProgramUniform1f(programId, loc, isValid ? 1.0f : 0.0f);
	}
	if (!isValid)
		return;

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_MODELVIEWPROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, record.modelViewProj);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_LOCAL_TIME); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(record.localTime));
	}
}

void PostEffectBufferShader::RenderFinalPass(int passIndex, PostEffectRenderContext& renderContext, PostEffectContextProxy* effectContext,
	EffectHistory* history, uint64_t frameIndex, const EffectHistoryKeys& keys)
{
	// NOTE: a site drawn again in the same frame reads the previous output from the other attachment,
	//  it must not write into it, the draw goes straight into the target then
	if (!history || history->IsWrittenInFrame(frameIndex) || !renderContext.targetFramebuffer)
	{
		RenderPass(passIndex, renderContext, effectContext);
		return;
	}

	FrameBuffer* historyBuffer = history->GetFramebuffer();
	const int writeAttachment = history->GetWriteAttachment();

	PostEffectRenderContext historyContext = renderContext;
	historyContext.targetFramebuffer = historyBuffer;
	historyContext.colorAttachment = writeAttachment;
	// NOTE: mipmaps are needed in the target only, they are made after the copy
	historyContext.generateMips = false;

	RenderPass(passIndex, historyContext, effectContext);

	// the history keeps its own precision, the target could be an RGBA8 buffer of the effects chain
	BlitFBOToFBOCustomAttachment(historyBuffer->GetFrameBuffer(), history->GetWidth(), history->GetHeight(), writeAttachment,
		renderContext.targetFramebuffer->GetFrameBuffer(), renderContext.width, renderContext.height, renderContext.colorAttachment);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	if (renderContext.generateMips)
	{
		glBindTexture(GL_TEXTURE_2D, renderContext.targetFramebuffer->GetColorObject(renderContext.colorAttachment));
		glGenerateMipmap(GL_TEXTURE_2D);
		glBindTexture(GL_TEXTURE_2D, 0);
	}

	EffectHistoryRecord record;
	record.keys = keys;
	if (effectContext)
	{
		record.localTime = effectContext->GetLocalTime();
		const float* modelViewProj = effectContext->GetModelViewProjMatrixF();
		std::copy(modelViewProj, modelViewProj + 16, record.modelViewProj);
	}
	history->CommitWrite(frameIndex, record);
}

bool PostEffectBufferShader::Bind()
{
	return (GetShaderPtr()) ? GetShaderPtr()->Bind() : false;
}
void PostEffectBufferShader::UnBind()
{
	if (GetShaderPtr())
	{
		GetShaderPtr()->UnBind();
	}
}

void PostEffectBufferShader::SetDownscaleMode(const bool value)
{
	isDownscale = value;
	version += 1;
}

int PostEffectBufferShader::GetNumberOfProperties() const
{
	return static_cast<int>(GetPropertySchemePtr()->GetNumberOfProperties());
}

const ShaderProperty& PostEffectBufferShader::GetProperty(int index) const
{
	return GetPropertySchemePtr()->GetProperties()[index];
}

const ShaderProperty* PostEffectBufferShader::FindProperty(const std::string_view name) const
{
	return GetPropertySchemePtr()->FindProperty(name);
}

const ShaderProperty* PostEffectBufferShader::FindPropertyByUniformName(const std::string_view name) const
{
	return GetPropertySchemePtr()->FindPropertyByUniform(name);
}

bool PostEffectBufferShader::InitializeUniforms(ShaderPropertyScheme* scheme, int variationIndex)
{
	GLSLShaderProgram* shader = GetVariationShaderPtr(variationIndex);
	if (!shader || !shader->IsValid())
		return false;

	const ShaderPropertyScheme::UniformInitialValues* initialValues = (variationIndex >= 0 && variationIndex < static_cast<int>(mVariationInitialValues.size()))
		? &mVariationInitialValues[variationIndex] : nullptr;

	scheme->ReflectUniforms(shader->GetProgramObj(), DoPopulatePropertiesFromUniforms(), initialValues);
	UploadDefaultValues(scheme, variationIndex);

	return true;
}

void PostEffectBufferShader::UploadDefaultValues(ShaderPropertyScheme* scheme, int variationIndex)
{
	GLSLShaderProgram* shader = GetVariationShaderPtr(variationIndex);

	// NOTE: values are uploaded with glUniform*, so the variation program is bound directly,
	//  Bind() binds the current variation and could bind extra resources of a derived effect
	if (!shader || !shader->Bind())
		return;

	const GLuint programId = shader->GetProgramObj();
	for (const auto& shaderProperty : scheme->GetProperties())
	{
		if (shaderProperty.IsGeneratedByUniform())
			continue;

		constexpr bool skipTextureProperties = false;
		PostEffectRenderContext::UploadUniformValue(programId, shaderProperty.GetDefaultValue(), skipTextureProperties);
	}

	shader->UnBind();
}

void PostEffectBufferShader::AutoUploadUniforms(const PostEffectRenderContext& renderContext, 
	const PostEffectContextProxy* effectContext, bool skipTextureProperties)
{
	if (!effectContext)
		return;

	const uint32_t nameHash = GetNameHash();
	const ShaderPropertyStorage::PropertyValueMap* readMap = effectContext->GetEffectPropertyValueMap(nameHash);
	const GLuint programId = GetShaderPtr()->GetProgramObj();
	renderContext.UploadUniforms(programId, readMap, skipTextureProperties);
}

void PostEffectBufferShader::BindSystemUniforms(const PostEffectRenderContext& renderContext, const PostEffectContextProxy* effectContext) const
{
	if (!GetShaderPtr() || !effectContext)
		return;

	// NOTE: useMasking, upperClip and lowerClip are common properties (see MakeCommonProperties),
	//  their values are uploaded with the other property values in AutoUploadUniforms

	const GLuint programId = GetShaderPtr()->GetProgramObj();

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::INPUT_COLOR_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, 0);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iCHANNEL0); loc >= 0)
	{
		glProgramUniform1i(programId, loc, 0);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::INPUT_DEPTH_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, CommonEffect::DepthSamplerSlot);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::LINEAR_DEPTH_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, CommonEffect::LinearDepthSamplerSlot);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::WORLD_NORMAL_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, CommonEffect::WorldNormalSamplerSlot);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::INPUT_MASK_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, CommonEffect::MaskSamplerSlot);
	}
	// resolution of the render target, it differs from the view size for downscaled effects and internal buffers
	const float width = static_cast<float>(std::max(1, renderContext.width));
	const float height = static_cast<float>(std::max(1, renderContext.height));

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::RESOLUTION); loc >= 0)
	{
		glProgramUniform2f(programId, loc, width, height);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iRESOLUTION); loc >= 0)
	{
		glProgramUniform2f(programId, loc, width, height);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::INV_RESOLUTION); loc >= 0)
	{
		glProgramUniform2f(programId, loc, 1.0f / width, 1.0f / height);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::TEXEL_SIZE); loc >= 0)
	{
		glProgramUniform2f(programId, loc, 1.0f / width, 1.0f / height);
	}

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iTIME); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(effectContext->GetSystemTime()));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iLOCAL_TIME); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(effectContext->GetLocalTime()));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iPASS_COUNT); loc >= 0)
	{
		glProgramUniform1i(programId, loc, GetNumberOfPasses());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iDATE); loc >= 0)
	{
		glProgramUniform4fv(programId, loc, 1, effectContext->GetIDate());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_POSITION); loc >= 0)
	{
		glProgramUniform3fv(programId, loc, 1, effectContext->GetCameraPositionF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::MODELVIEW); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetModelViewMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::PROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetProjectionMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::MODELVIEWPROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetModelViewProjMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::INV_MODELVIEWPROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetInvModelViewProjMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::PREV_FRAME_MODELVIEWPROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetPrevFrameModelViewProjMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iFRAME_DURATION); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(effectContext->GetFrameDuration()));
	}

	// history of the effect output
	// TODO: the history buffer is not implemented yet, a shader gets "no history" values:
	//  historyValid is 0, the history matrix and time are the current ones
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_SAMPLER_2D); loc >= 0)
	{
		glProgramUniform1i(programId, loc, CommonEffect::HistorySamplerSlot);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_VALID); loc >= 0)
	{
		glProgramUniform1f(programId, loc, 0.0f);
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_MODELVIEWPROJ); loc >= 0)
	{
		glProgramUniformMatrix4fv(programId, loc, 1, GL_FALSE, effectContext->GetModelViewProjMatrixF());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::HISTORY_LOCAL_TIME); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(effectContext->GetLocalTime()));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::ZNEAR); loc >= 0)
	{
		glProgramUniform1f(programId, loc, effectContext->GetCameraNearDistance());
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::ZFAR); loc >= 0)
	{
		glProgramUniform1f(programId, loc, effectContext->GetCameraFarDistance());
	}

	const CameraLens& lens = effectContext->GetCameraLens();

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_FOCUS_DISTANCE); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(lens.focusDistance));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_FOCUS_ANGLE); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(lens.focusAngle));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_FOCAL_LENGTH); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(lens.focalLength));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_FOV); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(lens.fieldOfView));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_FOCAL_LENGTH_PX); loc >= 0)
	{
		glProgramUniform1f(programId, loc, static_cast<float>(lens.focalLengthPx));
	}
	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::CAMERA_IS_ORTHO); loc >= 0)
	{
		glProgramUniform1f(programId, loc, effectContext->IsCameraOrthogonal() ? 1.0f : 0.0f);
	}
}

void PostEffectBufferShader::BindPassUniforms(int passIndex) const
{
	if (!GetShaderPtr())
		return;

	if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::iPASS); loc >= 0)
	{
		glProgramUniform1i(GetShaderPtr()->GetProgramObj(), loc, passIndex);
	}
}

void PostEffectBufferShader::TryUseGlobalMasking(const PostEffectContextProxy* effectContext) const
{
	if (!GetShaderPtr() || !effectContext)
		return;
	const GLuint programId = GetShaderPtr()->GetProgramObj();

	if (effectContext->GetPostProcessData()
		&& effectContext->GetPostProcessData()->EnableMaskingForAllEffects)
	{
		if (const GLint loc = GetSystemUniformLoc(ShaderSystemUniform::USE_MASKING); loc >= 0)
		{
			glProgramUniform1f(programId, loc, 1.0f);
		}
	}
}

// NOTE: sampler usage is queried during evaluation (see PostEffectChain::Evaluate), so the evaluation scheme is used

bool PostEffectBufferShader::IsDepthSamplerUsed() const
{
	return GetEvalPropertySchemePtr()->GetSystemUniformLoc(ShaderSystemUniform::INPUT_DEPTH_SAMPLER_2D) >= 0;
}
bool PostEffectBufferShader::IsLinearDepthSamplerUsed() const
{
	return GetEvalPropertySchemePtr()->GetSystemUniformLoc(ShaderSystemUniform::LINEAR_DEPTH_SAMPLER_2D) >= 0;
}

bool PostEffectBufferShader::IsMaskSamplerUsed() const
{
	return GetEvalPropertySchemePtr()->GetSystemUniformLoc(ShaderSystemUniform::INPUT_MASK_SAMPLER_2D) >= 0;
}
bool PostEffectBufferShader::IsHistorySamplerUsed() const
{
	return GetEvalPropertySchemePtr()->GetSystemUniformLoc(ShaderSystemUniform::HISTORY_SAMPLER_2D) >= 0;
}
bool PostEffectBufferShader::IsWorldNormalSamplerUsed() const
{
	return GetEvalPropertySchemePtr()->GetSystemUniformLoc(ShaderSystemUniform::WORLD_NORMAL_SAMPLER_2D) >= 0;
}
