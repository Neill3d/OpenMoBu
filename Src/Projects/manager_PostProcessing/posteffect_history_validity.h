#pragma once

/**	\file	posteffect_history_validity.h

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

// NOTE: no fbsdk and no GL dependencies, the rules are unit tested

#include <cstdint>

/// <summary>
/// what a draw of an effect depends on, a history drawn with other keys can't be used (historyValid is 0)
/// </summary>
struct EffectHistoryKeys
{
	const void* camera{ nullptr };			//!< the camera of the pane
	const void* postProcessData{ nullptr };	//!< the post process object of the pane
	uint32_t sceneGeneration{ 0 };			//!< changes on file new / open / merge, see SceneGeneration
	uint32_t shaderGeneration{ 0 };			//!< changes on every shader load (a reload, a context change)
	int variation{ 0 };						//!< the selected shader variation
	uint32_t renderSession{ 0 };			//!< changes when a file render starts or ends

	[[nodiscard]] bool IsSame(const EffectHistoryKeys& other) const noexcept
	{
		return camera == other.camera
			&& postProcessData == other.postProcessData
			&& sceneGeneration == other.sceneGeneration
			&& shaderGeneration == other.shaderGeneration
			&& variation == other.variation
			&& renderSession == other.renderSession;
	}
};

enum class EHistoryState : uint8_t
{
	Valid,
	NoContent,		//!< the first draw, a new buffer after a resize, a Resolution or a format change
	KeysChanged,	//!< camera, post process object, scene, shader reload, variation, file render start or end
	StepBack,		//!< playback time went back (scrubbing back, a loop)
	Jump			//!< playback time went forward by more than MAX_FRAME_STEP frames
};

/// <summary>
/// can the previous output of an effect be used for the current draw (historyValid)
/// </summary>
/// <remarks>
/// The viewer draws in real time, several times per animation frame or with dropped frames, so a step of
///  a part of a frame up to MAX_FRAME_STEP frames is a continuous playback. A redraw of the same time is valid,
///  the camera can move during a pause (a reprojection handles that)
/// </remarks>
class EffectHistoryValidity
{
public:

	static constexpr double MAX_FRAME_STEP{ 3.0 }; //!< in frames

	[[nodiscard]] static EHistoryState Check(
		bool hasContent,
		const EffectHistoryKeys& historyKeys, double historyLocalTime,
		const EffectHistoryKeys& currentKeys, double currentLocalTime,
		double frameDuration) noexcept
	{
		if (!hasContent)
			return EHistoryState::NoContent;

		if (!historyKeys.IsSame(currentKeys))
			return EHistoryState::KeysChanged;

		// NOTE: times come from FBTime, the same time is exactly the same value
		const double timeStep = currentLocalTime - historyLocalTime;
		if (timeStep < 0.0)
			return EHistoryState::StepBack;

		// NOTE: a small tolerance, a time of a frame is not exact in seconds
		const double maxStep = ((frameDuration > 0.0) ? frameDuration : 0.0) * (MAX_FRAME_STEP + 0.01);
		if (timeStep > maxStep)
			return EHistoryState::Jump;

		return EHistoryState::Valid;
	}
};
