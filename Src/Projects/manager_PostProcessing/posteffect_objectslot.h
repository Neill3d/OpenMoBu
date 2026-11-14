#pragma once

/**	\file	posteffect_objectslot.h

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

//--- SDK include
#include <fbsdk/fbsdk.h>
#include "shaderproperty_naming.h"

#include <utility>
#include <vector>

// forward
class PostEffectContextProxy;
struct ShaderPropertyScheme;
struct ShaderPropertyValue;

/**
* values of a scene model connected to an object slot property (uniform vec3 <name>_object)
* NOTE: defaults describe an empty slot, color and intensity are neutral for a multiplication
*/
struct ObjectSlotData
{
	bool connected{ false };
	float position[3]{ 0.0f, 0.0f, 0.0f };	//!< world position
	float color[3]{ 1.0f, 1.0f, 1.0f };		//!< light diffuse color, white for a non-light
	float intensity{ 1.0f };				//!< light intensity / 100, 1.0 for a non-light
	float screen[3]{ 0.0f, 0.0f, 0.0f };	//!< (u, v) in [0; 1] and a view depth (negative behind the camera), 0 without a camera
};

/**
* models connected to a slot, a single slot has one (or no) object, a list slot has an object per pass
*/
struct ObjectSlotList
{
	bool isList{ false };
	std::vector<ObjectSlotData> objects; //!< connected models only (an empty slot has no objects)

	//! an object of the pass, values of an empty slot when the pass has no object
	ObjectSlotData GetObject(int index) const
	{
		return (index >= 0 && index < static_cast<int>(objects.size())) ? objects[index] : ObjectSlotData();
	}
};

/// read the first model connected to an object slot property, values are evaluated for the current frame
void ReadObjectSlot(ObjectSlotData& out, FBProperty* slotProperty, const PostEffectContextProxy* effectContext);

/// read models connected to an object slot property, all of them for a list slot, the first one otherwise
void ReadObjectSlotList(ObjectSlotList& out, FBProperty* slotProperty, bool isList, const PostEffectContextProxy* effectContext);

/// write a slot value (Position) or a value of a companion uniform into a shader property value
void WriteObjectSlotValue(ShaderPropertyValue& value, const ObjectSlotData& data, ObjectSlotField field);

/**
* write a slot value or a companion value of a list slot, values of all objects are stored one after another
*  and the last one is a value of an empty slot (for passes without an object), see GetObjectSlotPassValue
*  a single slot writes one value as WriteObjectSlotValue does
*/
void WriteObjectSlotListValue(ShaderPropertyValue& value, const ObjectSlotList& list, ObjectSlotField field);

/// number of floats of one value of the field (3 for a position, 1 for an intensity, etc.)
int GetObjectSlotFieldSize(ObjectSlotField field);

/**
* a value of a list slot companion for the given pass, written by WriteObjectSlotListValue
* @return false when the value is not a list value (a single slot)
*/
bool GetObjectSlotPassValue(const ShaderPropertyValue& value, int componentCount, int passIndex, float* out);

/**
* object slots read once per effect while collecting values, a slot and its companions share the data
*/
class ObjectSlotCache
{
public:
	/// @param lookupComponent when set, the slot property is found by name in it instead of using the associated FBProperty
	///  (the scheme association is not current, see ShaderPropertyScheme::IsAssociationCurrent)
	ObjectSlotList Get(const ShaderPropertyScheme* scheme, uint32_t slotNameHash, const PostEffectContextProxy* effectContext,
		FBComponent* lookupComponent = nullptr);

	/// the largest number of objects in list slots that have been read, -1 when there is no list slot
	int GetListObjectCount() const { return mListObjectCount; }

private:
	std::vector<std::pair<uint32_t, ObjectSlotList>> mEntries;
	int mListObjectCount{ -1 };
};
