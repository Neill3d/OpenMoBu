
/**    \file   posteffectbase_shaderproperty_tests.cpp

Sergei <Neill3d> Solokhin 2025-2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

Tests for the shader_property_core static library:
    shaderproperty_value.h/.cpp  — ShaderPropertyValue
    shaderproperty_storage.h     — ShaderPropertyStorage

The test executable links against shader_property_core only — no fbsdk,
no MoBu plugin DLL.  Classes that depend on fbsdk (ShaderProperty,
ShaderPropertyScheme, ShaderPropertyWriter) are compiled into the plugin
DLL and are tested separately through integration tests.
*/

#include <gtest/gtest.h>

#include "shaderproperty_value.h"
#include "shaderproperty_storage.h"

// ---------------------------------------------------------------------------
// Test 1 — ShaderPropertyValue: type initialisation and SetValue round-trips
// ---------------------------------------------------------------------------
// GetFloatData() exposes the underlying std::variant as a raw float pointer.
// Verify that SetType initialises each variant alternative correctly and that
// every SetValue() overload stores and retrieves the right data.
TEST(ShaderPropertyValueTest, TypeAndValueRoundTrip)
{
    // --- FLOAT ---
    ShaderPropertyValue floatVal(EPropertyType::FLOAT);
    EXPECT_EQ(floatVal.GetType(), EPropertyType::FLOAT);
    ASSERT_NE(floatVal.GetFloatData(), nullptr);
    EXPECT_FLOAT_EQ(floatVal.GetFloatData()[0], 0.0f);     // zero-initialised

    floatVal.SetValue(3.14f);
    EXPECT_FLOAT_EQ(floatVal.GetFloatData()[0], 3.14f);

    // double overload must truncate to float without UB
    floatVal.SetValue(2.718);
    EXPECT_FLOAT_EQ(floatVal.GetFloatData()[0], 2.718f);

    // bool overload: true -> 1.0f, false -> 0.0f
    floatVal.SetValue(true);
    EXPECT_FLOAT_EQ(floatVal.GetFloatData()[0], 1.0f);
    floatVal.SetValue(false);
    EXPECT_FLOAT_EQ(floatVal.GetFloatData()[0], 0.0f);

    // --- VEC2 ---
    ShaderPropertyValue vec2Val(EPropertyType::VEC2);
    EXPECT_EQ(vec2Val.GetType(), EPropertyType::VEC2);
    vec2Val.SetValue(0.25f, 0.75f);
    const float* d2 = vec2Val.GetFloatData();
    ASSERT_NE(d2, nullptr);
    EXPECT_FLOAT_EQ(d2[0], 0.25f);
    EXPECT_FLOAT_EQ(d2[1], 0.75f);

    // --- VEC4 ---
    // SetType initialises w to 1.0 (see ShaderPropertyValue::SetType case VEC4)
    ShaderPropertyValue vec4Val(EPropertyType::VEC4);
    EXPECT_EQ(vec4Val.GetType(), EPropertyType::VEC4);
    const float* init4 = vec4Val.GetFloatData();
    ASSERT_NE(init4, nullptr);
    EXPECT_FLOAT_EQ(init4[3], 1.0f);   // documented VEC4 default for w

    vec4Val.SetValue(0.1f, 0.2f, 0.3f, 0.4f);
    const float* d4 = vec4Val.GetFloatData();
    EXPECT_FLOAT_EQ(d4[0], 0.1f);
    EXPECT_FLOAT_EQ(d4[1], 0.2f);
    EXPECT_FLOAT_EQ(d4[2], 0.3f);
    EXPECT_FLOAT_EQ(d4[3], 0.4f);

    // --- Metadata fields are independent of the stored data ---
    ShaderPropertyValue meta(EPropertyType::FLOAT);
    meta.SetValue(0.5f);
    meta.SetScale(2.0f);
    meta.SetInvertValue(true);
    EXPECT_FLOAT_EQ(meta.GetScale(), 2.0f);
    EXPECT_TRUE(meta.IsInvertValue());
    EXPECT_FLOAT_EQ(meta.GetFloatData()[0], 0.5f);  // value unaffected by scale/invert
}

