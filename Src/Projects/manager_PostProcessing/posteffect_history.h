#pragma once

/**	\file	posteffect_history.h

Sergei <Neill3d> Solokhin 2026

GitHub page - https://github.com/Neill3d/OpenMoBu
Licensed under The "New" BSD License - https://github.com/Neill3d/OpenMoBu/blob/master/LICENSE

*/

#include "GL/glew.h"
#include "Framebuffer.h"
#include "posteffect_history_validity.h"

#include <array>
#include <cstdint>
#include <memory>

/// <summary>
/// a pixel format of an effect history (and of an effect buffer, see Buffer Format of a user effect)
/// </summary>
enum class EEffectBufferFormat : uint8_t
{
	RGBA8,
	RGBA16F
};

// set the color format of the attachments, call it before the textures are made (FrameBuffer::ReSize)
void SetFramebufferColorFormat(FrameBuffer* buffer, int numberOfColorAttachments, EEffectBufferFormat format);

// a part of a framebuffer pool name, the pool doesn't compare formats, a format needs its own buffer
[[nodiscard]] const char* GetBufferFormatNameSuffix(EEffectBufferFormat format) noexcept;

/// <summary>
/// what the content of a history attachment was drawn with, the history is valid for the next draw
///  only when these values are still compatible (see the validity rules)
/// </summary>
struct EffectHistoryRecord
{
	bool hasContent{ false }; //!< false for a new attachment, it has no output of a draw yet

	double localTime{ 0.0 }; //!< playback time of the draw (in seconds)
	float modelViewProj[16]{ 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 }; //!< the camera of the draw
	EffectHistoryKeys keys; //!< what the draw depends on, see EffectHistoryValidity
};

/// <summary>
/// the output of an effect of its previous draw at one site (in the effects chain or as a source of another effect).
///  Two color attachments are used in turn: the read one holds the previous output (historySampler),
///  the final pass of the current draw goes into the write one, then they are swapped
/// </summary>
class EffectHistory
{
public:

	static constexpr uint64_t NEVER_WRITTEN{ UINT64_MAX };

	EffectHistory(int width, int height, EEffectBufferFormat format);

	[[nodiscard]] bool IsOk() const;
	[[nodiscard]] bool IsCompatible(int width, int height, EEffectBufferFormat format) const noexcept;

	[[nodiscard]] int GetWidth() const noexcept { return mWidth; }
	[[nodiscard]] int GetHeight() const noexcept { return mHeight; }
	[[nodiscard]] EEffectBufferFormat GetFormat() const noexcept { return mFormat; }

	// is the history already written during the given frame (the same site is drawn twice in a frame)
	[[nodiscard]] bool IsWrittenInFrame(uint64_t frameIndex) const noexcept { return mLastWriteFrame == frameIndex; }

	//
	// the previous output, for the draw during the given frame
	// NOTE: after a write in the same frame the previous output is in the other attachment

	[[nodiscard]] GLuint GetPreviousTexture(uint64_t frameIndex) const;
	[[nodiscard]] const EffectHistoryRecord& GetPreviousRecord(uint64_t frameIndex) const;

	//
	// write the current output, render the final pass into GetWriteAttachment of GetFramebuffer,
	//  then call CommitWrite with what the draw was made with

	[[nodiscard]] FrameBuffer* GetFramebuffer() { return mFramebuffer.get(); }
	[[nodiscard]] int GetWriteAttachment() const noexcept { return 1 - mReadAttachment; }

	// the written attachment becomes the previous output for the next frame
	void CommitWrite(uint64_t frameIndex, const EffectHistoryRecord& record);

private:

	std::unique_ptr<FrameBuffer> mFramebuffer;
	std::array<EffectHistoryRecord, 2> mRecords; //!< a record of each attachment

	int mWidth{ 1 };
	int mHeight{ 1 };
	EEffectBufferFormat mFormat{ EEffectBufferFormat::RGBA8 };

	int mReadAttachment{ 0 };
	uint64_t mLastWriteFrame{ NEVER_WRITTEN };

	// a new texture has an undefined content, it's cleared once
	void Clear();
};
