/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#ifndef GRIM_REMASTERED_CURSOR_H
#define GRIM_REMASTERED_CURSOR_H

namespace Graphics {
struct Surface;
}

namespace Grim {

/**
 * The cursors of the Remastered version, stored as cursor00.png to
 * cursor07.png in IMAGES.LAB. The indices match the CURSOR_* constants the
 * scripts define in _mouse.lua, and the ones _mouse.lua does not name are the
 * four direction arrows the .hot files of the sets ask for.
 */
enum CursorId {
	kCursorHidden = -1,
	kCursorDefault = 0,
	kCursorHotspot = 1,
	kCursorWalk = 2,
	kCursorArrowRight = 3,
	kCursorArrowLeft = 4,
	kCursorArrowUp = 5,
	kCursorArrowDown = 6,
	kCursorDisabled = 7,
	kNumCursors = 8
};

/**
 * Draws the mouse cursor of the Remastered version.
 *
 * The cursor images are 96x96 pixels, drawn for a 1920x1080 screen, and are
 * centered on the position of the mouse. They are scaled to the size of the
 * screen they are loaded for, and reloaded when that size changes.
 */
class CursorManager {
public:
	CursorManager();
	~CursorManager();

	/** Select the cursor with the given index, or hide it when it is -1. */
	void setCursor(int id);
	int getCursor() const { return _current; }

	/** Show or hide the cursor without forgetting which one is selected. */
	void showCursor(bool visible);

	/** Load every cursor, so that the first use of one does not stall. */
	void preload();

private:
	const Graphics::Surface *getSurface(int id);
	void freeSurfaces();

	Graphics::Surface *_surfaces[kNumCursors];
	int _scaledFor;
	int _current;
	bool _visible;
};

} // end of namespace Grim

#endif