// ---------------------------------------------------------------------------
// Test 2 — ShaderPropertyStorage: per-effect isolation across two shaders
// ---------------------------------------------------------------------------
// The EffectMap layer (unordered_map<uint32_t, PropertyValueMap>) must keep
// each effect's properties independent.  Writing to effect A must not bleed
// into effect B, and CommitWrite must expose both simultaneously on the read
// side while clearing the new write buffer for the next frame.
TEST(ShaderPropertyStorageTest, MultiEffectIsolation)
{
    ShaderPropertyStorage storage;

    constexpr uint32_t kEffectA  = 0xAAAA0001u;
    constexpr uint32_t kEffectB  = 0xBBBB0002u;
    constexpr uint32_t kPropA    = 0x00000AAu;
    constexpr uint32_t kPropB1   = 0x00000BB1u;
    constexpr uint32_t kPropB2   = 0x00000BB2u;

    // --- Populate two independent effect write-maps ---
    {
        ShaderPropertyValue a(EPropertyType::FLOAT);
        a.SetNameHash(kPropA);
        a.SetValue(1.0f);
        storage.GetWritePropertyMap(kEffectA).emplace_back(a);
    }
    {
        ShaderPropertyStorage::PropertyValueMap& bMap =
            storage.GetWritePropertyMap(kEffectB);

        ShaderPropertyValue b1(EPropertyType::VEC2);
        b1.SetNameHash(kPropB1);
        b1.SetValue(0.5f, 0.6f);
        bMap.emplace_back(b1);

        ShaderPropertyValue b2(EPropertyType::FLOAT);
        b2.SetNameHash(kPropB2);
        b2.SetValue(7.0f);
        bMap.emplace_back(b2);
    }

    // Before commit both read maps are empty
    EXPECT_EQ(storage.GetReadPropertyMap(kEffectA), nullptr);
    EXPECT_EQ(storage.GetReadPropertyMap(kEffectB), nullptr);

    storage.CommitWrite(1u);

    // --- Effect A: exactly one property ---
    const auto* readA = storage.GetReadPropertyMap(kEffectA);
    ASSERT_NE(readA, nullptr);
    ASSERT_EQ(readA->size(), 1u);
    EXPECT_EQ((*readA)[0].GetNameHash(), kPropA);
    EXPECT_FLOAT_EQ((*readA)[0].GetFloatData()[0], 1.0f);

    // Effect A must not contain effect B's properties
    EXPECT_FALSE(ShaderPropertyStorage::CheckPropertyExists(*readA, kPropB1));
    EXPECT_FALSE(ShaderPropertyStorage::CheckPropertyExists(*readA, kPropB2));

    // --- Effect B: exactly two properties, in write order ---
    const auto* readB = storage.GetReadPropertyMap(kEffectB);
    ASSERT_NE(readB, nullptr);
    ASSERT_EQ(readB->size(), 2u);
    EXPECT_EQ((*readB)[0].GetNameHash(), kPropB1);
    EXPECT_EQ((*readB)[1].GetNameHash(), kPropB2);
    EXPECT_FLOAT_EQ((*readB)[0].GetFloatData()[0], 0.5f);
    EXPECT_FLOAT_EQ((*readB)[1].GetFloatData()[0], 7.0f);

    // Effect B must not contain effect A's property
    EXPECT_FALSE(ShaderPropertyStorage::CheckPropertyExists(*readB, kPropA));

    // --- CommitWrite cleared the new write buffer for both effects ---
    EXPECT_EQ(storage.GetWritePropertyMap(kEffectA).size(), 0u);
    EXPECT_EQ(storage.GetWritePropertyMap(kEffectB).size(), 0u);
}

