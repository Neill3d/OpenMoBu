/**    \file   shadervariations_tests.cpp

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

Tests for posteffect_shadervariations.h — discovery and order of user effect
shader variations (<shader>_<name> files next to the shader file).
*/

#include <gtest/gtest.h>

#include "posteffect_shadervariations.h"

#include <fstream>
#include <random>

namespace fs = std::filesystem;

namespace
{
    // a unique temporary folder, removed in the destructor
    struct TempFolder
    {
        TempFolder()
        {
            std::random_device rd;
            path = fs::temp_directory_path() / ("openmobu_variations_" + std::to_string(rd()));
            fs::create_directories(path);
        }
        ~TempFolder()
        {
            std::error_code error;
            fs::remove_all(path, error);
        }
        void Touch(const char* fileName) const
        {
            std::ofstream file(path / fileName);
            file << "// test";
        }
        fs::path path;
    };
}

TEST(ShaderVariationsTest, SplitAndJoinNames)
{
    EXPECT_TRUE(ShaderVariations::SplitNames("").empty());
    EXPECT_TRUE(ShaderVariations::SplitNames(" ; ;").empty());

    const std::vector<std::string> names = ShaderVariations::SplitNames(" soft;hard ; ;Soft;wide");
    ASSERT_EQ(names.size(), 3u);
    EXPECT_EQ(names[0], "soft");
    EXPECT_EQ(names[1], "hard");
    EXPECT_EQ(names[2], "wide"); // "Soft" is a duplicate of "soft"

    EXPECT_EQ(ShaderVariations::JoinNames(names), "soft;hard;wide");
    EXPECT_EQ(ShaderVariations::SplitNames(ShaderVariations::JoinNames(names)), names);
}

TEST(ShaderVariationsTest, VariationNameOfFile)
{
    const fs::path base("C:/shaders/blur.glslf");

    EXPECT_EQ(ShaderVariations::GetVariationName(base, "C:/shaders/blur_soft.glslf"), "soft");
    EXPECT_EQ(ShaderVariations::GetVariationName(base, "C:/shaders/BLUR_Soft.GLSLF"), "Soft"); // case insensitive match, name case kept
    EXPECT_EQ(ShaderVariations::GetVariationName(base, "C:/shaders/blur_soft_wide.glslf"), "soft_wide");

    EXPECT_TRUE(ShaderVariations::GetVariationName(base, "C:/shaders/blur.glslf").empty()); // the base itself
    EXPECT_TRUE(ShaderVariations::GetVariationName(base, "C:/shaders/blur_.glslf").empty()); // no name
    EXPECT_TRUE(ShaderVariations::GetVariationName(base, "C:/shaders/blur_soft.fsh").empty()); // another extension
    EXPECT_TRUE(ShaderVariations::GetVariationName(base, "C:/shaders/blurry.glslf").empty()); // no separator
    EXPECT_TRUE(ShaderVariations::GetVariationName(base, "C:/shaders/blur_a;b.glslf").empty()); // a separator in the name

    EXPECT_EQ(ShaderVariations::MakeVariationPath(base, "soft"), fs::path("C:/shaders/blur_soft.glslf"));
}

TEST(ShaderVariationsTest, FindVariationFiles)
{
    TempFolder folder;
    folder.Touch("tone.glslf");
    folder.Touch("tone_sepia.glslf");
    folder.Touch("tone_Posterize.glslf");
    folder.Touch("tone_old.fsh");
    folder.Touch("toned.glslf");
    folder.Touch("other_sepia.glslf");
    fs::create_directories(folder.path / "tone_folder.glslf"); // a folder is not a variation

    const std::vector<std::string> names = ShaderVariations::FindVariationNames(folder.path / "tone.glslf");
    ASSERT_EQ(names.size(), 2u);
    EXPECT_EQ(names[0], "Posterize"); // sorted case insensitive
    EXPECT_EQ(names[1], "sepia");

    EXPECT_TRUE(ShaderVariations::FindVariationNames(folder.path / "missing" / "tone.glslf").empty());
}

// the saved order keeps variation indices stable, so an animated or saved Variation value
//  points to the same shader after a file is added or goes missing
TEST(ShaderVariationsTest, MergeKeepsSavedOrder)
{
    const std::vector<std::string> saved{ "hard", "soft", "missing" };
    const std::vector<std::string> found{ "added", "Soft", "hard" };

    const std::vector<std::string> merged = ShaderVariations::MergeNames(saved, found);
    ASSERT_EQ(merged.size(), 4u);
    EXPECT_EQ(merged[0], "hard");
    EXPECT_EQ(merged[1], "soft");
    EXPECT_EQ(merged[2], "missing"); // a missing file keeps its slot
    EXPECT_EQ(merged[3], "added"); // a new file goes to the end

    // nothing saved yet, the found (sorted) order is used
    EXPECT_EQ(ShaderVariations::MergeNames({}, found), found);
}
