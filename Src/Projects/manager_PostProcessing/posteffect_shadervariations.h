#pragma once

/**	\file	posteffect_shadervariations.h

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

/**
* Variations of a user effect shader are fragment shader files next to the base shader,
*  named <stem>_<name><extension>. For example, blur.glslf has variations blur_soft.glslf and blur_hard.glslf.
*  The base shader is always the variation 0, other variations follow the order of the variation names.
*
* NOTE: the order is saved in the scene (a list of names), so an added or a missing file doesn't renumber
*  other variations. A missing file keeps its index and the variation is reported as failed.
*/
namespace ShaderVariations
{
	inline constexpr char NAMES_SEPARATOR{ ';' };

	inline std::string ToLower(std::string_view text)
	{
		std::string result(text);
		std::transform(result.begin(), result.end(), result.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return result;
	}

	inline bool IsSameName(std::string_view a, std::string_view b)
	{
		return ToLower(a) == ToLower(b);
	}

	inline bool ContainsName(const std::vector<std::string>& names, std::string_view name)
	{
		return std::any_of(names.cbegin(), names.cend(), [name](const std::string& item) { return IsSameName(item, name); });
	}

	//! a list of names from a text "soft; hard", empty names and duplicates are skipped
	inline std::vector<std::string> SplitNames(std::string_view text)
	{
		std::vector<std::string> names;
		size_t start = 0;
		while (start <= text.size())
		{
			size_t end = text.find(NAMES_SEPARATOR, start);
			if (end == std::string_view::npos)
				end = text.size();

			std::string_view item = text.substr(start, end - start);
			while (!item.empty() && std::isspace(static_cast<unsigned char>(item.front())))
				item.remove_prefix(1);
			while (!item.empty() && std::isspace(static_cast<unsigned char>(item.back())))
				item.remove_suffix(1);

			if (!item.empty() && !ContainsName(names, item))
			{
				names.emplace_back(item);
			}
			start = end + 1;
		}
		return names;
	}

	inline std::string JoinNames(const std::vector<std::string>& names)
	{
		std::string result;
		for (const std::string& name : names)
		{
			if (!result.empty())
				result += NAMES_SEPARATOR;
			result += name;
		}
		return result;
	}

	//! a variation name of the file, empty when the file is not a variation of the base shader
	inline std::string GetVariationName(const std::filesystem::path& basePath, const std::filesystem::path& filePath)
	{
		const std::string baseStem = ToLower(basePath.stem().string());
		const std::string baseExtension = ToLower(basePath.extension().string());

		const std::string fileStem = filePath.stem().string();
		if (ToLower(filePath.extension().string()) != baseExtension)
			return {};

		const std::string prefix = baseStem + "_";
		if (fileStem.size() <= prefix.size() || ToLower(fileStem.substr(0, prefix.size())) != prefix)
			return {};

		std::string name = fileStem.substr(prefix.size());
		// a separator can't be a part of a name, the names are saved as one text
		if (name.find(NAMES_SEPARATOR) != std::string::npos)
			return {};
		return name;
	}

	//! a file path of the variation with the given name
	inline std::filesystem::path MakeVariationPath(const std::filesystem::path& basePath, std::string_view name)
	{
		std::filesystem::path fileName = basePath.stem();
		fileName += "_";
		fileName += std::filesystem::path(std::string(name));
		fileName += basePath.extension();
		return basePath.parent_path() / fileName;
	}

	//! names of variation files in the folder of the base shader, sorted by name
	inline std::vector<std::string> FindVariationNames(const std::filesystem::path& basePath)
	{
		std::vector<std::string> names;

		std::error_code error;
		const std::filesystem::path folder = basePath.parent_path();
		if (folder.empty() || !std::filesystem::is_directory(folder, error))
			return names;

		for (std::filesystem::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
		{
			std::error_code fileError;
			if (!it->is_regular_file(fileError))
				continue;

			std::string name = GetVariationName(basePath, it->path());
			if (!name.empty() && !ContainsName(names, name))
			{
				names.push_back(std::move(name));
			}
		}

		std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return ToLower(a) < ToLower(b); });
		return names;
	}

	/**
	* keep the saved order, so variation indices stay the same
	*  saved names come first (also the missing ones), found names that are not saved yet are added at the end
	*/
	inline std::vector<std::string> MergeNames(const std::vector<std::string>& savedNames, const std::vector<std::string>& foundNames)
	{
		std::vector<std::string> result;
		result.reserve(savedNames.size() + foundNames.size());

		for (const std::string& name : savedNames)
		{
			if (!name.empty() && !ContainsName(result, name))
				result.push_back(name);
		}
		for (const std::string& name : foundNames)
		{
			if (!name.empty() && !ContainsName(result, name))
				result.push_back(name);
		}
		return result;
	}
};