// ---------------------------------------------------------------------------
// Test 3 — ShaderPropertyStorage: double-buffer write / commit / read cycle
// ---------------------------------------------------------------------------
// Core lock-free guarantee: a value written to the write buffer is invisible
// on the read side until CommitWrite() atomically flips the index, and the
// former read buffer is cleared so the next eval frame starts empty.
// Also covers CheckPropertyExists() — the linear scan used by the disabled
// VERIFY in CollectUIValues.
TEST(ShaderPropertyStorageTest, DoubleBufferWriteCommitRead)
{
    ShaderPropertyStorage storage;

    constexpr uint32_t kEffectHash  = 0xABCD1234u;
    constexpr uint32_t kPropHash    = 0x11223344u;
    constexpr uint32_t kMissingHash = 0xDEADBEEFu;

    // --- Populate the write buffer ---
    ShaderPropertyStorage::PropertyValueMap& writeMap =
        storage.GetWritePropertyMap(kEffectHash);

    ShaderPropertyValue val(EPropertyType::FLOAT);
    val.SetNameHash(kPropHash);
    val.SetValue(1.5f);
    writeMap.emplace_back(val);
    EXPECT_EQ(writeMap.size(), 1u);

    // --- Before commit: read buffer is still empty ---
    EXPECT_EQ(storage.GetReadPropertyMap(kEffectHash), nullptr);

    // --- After CommitWrite: written data is visible on the read side ---
    storage.CommitWrite(1u);

    const ShaderPropertyStorage::PropertyValueMap* readMap =
        storage.GetReadPropertyMap(kEffectHash);
    ASSERT_NE(readMap, nullptr);
    ASSERT_EQ(readMap->size(), 1u);
    EXPECT_EQ((*readMap)[0].GetNameHash(), kPropHash);
    ASSERT_NE((*readMap)[0].GetFloatData(), nullptr);
    EXPECT_FLOAT_EQ((*readMap)[0].GetFloatData()[0], 1.5f);

    // --- CommitWrite cleared the former read buffer ---
    // GetWritePropertyMap now targets the ex-read buffer (cleared by CommitWrite).
    // operator[] on an empty EffectMap creates a fresh empty PropertyValueMap.
    const ShaderPropertyStorage::PropertyValueMap& freshWrite =
        storage.GetWritePropertyMap(kEffectHash);
    EXPECT_EQ(freshWrite.size(), 0u);

    // --- CheckPropertyExists: O(N) scan by nameHash ---
    EXPECT_TRUE(ShaderPropertyStorage::CheckPropertyExists(*readMap, kPropHash));
    EXPECT_FALSE(ShaderPropertyStorage::CheckPropertyExists(*readMap, kMissingHash));

    // Empty map always returns false
    ShaderPropertyStorage::PropertyValueMap emptyMap;
    EXPECT_FALSE(ShaderPropertyStorage::CheckPropertyExists(emptyMap, kPropHash));
}

// ---------------------------------------------------------------------------
// Test — ShaderPropertyStorage: the shader variation travels with the values
// ---------------------------------------------------------------------------
// The evaluation thread writes which variation the values are collected for,
// the render thread reads it back to pick the matching program. The marker
// value has no location, so it must never be uploaded as a uniform.
TEST(ShaderPropertyStorageTest, VariationRoundTrip)
{
    // no map or no marker means the first variation
    EXPECT_EQ(ShaderPropertyStorage::ReadVariation(nullptr), 0);

    ShaderPropertyStorage::PropertyValueMap values;
    EXPECT_EQ(ShaderPropertyStorage::ReadVariation(&values), 0);

    ShaderPropertyValue uniformValue(EPropertyType::FLOAT);
    uniformValue.SetNameHash(42u);
    uniformValue.SetLocation(3);
    values.push_back(uniformValue);

    ShaderPropertyStorage::WriteVariation(values, 2);
    EXPECT_EQ(ShaderPropertyStorage::ReadVariation(&values), 2);

    const auto marker = std::find_if(values.cbegin(), values.cend(), [](const ShaderPropertyValue& v)
        {
            return v.GetNameHash() == ShaderPropertyStorage::VARIATION_KEY;
        });
    ASSERT_NE(marker, values.cend());
    EXPECT_LT(marker->GetLocation(), 0);
    EXPECT_FALSE(marker->IsRequired());

    // the marker travels through the double buffer like any other value
    ShaderPropertyStorage storage;
    constexpr uint32_t effectHash = 0x1234u;
    storage.GetWritePropertyMap(effectHash) = values;
    storage.CommitWrite(1);
    EXPECT_EQ(ShaderPropertyStorage::ReadVariation(storage.GetReadPropertyMap(effectHash)), 2);
}

