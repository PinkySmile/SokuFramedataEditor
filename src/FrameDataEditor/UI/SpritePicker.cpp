//
// Visual sprite picker: a searchable grid of thumbnails for the current frame.
//

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <map>
#include "MainWindow.hpp"
#include "../Operations/DummyOperation.hpp"
#include "../Operations/SelectSpriteOperation.hpp"

namespace
{
	constexpr int CELL_W = 112;
	constexpr int CELL_H = 132;
	constexpr int THUMB = 100;
	constexpr int LOADS_PER_TICK = 6;

	struct Thumb {
		bool loaded = false;
		bool valid = false;
		unsigned width = 0;
		unsigned height = 0;
		tgui::Texture texture;
	};

	struct Cell {
		tgui::Panel::Ptr panel;
		tgui::Picture::Ptr picture;
	};

	struct PickerState {
		std::vector<std::string> sprites; // Names as stored in the framedata
		std::vector<size_t> shown;        // Indexes in sprites matching the search
		std::map<std::string, Thumb> thumbs;
		std::map<size_t, Cell> cells;     // Position in the grid -> widgets
		std::string selected;             // Lower case, without extension
		std::string highlighted;
		int columns = 0;
		bool rebuild = true;
		bool scrollToSelected = true;
		std::array<unsigned, 3> frame{};  // Action, sequence and frame being edited
	};

	std::string lower(std::string s)
	{
		std::ranges::transform(s, s.begin(), [](unsigned char c) -> char {
			return c >= 0x80 ? c : std::tolower(c);
		});
		return s;
	}

	std::string stem(const std::string &s)
	{
		return lower(s.substr(0, s.find_last_of('.')));
	}

	// Reads the image, crops the empty borders and scales it down to a thumbnail.
	void loadThumb(Thumb &thumb, const std::string &path, const std::array<SpiralOfFate::Color, 256> &palette)
	{
		thumb.loaded = true;

		auto entry = SpiralOfFate::game->package.find(path, ShadyCore::FileType::TYPE_IMAGE);

		if (entry == SpiralOfFate::game->package.end())
			return;

		ShadyCore::Image img;
		auto &stream = entry.open();

		ShadyCore::getResourceReader(entry.fileType())(&img, stream);
		entry.close(stream);
		if (!img.raw || !img.width || !img.height)
			return;
		thumb.width = img.width;
		thumb.height = img.height;

		auto pixel = [&](unsigned x, unsigned y) -> std::array<uint8_t, 4> {
			size_t i = static_cast<size_t>(y) * img.paddedWidth + x;

			if (img.bitsPerPixel == 8) {
				auto c = img.raw[i];

				if (!c)
					return {0, 0, 0, 0};
				return {palette[c].r, palette[c].g, palette[c].b, 255};
			}
			return {img.raw[i * 4 + 2], img.raw[i * 4 + 1], img.raw[i * 4], img.raw[i * 4 + 3]};
		};
		unsigned left = img.width, top = img.height, right = 0, bottom = 0;

		if (img.bitsPerPixel == 8 || img.bitsPerPixel == 24 || img.bitsPerPixel == 32)
			for (unsigned y = 0; y < img.height; y++)
				for (unsigned x = 0; x < img.width; x++)
					if (pixel(x, y)[3]) {
						left = std::min(left, x);
						right = std::max(right, x + 1);
						top = std::min(top, y);
						bottom = std::max(bottom, y + 1);
					}
		if (left < right && top < bottom) {
			double w = right - left;
			double h = bottom - top;
			double scale = std::min({THUMB / w, THUMB / h, 2.});
			std::vector<uint8_t> out(THUMB * THUMB * 4, 0);
			int ow = std::max(1, static_cast<int>(w * scale));
			int oh = std::max(1, static_cast<int>(h * scale));
			int ox = (THUMB - ow) / 2;
			int oy = THUMB - oh;

			for (int y = 0; y < oh; y++)
				for (int x = 0; x < ow; x++) {
					auto p = pixel(
						std::min<unsigned>(left + x / scale, right - 1),
						std::min<unsigned>(top + y / scale, bottom - 1)
					);

					std::ranges::copy(p, out.begin() + ((oy + y) * THUMB + ox + x) * 4);
				}
			thumb.texture.loadFromPixelData({THUMB, THUMB}, out.data());
			thumb.valid = true;
		}
		img.destroy();
	}
}

