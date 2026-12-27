//
// Changes the sprite of a frame and makes its bounds cover the whole image.
//

#include "SelectSpriteOperation.hpp"

namespace SpiralOfFate
{
	SelectSpriteOperation::SelectSpriteOperation(EditableObject &obj, const std::string &name, const std::string &sprite, unsigned width, unsigned height) :
		_obj(obj),
		_action(obj._action),
		_blockId(obj._actionBlock),
		_id(obj._animation),
		_newValue{sprite, 0, 0, width, height, 0, 0},
		_fieldName(name)
	{
		auto &data = obj.getFrameData();

		this->_oldValue = {data.spritePath, data.texOffsetX, data.texOffsetY, data.texWidth, data.texHeight, data.offsetX, data.offsetY};
		this->_newValue.offsetX = data.offsetX;
		this->_newValue.offsetY = data.offsetY;
		if (width == data.texWidth && height == data.texHeight)
			return;

		// Frames already using this sprite at its full size know where the character stands in it
		for (auto &[id, action] : obj._schema.framedata)
			for (auto &sequence : action)
				for (auto &frame : sequence)
					if (
						&frame != &data &&
						frame.spritePath == sprite &&
						frame.renderGroup == data.renderGroup &&
						frame.texWidth == width && frame.texHeight == height
					) {
						this->_newValue.offsetX = frame.offsetX;
						this->_newValue.offsetY = frame.offsetY;
						return;
					}

		// Otherwise keep the horizontal center and the bottom of the image where they were
		int scale = data.renderGroup == 0 ? 2 : 1;

		this->_newValue.offsetX += (static_cast<int>(width) - static_cast<int>(data.texWidth)) * scale / 2;
		this->_newValue.offsetY += (static_cast<int>(height) - static_cast<int>(data.texHeight)) * scale;
	}

	void SelectSpriteOperation::_set(const Value &value)
	{
		this->_obj._action = this->_action;
		this->_obj._actionBlock = this->_blockId;
		this->_obj._animation = this->_id;

		auto &data = this->_obj.getFrameData();

		data.spritePath = value.sprite;
		data.texOffsetX = value.x;
		data.texOffsetY = value.y;
		data.texWidth = value.width;
		data.texHeight = value.height;
		data.offsetX = value.offsetX;
		data.offsetY = value.offsetY;
		data.reloadTexture();
	}

	void SelectSpriteOperation::apply()
	{
		this->_set(this->_newValue);
	}

	void SelectSpriteOperation::undo()
	{
		this->_set(this->_oldValue);
	}

	std::string SelectSpriteOperation::getName() const noexcept
	{
		return this->_fieldName;
	}

	bool SelectSpriteOperation::hasModification() const
	{
		return this->_oldValue != this->_newValue;
	}

	bool SelectSpriteOperation::hasFramedataModification() const
	{
		return true;
	}
}