// ---------------------------------------------------------------------------
// Test — ShaderPropertyStorage: the number of passes of a list object slot
// ---------------------------------------------------------------------------
TEST(ShaderPropertyStorageTest, PassCountRoundTrip)
{
    EXPECT_EQ(ShaderPropertyStorage::ReadPassCount(nullptr), -1);

    ShaderPropertyStorage::PropertyValueMap values;
    EXPECT_EQ(ShaderPropertyStorage::ReadPassCount(&values), -1);

    ShaderPropertyStorage::WriteVariation(values, 1);
    ShaderPropertyStorage::WritePassCount(values, 3);
    EXPECT_EQ(ShaderPropertyStorage::ReadPassCount(&values), 3);
    EXPECT_EQ(ShaderPropertyStorage::ReadVariation(&values), 1);

    for (const ShaderPropertyValue& value : values)
    {
        EXPECT_LT(value.GetLocation(), 0); // markers are never uploaded
    }
}

// a list slot value keeps one value per object, GetNumberOfFloats tells the size
TEST(ShaderPropertyValueTest, MultipleValues)
{
    ShaderPropertyValue value(EPropertyType::VEC3);
    value.SetValue(1.0f, 2.0f, 3.0f);
    EXPECT_EQ(value.GetNumberOfFloats(), 3u);

    value.SetValues({ 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f });
    EXPECT_EQ(value.GetNumberOfFloats(), 6u);
    // the first value is the first object
    EXPECT_FLOAT_EQ(value.GetFloatData()[0], 1.0f);
    EXPECT_FLOAT_EQ(value.GetFloatData()[3], 4.0f);
}

// ---------------------------------------------------------------------------
// ShaderPropertyValue: a source effect object with a lifetime token
// ---------------------------------------------------------------------------
// The values are collected in the evaluation and read in the render, a user effect
// object could be deleted in between. The value must not give out a destroyed object.
TEST(ShaderPropertyValueTest, ShaderUserObjectLifetime)
{
    int object = 0; // stands for an effect user object

    // no token, the value keeps the object as it is
    ShaderPropertyValue plainValue(EPropertyType::SHADER_USER_OBJECT);
    plainValue.SetShaderUserObject(&object);
    EXPECT_EQ(plainValue.GetShaderUserObject<int>(), &object);

    // a token of an alive object
    auto lifetime = std::make_shared<char>('\0');
    ShaderPropertyValue value(EPropertyType::SHADER_USER_OBJECT);
    value.SetShaderUserObject(&object, std::weak_ptr<const void>(lifetime));
    EXPECT_EQ(value.GetShaderUserObject<int>(), &object);

    // a copy (a value map is copied between the evaluation and the render) shares the token
    const ShaderPropertyValue valueCopy(value);
    EXPECT_EQ(valueCopy.GetShaderUserObject<int>(), &object);

    // the object is destroyed
    lifetime.reset();
    EXPECT_EQ(value.GetShaderUserObject<int>(), nullptr);
    EXPECT_EQ(valueCopy.GetShaderUserObject<int>(), nullptr);

    // an empty token, an object without its effect shader is treated as a destroyed one
    ShaderPropertyValue emptyTokenValue(EPropertyType::SHADER_USER_OBJECT);
    emptyTokenValue.SetShaderUserObject(&object, std::weak_ptr<const void>{});
    EXPECT_EQ(emptyTokenValue.GetShaderUserObject<int>(), nullptr);

    // setting an object without a token drops the previous token
    value.SetShaderUserObject(&object);
    EXPECT_EQ(value.GetShaderUserObject<int>(), &object);
}
