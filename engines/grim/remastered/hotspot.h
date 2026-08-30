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

#ifndef GRIM_HOTSPOT_H
#define GRIM_HOTSPOT_H

#include "common/array.h"
#include "common/endian.h"
#include "common/str.h"

#include "engines/grim/pool.h"

#include "math/vector2d.h"
#include "math/vector3d.h"

namespace Grim {

/**
 * The coordinate space the coordinates of a hotspot are expressed in.
 * These match the COORDS_* constants the Remastered scripts define in _ui.lua.
 */
enum HotspotCoords {
	kCoordsLegacy = 0,     ///< 640x480, the resolution of the original game
	kCoordsGamescreen = 1, ///< 1920x1080
	kCoordsGlobal = 2      ///< 1920x1080
};

/**
 * The kind of hotspot QueryActiveHotspots() is being asked for.
 * These match the HOTSPOT_* constants the Remastered scripts define in
 * _mouse.lua.
 */
enum HotspotMode {
	kHotspotNormal = 0,
	kHotspotSpecial = 1,
	kHotspotMenu = 2,
	kHotspotOnlyPath = 3,
	kHotspotQuery = 5
};

/**
 * A hotspot read from the .hot file of a set. Sets that can be navigated with
 * the mouse have one, listing the hotspots of each of the camera setups of the
 * set. The regions are polygons in the 640x480 coordinate space of the
 * original game, and are stored here normalized to the 0..1 range.
 */
struct SceneHotspot {
	enum Type {
		kTypeObject,  ///< An examine/use target, _id names its message id
		kTypeWalk,    ///< A walk target, _path holds where to walk to
		kTypeDynamic, ///< An object hotspot tracking a moving actor
		kTypeSpecial
	};

	SceneHotspot();

	/**
	 * Test a point, given in normalized (0..1) screen coordinates, against
	 * the region of this hotspot.
	 */
	bool containsPoint(const Math::Vector2d &pos) const;

	/** The name of the type of this hotspot, as the scripts know it. */
	const char *getTypeName() const;

	Common::String _name;
	Common::String _id;
	Type _type;
	int _cursor;
	Common::Array<Math::Vector3d> _path;
	/** Where a kTypeDynamic hotspot sits relative to the actor it follows. */
	Math::Vector3d _offset;
	Common::Array<Math::Vector2d> _region;
	Math::Vector2d _boundsMin;
	Math::Vector2d _boundsMax;
};

/**
 * A hotspot created by the scripts with AddHotspot(). Unlike the hotspots of a
 * set these are plain rectangles, and they are used for the user interface:
 * menu entries, the inventory, and the on-screen buttons.
 */
class Hotspot : public PoolObject<Hotspot> {
public:
	Hotspot(const Common::String &name, float x, float y, float width, float height);
	~Hotspot();

	static int32 getStaticTag() { return MKTAG('H', 'O', 'T', 'S'); }

	/** Select the coordinate space the rectangle was given in. */
	void setCoords(int coords) { _coords = coords; }

	/**
	 * Test a point, given in normalized (0..1) screen coordinates, against
	 * this hotspot.
	 */
	bool containsPoint(const Math::Vector2d &pos) const;

	/** The id the scripts gave this hotspot when they created it. */
	const Common::String &getName() const { return _name; }
	int getCursor() const { return _cursor; }
	void setCursor(int cursor) { _cursor = cursor; }
	bool isMenu() const { return _menu != 0; }
	void setMenu(int menu) { _menu = menu; }

private:
	Common::String _name;
	float _x;
	float _y;
	float _width;
	float _height;
	int _coords;
	int _cursor;
	int _menu;
};

/**
 * Keeps track of the hotspots of the set that is currently being displayed.
 *
 * The hotspots of a set live in a plain text .hot file next to its .set file,
 * grouped by the camera setup they belong to. They are parsed on demand and
 * cached for as long as the same set stays current.
 */
class HotspotManager {
public:
	HotspotManager();
	~HotspotManager();

	/**
	 * The hotspots of the currently active set and camera setup. Returns an
	 * empty array when the current set has no hotspots.
	 */
	const Common::Array<SceneHotspot> &getSceneHotspots();

	/** Convert a position in screen pixels to normalized (0..1) coordinates. */
	static Math::Vector2d normalizeScreenPos(int x, int y);

private:
	void loadFile(const Common::String &setName);

	Common::String _loadedSet;
	Common::Array<Common::Array<SceneHotspot> > _setups;
	Common::Array<SceneHotspot> _noHotspots;
};

} // end of namespace Grim

#endif