void SpiralOfFate::MainWindow::_createSpritePopup()
{
	auto state = std::make_shared<PickerState>();
	std::map<std::string, std::string> found;
	std::string folder = lower(this->_chrPath);

	for (auto &entry : game->package) {
		if (entry.first.fileType.type != ShadyCore::FileType::TYPE_IMAGE)
			continue;

		std::string name{entry.first.actualName};

		// Files from extra folders use backslashes on Windows
		std::ranges::replace(name, '\\', '/');
		if (!lower(name).starts_with(folder))
			continue;
		name.erase(0, folder.size());
		if (name.empty() || name.find('/') != std::string::npos)
			continue;
		found.emplace(stem(name), name.substr(0, name.find_last_of('.')) + ".bmp");
	}
	for (auto &name : found)
		state->sprites.push_back(name.second);

	// The blocker is invisible so the character stays visible while choosing
	auto blocker = tgui::Panel::create({"100%", "100%"});
	auto content = tgui::Panel::create({"&.w * 0.5", "&.h - 60"});
	auto search = tgui::EditBox::create();
	auto count = tgui::Label::create();
	auto grid = tgui::ScrollablePanel::create({"&.w", "&.h - 84"});
	auto info = tgui::Label::create();
	auto ok = tgui::Button::create(this->localize("message_box.button.ok"));
	auto cancel = tgui::Button::create(this->localize("message_box.button.cancel"));

	this->_paused = true;
	state->frame = {
		static_cast<unsigned>(this->_object->_action),
		static_cast<unsigned>(this->_object->_actionBlock),
		static_cast<unsigned>(this->_object->_animation)
	};
	if (this->_pendingTransaction)
		this->commitTransaction();

	blocker->getRenderer()->setBackgroundColor(tgui::Color::Transparent);
	blocker->getRenderer()->setBorders(0);
	blocker->setUserData(false);
	this->add(blocker);
	content->setPosition("&.w - w - 10", 30);
	this->add(content);

	search->setPosition(10, 10);
	search->setSize("&.w - 130", 22);
	search->setDefaultText(this->localize("popup.search"));
	content->add(search);
	count->setPosition("&.w - 110", 12);
	content->add(count);
	grid->setPosition(0, 42);
	grid->getRenderer()->setBorders({0, 1, 0, 1});
	grid->getHorizontalScrollbar()->setPolicy(tgui::Scrollbar::Policy::Never);
	grid->getVerticalScrollbar()->setPolicy(tgui::Scrollbar::Policy::Always);
	grid->getVerticalScrollbar()->setScrollAmount(CELL_H / 2);
	content->add(grid);
	info->setPosition(10, "&.h - 32");
	content->add(info);
	ok->setSize(80, 24);
	ok->setPosition("&.w - 180", "&.h - 33");
	content->add(ok);
	cancel->setSize(80, 24);
	cancel->setPosition("&.w - 90", "&.h - 33");
	content->add(cancel);

	auto pick = [this, state](const std::string &sprite) {
		auto &thumb = state->thumbs[sprite];

		if (!thumb.loaded)
			loadThumb(thumb, this->_chrPath + sprite, this->_palettes[this->_selectedPalette].colors);
		if (!thumb.width || !thumb.height)
			return;
		if (!this->_pendingTransaction)
			this->startTransaction();
		std::lock_guard guard{this->_saveMutex};

		// Undo the previous choice first, so going back to the original sprite is not an edit
		this->_pendingTransaction->undo();
		this->_pendingTransaction = std::make_unique<DummyOperation>();
		if (stem(this->_object->getFrameData().spritePath) != stem(sprite))
			this->updateTransaction([&]{
				return new SelectSpriteOperation(
					*this->_object,
					this->localize("animation.sprite"),
					sprite,
					thumb.width,
					thumb.height
				);
			});
		this->_requireReload = true;
	};
	auto filter = [state, count](const tgui::String &text) {
		std::string query = lower(text.toStdString());

		state->shown.clear();
		for (size_t i = 0; i < state->sprites.size(); i++)
			if (lower(state->sprites[i]).find(query) != std::string::npos)
				state->shown.push_back(i);
		count->setText(std::to_string(state->shown.size()) + " / " + std::to_string(state->sprites.size()));
		state->rebuild = true;
	};
	auto close = [this](bool keep, const std::weak_ptr<tgui::Panel> &blocker_w, const std::weak_ptr<tgui::Panel> &content_w) {
		if (this->_pendingTransaction) {
			if (keep)
				this->commitTransaction();
			else
				this->cancelTransaction();
		}
		this->_requireReload = true;
		this->_spritePickerTick = nullptr;
		this->remove(blocker_w.lock());
		this->remove(content_w.lock());
	};

	// Called every tick. Only the visible part of the grid has widgets, as there can be thousands of sprites.
	this->_spritePickerTick = [this, state, pick, grid_w = std::weak_ptr(grid), info_w = std::weak_ptr(info)] {
		auto grid = grid_w.lock();

		if (!grid)
			return;

		// Moving to another frame with the shortcuts keeps the choice made on the previous one
		std::array<unsigned, 3> frame{
			static_cast<unsigned>(this->_object->_action),
			static_cast<unsigned>(this->_object->_actionBlock),
			static_cast<unsigned>(this->_object->_animation)
		};

		if (frame != state->frame) {
			if (this->_pendingTransaction)
				this->commitTransaction();
			state->frame = frame;
		}

		float width = grid->getInnerSize().x - grid->getVerticalScrollbar()->getWidth();
		float height = grid->getInnerSize().y;
		int columns = std::max(1, static_cast<int>(width / CELL_W));

		state->selected = stem(this->_object->getFrameData().spritePath);
		if (state->rebuild || columns != state->columns) {
			state->rebuild = false;
			state->columns = columns;
			state->cells.clear();
			grid->removeAllWidgets();

			auto rows = (state->shown.size() + columns - 1) / columns;

			grid->setContentSize({width, static_cast<float>(rows * CELL_H)});
			grid->getVerticalScrollbar()->setValue(0);
			if (state->scrollToSelected) {
				for (size_t i = 0; i < state->shown.size(); i++)
					if (stem(state->sprites[state->shown[i]]) == state->selected)
						grid->getVerticalScrollbar()->setValue(std::max(0, static_cast<int>(i / columns * CELL_H - height / 2 + CELL_H / 2)));
				state->scrollToSelected = false;
			}
		}

		size_t scroll = grid->getVerticalScrollbar()->getValue();
		size_t first = scroll / CELL_H * columns;
		size_t last = std::min(state->shown.size(), static_cast<size_t>((scroll + height) / CELL_H + 1) * columns);

		for (auto it = state->cells.begin(); it != state->cells.end();) {
			if (it->first < first || it->first >= last) {
				grid->remove(it->second.panel);
				it = state->cells.erase(it);
			} else
				++it;
		}

		bool recolor = state->selected != state->highlighted;
		int budget = LOADS_PER_TICK;

		state->highlighted = state->selected;
		for (size_t i = first; i < last; i++) {
			const auto &sprite = state->sprites[state->shown[i]];
			auto &cell = state->cells[i];
			bool created = !cell.panel;

			if (created) {
				auto label = tgui::Label::create(sprite.substr(0, sprite.find_last_of('.')));

				cell.panel = tgui::Panel::create({CELL_W - 6, CELL_H - 6});
				cell.panel->setPosition(i % columns * CELL_W + 3, i / columns * CELL_H + 3);
				cell.panel->getRenderer()->setBorders(2);
				label->setTextSize(11);
				label->setAutoSize(false);
				label->getScrollbar()->setPolicy(tgui::Scrollbar::Policy::Never);
				label->setSize("&.w", 18);
				label->setPosition(0, "&.h - h");
				label->setHorizontalAlignment(tgui::HorizontalAlignment::Center);
				label->getRenderer()->setTextColor(tgui::Color::White);
				label->setIgnoreMouseEvents(true);
				cell.panel->add(label);
				cell.panel->onClick(pick, sprite);
				grid->add(cell.panel);
			}
			if (created || recolor) {
				bool current = stem(sprite) == state->selected;

				cell.panel->getRenderer()->setBackgroundColor(current ? tgui::Color{0x30, 0x60, 0x30} : tgui::Color{0x50, 0x58, 0x60});
				cell.panel->getRenderer()->setBorderColor(current ? tgui::Color{0x40, 0xFF, 0x40} : tgui::Color{0x30, 0x30, 0x30});
			}
			if (cell.picture)
				continue;

			auto &thumb = state->thumbs[sprite];

			if (!thumb.loaded) {
				if (budget-- <= 0)
					continue;
				loadThumb(thumb, this->_chrPath + sprite, this->_palettes[this->_selectedPalette].colors);
			}
			if (!thumb.valid)
				continue;
			cell.picture = tgui::Picture::create(thumb.texture);
			cell.picture->setSize(THUMB, THUMB);
			cell.picture->setPosition(1, 2);
			cell.picture->setIgnoreMouseEvents(true);
			cell.panel->add(cell.picture);
			cell.picture->moveToBack();
		}
		if (auto info = info_w.lock()) {
			auto &data = this->_object->getFrameData();

			info->setText(data.spritePath + "  " + std::to_string(data.texWidth) + "x" + std::to_string(data.texHeight));
		}
	};

	Utils::setRenderer(search);
	Utils::setRenderer(ok);
	Utils::setRenderer(cancel);
	Utils::setRenderer(count);
	Utils::setRenderer(info);
	filter("");
	search->onTextChange(filter);
	ok->onClick(close, true, std::weak_ptr(blocker), std::weak_ptr(content));
	cancel->onClick(close, false, std::weak_ptr(blocker), std::weak_ptr(content));
	search->setFocused(true);
}
