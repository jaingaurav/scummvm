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

#include "common/stream.h"
#include "common/textconsole.h"

#include "graphics/cursorman.h"
#include "graphics/surface.h"

#include "image/png.h"

#include "engines/grim/debug.h"
#include "engines/grim/gfx_base.h"
#include "engines/grim/resource.h"
#include "engines/grim/remastered/cursor.h"

namespace Grim {

CursorManager::CursorManager() : _scaledFor(0), _current(kCursorHidden), _visible(false) {
	for (int i = 0; i < kNumCursors; ++i) {
		_surfaces[i] = nullptr;
	}
}

CursorManager::~CursorManager() {
	freeSurfaces();
}

void CursorManager::freeSurfaces() {
	for (int i = 0; i < kNumCursors; ++i) {
		if (_surfaces[i]) {
			_surfaces[i]->free();
			delete _surfaces[i];
			_surfaces[i] = nullptr;
		}
	}
}

const Graphics::Surface *CursorManager::getSurface(int id) {
	if (id < 0 || id >= kNumCursors) {
		return nullptr;
	}

	// The images are drawn for a 1920x1080 screen, scale them along with it.
	int screenWidth = g_driver ? g_driver->getScreenWidth() : GfxBase::getGlobalWidth();
	if (screenWidth != _scaledFor) {
		freeSurfaces();
		_scaledFor = screenWidth;
	}

	if (_surfaces[id]) {
		return _surfaces[id];
	}

	Common::String filename = Common::String::format("cursor%02d.png", id);
	Common::SeekableReadStream *stream = g_resourceloader->openNewStreamFile(filename);
	if (!stream) {
		Debug::warning(Debug::Engine, "Could not find cursor image %s", filename.c_str());
		return nullptr;
	}

	Image::PNGDecoder decoder;
	bool ok = decoder.loadStream(*stream);
	delete stream;
	if (!ok || !decoder.getSurface()) {
		Debug::warning(Debug::Engine, "Could not decode cursor image %s", filename.c_str());
		return nullptr;
	}

	const Graphics::Surface *decoded = decoder.getSurface();
	Graphics::Surface *surface = decoded->convertTo(Graphics::PixelFormat::createFormatRGBA32());

	int width = decoded->w * screenWidth / GfxBase::getGlobalWidth();
	if (width > 0 && width != decoded->w) {
		Graphics::Surface *scaled = surface->scale(width, decoded->h * width / decoded->w, true);
		surface->free();
		delete surface;
		surface = scaled;
	}

	Debug::debug(Debug::Engine, "Loaded %s as a %dx%d cursor", filename.c_str(), surface->w, surface->h);

	_surfaces[id] = surface;
	return surface;
}

void CursorManager::setCursor(int id) {
	if (id == _current) {
		return;
	}
	Debug::debug(Debug::Engine, "Cursor changed from %d to %d", _current, id);
	_current = id;

	const Graphics::Surface *surface = getSurface(id);
	if (!surface) {
		CursorMan.showMouse(false);
		return;
	}

	// The cursors are crosshairs and arrows drawn around their center.
	CursorMan.replaceCursor(*surface, surface->w / 2, surface->h / 2, 0);
	CursorMan.showMouse(_visible);
}

void CursorManager::showCursor(bool visible) {
	_visible = visible;
	CursorMan.showMouse(visible && getSurface(_current) != nullptr);
}

void CursorManager::preload() {
	for (int i = 0; i < kNumCursors; ++i) {
		getSurface(i);
	}
}

} // end of namespace Grim
