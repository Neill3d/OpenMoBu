
/**	\file	posteffect_objectslot.cpp

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include "posteffect_objectslot.h"
#include "posteffect_context.h"
#include "shaderproperty_scheme.h"
#include "shaderproperty_value.h"

#include <algorithm>
#include <cmath>

namespace
{
	// values of one model, evaluated for the current frame
	void ReadObjectSlotModel(ObjectSlotData& out, FBModel* model, const PostEffectContextProxy* effectContext);
};

void ReadObjectSlot(ObjectSlotData& out, FBProperty* slotProperty, const PostEffectContextProxy* effectContext)
{
	ObjectSlotList list;
	ReadObjectSlotList(list, slotProperty, false, effectContext);
	out = list.GetObject(0);
}

void ReadObjectSlotList(ObjectSlotList& out, FBProperty* slotProperty, bool isList, const PostEffectContextProxy* effectContext)
{
	out.isList = isList;
	out.objects.clear();

	if (!slotProperty || !effectContext || !FBIS(slotProperty, FBPropertyListObject))
		return;

	FBPropertyListObject* listProperty = FBCast<FBPropertyListObject>(slotProperty);
	const int count = (listProperty) ? listProperty->GetCount() : 0;

	for (int i = 0; i < count; ++i)
	{
		FBComponent* component = listProperty->GetAt(i);
		// NOTE: FBCast doesn't validate the type, the slot has no class filter and any object could be connected,
		//  a non-model connection is skipped (it doesn't make a pass)
		if (!FBIS(component, FBModel))
			continue;

		ObjectSlotData data;
		ReadObjectSlotModel(data, static_cast<FBModel*>(component), effectContext);
		out.objects.push_back(data);

		// a single slot uses the first model only
		if (!isList)
			break;
	}
}

namespace
{
void ReadObjectSlotModel(ObjectSlotData& out, FBModel* model, const PostEffectContextProxy* effectContext)
{
	out = ObjectSlotData();

	FBEvaluateInfo* evaluateInfo = effectContext->GetEvaluateInfo();

	out.connected = true;

	FBVector3d position;
	model->GetVector(position, kModelTranslation, true, evaluateInfo);
	for (int i = 0; i < 3; ++i)
	{
		out.position[i] = static_cast<float>(position[i]);
	}

	if (FBIS(model, FBLight))
	{
		FBLight* light = static_cast<FBLight*>(model);
		double color[3]{ 1.0, 1.0, 1.0 };
		light->DiffuseColor.GetData(color, sizeof(double) * 3, evaluateInfo);

		double intensity{ 100.0 };
		light->Intensity.GetData(&intensity, sizeof(double), evaluateInfo);

		for (int i = 0; i < 3; ++i)
		{
			out.color[i] = static_cast<float>(color[i]);
		}
		// MotionBuilder default light intensity 100 is 1.0
		out.intensity = static_cast<float>(0.01 * intensity);
	}

	// screen position, there is no screen without a scene camera (texture user effect)
	if (effectContext->GetCamera())
	{
		// NOTE: opengl column-major matrices of the current camera
		const double* mvp = effectContext->GetModelViewProjMatrix();
		const double* mv = effectContext->GetModelViewMatrix();
		const double x = position[0], y = position[1], z = position[2];

		const double clipX = mvp[0] * x + mvp[4] * y + mvp[8] * z + mvp[12];
		const double clipY = mvp[1] * x + mvp[5] * y + mvp[9] * z + mvp[13];
		const double clipW = mvp[3] * x + mvp[7] * y + mvp[11] * z + mvp[15];

		if (std::abs(clipW) > 1e-8)
		{
			out.screen[0] = static_cast<float>(0.5 * (clipX / clipW + 1.0));
			out.screen[1] = static_cast<float>(0.5 * (clipY / clipW + 1.0));
		}

		// the camera looks along -Z in view space, a positive depth is in front of the camera
		const double viewZ = mv[2] * x + mv[6] * y + mv[10] * z + mv[14];
		out.screen[2] = static_cast<float>(-viewZ);
	}
}
};

void WriteObjectSlotValue(ShaderPropertyValue& value, const ObjectSlotData& data, ObjectSlotField field)
{
	switch (field)
	{
	case ObjectSlotField::Position:
		value.SetValue(data.position[0], data.position[1], data.position[2]);
		break;
	case ObjectSlotField::Color:
		value.SetValue(data.color[0], data.color[1], data.color[2]);
		break;
	case ObjectSlotField::Intensity:
		value.SetValue(data.intensity);
		break;
	case ObjectSlotField::Screen:
		value.SetValue(data.screen[0], data.screen[1], data.screen[2]);
		break;
	case ObjectSlotField::Connected:
		value.SetValue(data.connected ? 1.0f : 0.0f);
		break;
	default:
		break;
	}
}

int GetObjectSlotFieldSize(ObjectSlotField field)
{
	switch (field)
	{
	case ObjectSlotField::Position:
	case ObjectSlotField::Color:
	case ObjectSlotField::Screen:
		return 3;
	case ObjectSlotField::Intensity:
	case ObjectSlotField::Connected:
		return 1;
	default:
		return 0;
	}
}

void WriteObjectSlotListValue(ShaderPropertyValue& value, const ObjectSlotList& list, ObjectSlotField field)
{
	// NOTE: the first object is the value of the first pass, the stored value starts with it,
	//  so a single pass (and a regular upload) gets the first object without any special handling
	if (!list.isList)
	{
		WriteObjectSlotValue(value, list.GetObject(0), field);
		return;
	}

	const int fieldSize = GetObjectSlotFieldSize(field);
	if (fieldSize <= 0)
		return;

	std::vector<float> values;
	values.reserve(static_cast<size_t>(fieldSize) * (list.objects.size() + 1));

	ShaderPropertyValue temp(value);
	for (size_t i = 0; i <= list.objects.size(); ++i)
	{
		// the last one is an empty slot, for passes without an object
		const ObjectSlotData data = (i < list.objects.size()) ? list.objects[i] : ObjectSlotData();
		WriteObjectSlotValue(temp, data, field);
		const float* data_ptr = temp.GetFloatData();
		values.insert(values.end(), data_ptr, data_ptr + fieldSize);
	}

	value.SetValues(std::move(values));
}

bool GetObjectSlotPassValue(const ShaderPropertyValue& value, int componentCount, int passIndex, float* out)
{
	const int floatCount = static_cast<int>(value.GetNumberOfFloats());
	// a list value has at least two values, an object and an empty slot
	if (componentCount <= 0 || floatCount < 2 * componentCount || (floatCount % componentCount) != 0)
		return false;

	const int valueCount = floatCount / componentCount;
	// passes beyond the list get the empty slot (the last value)
	const int index = (passIndex >= 0 && passIndex < valueCount - 1) ? passIndex : valueCount - 1;

	const float* data = value.GetFloatData();
	for (int i = 0; i < componentCount; ++i)
	{
		out[i] = data[index * componentCount + i];
	}
	return true;
}

ObjectSlotList ObjectSlotCache::Get(const ShaderPropertyScheme* scheme, uint32_t slotNameHash, const PostEffectContextProxy* effectContext,
	FBComponent* lookupComponent)
{
	for (const auto& entry : mEntries)
	{
		if (entry.first == slotNameHash)
			return entry.second;
	}

	// NOTE: a slot without an associated FBProperty (or without a connection) gives values of an empty slot
	const ShaderProperty* slot = (scheme) ? scheme->FindPropertyByHash(slotNameHash) : nullptr;
	FBProperty* slotProperty = nullptr;
	bool isList = false;
	if (slot && slot->HasFlag(PropertyFlag::IsObjectSlot))
	{
		slotProperty = (lookupComponent) ? ShaderPropertyScheme::FindFBProperty(lookupComponent, *slot) : slot->GetFBProperty();
		isList = slot->HasFlag(PropertyFlag::IsObjectList);
	}

	ObjectSlotList list;
	ReadObjectSlotList(list, slotProperty, isList, effectContext);

	if (isList)
	{
		mListObjectCount = std::max(mListObjectCount, static_cast<int>(list.objects.size()));
	}

	mEntries.emplace_back(slotNameHash, list);
	return list;
}
