//
// Changes the sprite of a frame and makes its bounds cover the whole image.
// If the size changes, the offset is adjusted to keep the character in place.
//

#ifndef SOFGV_SELECTSPRITEOPERATION_HPP
#define SOFGV_SELECTSPRITEOPERATION_HPP


#include "Operation.hpp"
#include "../EditableObject.hpp"

namespace SpiralOfFate
{
	class SelectSpriteOperation : public Operation {
	private:
		struct Value {
			std::string sprite;
			int x;
			int y;
			unsigned width;
			unsigned height;
			int offsetX;
			int offsetY;

			bool operator==(const Value &) const = default;
		};

		EditableObject &_obj;
		unsigned _action;
		unsigned _blockId;
		unsigned _id;
		Value _oldValue;
		Value _newValue;
		std::string _fieldName;

		void _set(const Value &value);

	public:
		SelectSpriteOperation(EditableObject &obj, const std::string &name, const std::string &sprite, unsigned width, unsigned height);
		void apply() override;
		void undo() override;
		[[nodiscard]] std::string getName() const noexcept override;
		[[nodiscard]] bool hasModification() const override;
		[[nodiscard]] bool hasFramedataModification() const override;
	};
}


#endif //SOFGV_SELECTSPRITEOPERATION_HPP
