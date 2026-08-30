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
#include "common/tokenizer.h"

#include "engines/grim/debug.h"
#include "engines/grim/gfx_base.h"
#include "engines/grim/grim.h"
#include "engines/grim/resource.h"
#include "engines/grim/set.h"
#include "engines/grim/remastered/cursor.h"
#include "engines/grim/remastered/hotspot.h"

namespace Grim {

/**
 * The .hot files name the cursor of a hotspot instead of numbering it. The
 * names are those of the four direction arrows and of the crosshair that marks
 * something to look at.
 */
static int cursorIdForName(const Common::String &name) {
	if (name == "hotspot") {
		return kCursorHotspot;
	} else if (name == "arrow_right") {
		return kCursorArrowRight;
	} else if (name == "arrow_left") {
		return kCursorArrowLeft;
	} else if (name == "arrow_up") {
		return kCursorArrowUp;
	} else if (name == "arrow_down") {
		return kCursorArrowDown;
	}
	Debug::warning(Debug::Engine, "Unknown hotspot cursor '%s'", name.c_str());
	return kCursorDefault;
}

/** Crossing number test, so that the concave regions work as well. */
static bool polygonContainsPoint(const Common::Array<Math::Vector2d> &poly, const Math::Vector2d &pos) {
	bool inside = false;
	uint count = poly.size();
	for (uint i = 0, j = count - 1; i < count; j = i++) {
		float yi = poly[i].getY();
		float yj = poly[j].getY();
		if ((yi > pos.getY()) == (yj > pos.getY())) {
			continue;
		}
		float x = poly[i].getX() + (pos.getY() - yi) * (poly[j].getX() - poly[i].getX()) / (yj - yi);
		if (pos.getX() < x) {
			inside = !inside;
		}
	}
	return inside;
}

SceneHotspot::SceneHotspot() : _type(kTypeObject), _cursor(kCursorHotspot) {
}

bool SceneHotspot::containsPoint(const Math::Vector2d &pos) const {
	if (_region.size() < 3) {
		return false;
	}
	// The bounding box rejects the vast majority of the tests up front.
	if (pos.getX() < _boundsMin.getX() || pos.getX() > _boundsMax.getX() ||
	    pos.getY() < _boundsMin.getY() || pos.getY() > _boundsMax.getY()) {
		return false;
	}
	return polygonContainsPoint(_region, pos);
}

const char *SceneHotspot::getTypeName() const {
	switch (_type) {
	case kTypeWalk:
		return "walk";
	case kTypeDynamic:
		return "dynamic";
	case kTypeSpecial:
		return "special";
	default:
		// The scripts know the plain object hotspots as the normal ones.
		return "normal";
	}
}

Hotspot::Hotspot(const Common::String &name, float x, float y, float width, float height) :
		_name(name), _x(x), _y(y), _width(width), _height(height),
		_coords(kCoordsLegacy), _cursor(kCursorDefault), _menu(0) {
}

Hotspot::~Hotspot() {
}

bool Hotspot::containsPoint(const Math::Vector2d &pos) const {
	float screenWidth = (_coords == kCoordsLegacy) ? GfxBase::getGameWidth() : GfxBase::getGlobalWidth();
	float screenHeight = (_coords == kCoordsLegacy) ? GfxBase::getGameHeight() : GfxBase::getGlobalHeight();

	float x = pos.getX() * screenWidth;
	float y = pos.getY() * screenHeight;

	return x >= _x && x < _x + _width && y >= _y && y < _y + _height;
}

HotspotManager::HotspotManager() {
}

HotspotManager::~HotspotManager() {
}

Math::Vector2d HotspotManager::normalizeScreenPos(int x, int y) {
	float width = g_driver ? g_driver->getScreenWidth() : GfxBase::getGameWidth();
	float height = g_driver ? g_driver->getScreenHeight() : GfxBase::getGameHeight();
	if (width <= 0 || height <= 0) {
		return Math::Vector2d(0.0f, 0.0f);
	}
	return Math::Vector2d(x / width, y / height);
}

const Common::Array<SceneHotspot> &HotspotManager::getSceneHotspots() {
	Set *set = g_grim->getCurrSet();
	if (!set) {
		return _noHotspots;
	}

	if (set->getName() != _loadedSet) {
		loadFile(set->getName());
	}

	int setup = set->getSetup();
	if (setup < 0 || setup >= (int)_setups.size()) {
		return _noHotspots;
	}
	return _setups[setup];
}

/** Read the numbers out of a "(1 2 3)" style tuple. */
static void parseTuple(const Common::String &text, float *values, int count) {
	Common::StringTokenizer tokens(text, " \t()");
	for (int i = 0; i < count; ++i) {
		if (tokens.empty()) {
			return;
		}
		values[i] = (float)atof(tokens.nextToken().c_str());
	}
}

void HotspotManager::loadFile(const Common::String &setName) {
	_loadedSet = setName;
	_setups.clear();

	Common::String filename = setName;
	if (filename.hasSuffix(".set")) {
		filename = Common::String(filename.c_str(), filename.size() - 4);
	}
	filename += ".hot";

	Common::SeekableReadStream *stream = g_resourceloader->openNewStreamFile(filename);
	if (!stream) {
		Debug::debug(Debug::Engine, "Set %s has no hotspots", setName.c_str());
		return;
	}

	int setup = -1;
	SceneHotspot *current = nullptr;
	while (!stream->eos()) {
		Common::String line = stream->readLine();
		// The files are stored with DOS line endings and are indented
		// with tabs, except for the odd line indented with spaces.
		line.trim();
		if (line.empty() || line[0] == '#') {
			continue;
		}

		Common::String keyword(line);
		Common::String value;
		uint space = line.findFirstOf(" \t");
		if (space != Common::String::npos) {
			keyword = Common::String(line.c_str(), space);
			value = Common::String(line.c_str() + space);
			value.trim();
		}

		if (keyword == "setup") {
			setup = atoi(value.c_str());
			if (setup >= 0 && setup >= (int)_setups.size()) {
				_setups.resize(setup + 1);
			}
			current = nullptr;
			continue;
		}

		if (keyword == "hotspot") {
			if (setup < 0 || setup >= (int)_setups.size()) {
				Debug::warning(Debug::Engine, "Hotspot outside of a setup in %s", filename.c_str());
				current = nullptr;
				continue;
			}
			_setups[setup].push_back(SceneHotspot());
			current = &_setups[setup].back();
			current->_name = value;
			continue;
		}

		if (!current) {
			continue;
		}

		if (keyword == "id") {
			current->_id = value;
		} else if (keyword == "type") {
			if (value == "walk") {
				current->_type = SceneHotspot::kTypeWalk;
			} else if (value == "dynamic") {
				current->_type = SceneHotspot::kTypeDynamic;
			} else if (value == "special") {
				current->_type = SceneHotspot::kTypeSpecial;
			} else {
				current->_type = SceneHotspot::kTypeObject;
			}
		} else if (keyword == "cursor") {
			current->_cursor = cursorIdForName(value);
		} else if (keyword == "offset") {
			float coords[3] = { 0.0f, 0.0f, 0.0f };
			parseTuple(value, coords, 3);
			current->_offset.set(coords[0], coords[1], coords[2]);
		} else if (keyword == "path" || keyword == "region") {
			// Both are written as "<count>: (a b [c]) (a b [c]) ...".
			uint colon = value.findFirstOf(':');
			if (colon == Common::String::npos) {
				continue;
			}
			int count = atoi(value.c_str());
			Common::String points(value.c_str() + colon + 1);
			uint pos = 0;
			for (int i = 0; i < count; ++i) {
				uint open = points.findFirstOf('(', pos);
				if (open == Common::String::npos) {
					break;
				}
				uint close = points.findFirstOf(')', open);
				if (close == Common::String::npos) {
					break;
				}
				Common::String tuple(points.c_str() + open, close - open + 1);
				pos = close + 1;

				float coords[3] = { 0.0f, 0.0f, 0.0f };
				if (keyword == "path") {
					parseTuple(tuple, coords, 3);
					current->_path.push_back(Math::Vector3d(coords[0], coords[1], coords[2]));
				} else {
					parseTuple(tuple, coords, 2);
					// Normalize the 640x480 screen space of the original
					// game, so that a region can be compared against a
					// hotspot placed by a script in another space.
					current->_region.push_back(Math::Vector2d(coords[0] / GfxBase::getGameWidth(),
					                                         coords[1] / GfxBase::getGameHeight()));
				}
			}

			// A hotspot that has no path of its own is still written with a
			// single (0 0 0) point standing in for one. Throw it away, or the
			// scripts take it for a real path and walk the actor to the origin
			// of the set instead of using the object the hotspot names.
			if (keyword == "path" && current->_path.size() == 1 && current->_path[0].isZero()) {
				current->_path.clear();
			}

			if (keyword == "region" && !current->_region.empty()) {
				current->_boundsMin = current->_region[0];
				current->_boundsMax = current->_region[0];
				for (uint i = 1; i < current->_region.size(); ++i) {
					const Math::Vector2d &point = current->_region[i];
					current->_boundsMin.setX(MIN(current->_boundsMin.getX(), point.getX()));
					current->_boundsMin.setY(MIN(current->_boundsMin.getY(), point.getY()));
					current->_boundsMax.setX(MAX(current->_boundsMax.getX(), point.getX()));
					current->_boundsMax.setY(MAX(current->_boundsMax.getY(), point.getY()));
				}
			}
		}
	}
	delete stream;

	if (Debug::isChannelEnabled(Debug::Engine)) {
		for (uint i = 0; i < _setups.size(); ++i) {
			Debug::debug(Debug::Engine, "Loaded %u hotspots for setup %u of %s",
			             _setups[i].size(), i, filename.c_str());
		}
	}
}

} // end of namespace Grim
