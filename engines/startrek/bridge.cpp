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

 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.

 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

#include "startrek/bridge.h"
#include "startrek/iwfile.h"
#include "startrek/resource.h"
#include "startrek/room.h"
#include "startrek/startrek.h"

namespace StarTrek {

#define ACTOR_STANDING_SPOCK "xstndsp"
#define ACTOR_STANDING_MCCOY "xstndmc"
#define ACTOR_SITTING_SPOCK "bstndsp"

struct BridgeActorAndMenu {
	int id;
	const char *anim;
	const char *menu;
	int16 x;
	int16 y;
};

BridgeActorAndMenu bridgeActorsAndMenus[] = {
	{ 0, "bstndki", "command",  60,  100 },	// Kirk
	{ 1, "bstndsp", "comp",    200,   30 },	// Spock
	{ 4, "bstndsu", "helm",     60,   70 },	// Sulu
	{ 5, "bstndch", "nav",      60,   70 },	// Chekov
	{ 6, "bstnduh", "comm",     30,   30 },	// Uhura
	{ 7, "bstndsc", "eng",      30,   30 },	// Scotty
};

void StarTrekEngine::initBridge(bool b) {
	_gfx->loadPalette("bridge");
	_sound->loadMusicFile("bridge");

	// The bridge hums under everything while it is up; bridloop.voc carries the
	// repeat block that loops it. FUN_11dc_0b18 does not start it: the DOS build plays it
	// from the beam-up arm (252f:0262, 252f:0267) and the mission-start flyby
	// (11dc:39d3, 11dc:39d8), and carries it through a mode reset by replaying the
	// looping name at 252f:018c. Starting it on entry covers what those miss;
	// FUN_2948_1648 clears the four slots at DS:0xdda6 and the handle at DS:0xd5c.
	_sound->stopAllVocSounds();
	_sound->playVoc("bridloop");

	// The starfield goes back to the origin only on a fresh entry to the bridge and
	// only while the ship is not in orbit: 11dc:0b34 tests the parameter and
	// 11dc:0b3d the orbit flag.
	if (b && !_enterpriseState.inOrbit)
		initStarfieldPosition();

	loadBridge();

	// A fresh bridge starts with the cursor flying the ship (11dc:0b77).
	setBridgeControlMode(true);
}

// Scott's repair report puts the order's tagged name through "%s repaired,
// Captain." (11dc:1d7a walks this table at DS:0x1e0); every order has one.
static const struct {
	int16 target;
	const char *name;
} r3RepairNames[] = {
	{ kR3RepairShields, "#BRID\\SCOTSHIE#Shields" },
	{ kR3SystemHull, "#BRID\\SCOTHULL#Hull" },
	{ kR3SystemBridge, "#BRID\\SCOTBRID#Bridge" },
	{ kR3SystemSensors, "#BRID\\SCOTSENS#Sensors" },
	{ kR3SystemPortTorpedoes, "#BRID\\SCOTTORP#Torpedoes" },
	{ kR3SystemPortPhasers, "#BRID\\SCOTPHAS#Phasers" },
	{ kR3SystemImpulseEngines, "#BRID\\SCOTENGI#Engines" }
};

// The DOS build raises these on the shared action queue (FUN_1e8e_17b9; the repair
// event is pushed at 2f0d:1b80).
void StarTrekEngine::queueBridgeEvent(int event, int arg) {
	if (_bridgeEventCount < ARRAYSIZE(_bridgeEvents)) {
		_bridgeEvents[_bridgeEventCount].event = event;
		_bridgeEvents[_bridgeEventCount].arg = arg;
		_bridgeEventCount++;
	}
}

// One event is spoken per frame, in the order they were raised. FUN_11dc_1c82 takes
// one off the ring at DS:0xdc9a a call, advancing the read index at 11dc:1cb9.
void StarTrekEngine::speakBridgeEvent() {
	if (_bridgeEventCount == 0)
		return;
	int event = _bridgeEvents[0].event, arg = _bridgeEvents[0].arg;
	for (int i = 1; i < _bridgeEventCount; i++)
		_bridgeEvents[i - 1] = _bridgeEvents[i];
	_bridgeEventCount--;

	// None is spoken once the ship is lost (11dc:1ce6).
	if (_enterpriseR3.destroyed != 0)
		return;

	// All of them are Scott's: the DOS build passes the one header (DS:0x50).
	switch (event) {
	case kBridgeEventShieldsFailing:
		showTextboxBridge(kBridgeTalkerScotty, "#BRID\\BRID_S45#The shields are falling!");
		break;
	case kBridgeEventWeaponsOffline:
		showTextboxBridge(kBridgeTalkerScotty, "#BRID\\BRID_S37#Our weapons are off-line!");
		break;
	case kBridgeEventRepaired:
		for (int i = 0; i < ARRAYSIZE(r3RepairNames); i++) {
			if (r3RepairNames[i].target == arg) {
				showTextboxBridge(kBridgeTalkerScotty, Common::String::format("%s repaired, Captain.", r3RepairNames[i].name));
				break;
			}
		}
		break;
	default:
		break;
	}
}

void StarTrekEngine::loadBridge() {
	// The Enterprise is the camera and is never drawn, but it still needs its own
	// stats to fight with. Load them once so damage persists across bridge visits.
	if (!_enterpriseStatsLoaded && loadR3ShipData(&_enterpriseR3, "enterpri"))
		_enterpriseStatsLoaded = true;

	// Wherever the camera is, that is where she is, whether or not the position was
	// just reset: 11dc:0b4c copies the camera position into her and 11dc:0b5c the
	// orientation it is looking along.
	_enterpriseR3.pos = _starfieldPosition;
	_enterpriseR3.matrix = _someMatrix;

	initBridgeViewscreenStarfield();

	_gfx->setBackgroundImage("bridge");
	_gfx->loadPri("bridge");
	_gfx->copyBackgroundScreen();
	_system->updateScreen();

	loadBridgeActors();

	// The running light under the viewscreen. Its pixels are one colour and never
	// change; only its position does (FUN_11dc_136c).
	_gfx->addSprite(&_bridgeScannerSprite);
	Bitmap *scannerLight = new Bitmap(BRIDGE_SCANNER_WIDTH, BRIDGE_SCANNER_HEIGHT);
	memset(scannerLight->pixels, BRIDGE_SCANNER_COLOR, BRIDGE_SCANNER_WIDTH * BRIDGE_SCANNER_HEIGHT);
	_bridgeScannerSprite.setBitmap(scannerLight);
	_bridgeScannerStep = 0;
	_bridgeScannerSprite.setXYAndPriority(BRIDGE_SCANNER_X, BRIDGE_SCANNER_Y, 2);

	// Reserve the viewscreen area. The sprite itself is never drawn; the starfield
	// and any ships are rendered into the background underneath it.
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	// The schematics are drawn straight onto the background, so keep a clean copy of
	// the panels or a smaller silhouette leaves the edges of a larger one behind.
	captureAnalysisPanels();

	// The scope is its own sprite, so the sprite system handles erasing it. Only
	// the blips are drawn; the console shows through the rest (FUN_11dc_0c77).
	_gfx->addSprite(&_tacticalScopeSprite);
	_tacticalScopeSprite.setBitmap(new Bitmap(SCOPE_SIZE, SCOPE_SIZE));
	_tacticalScopeSprite.setXYAndPriority(SCOPE_X, SCOPE_Y, 2);

	addBridgePlanet();
	if (_enterpriseState.inOrbit)
		parkEnterpriseInOrbit();
}

// The .dsc names the set of pre-rendered views, so every ship class shares this.
// FUN_2f0d_0e49 reads it (2f0d:0ef1) and hands the ship to the display list.
void StarTrekEngine::addBridgeShip(R3 *r3, const Common::String &shapeName, const Point3 &pos) {
	if (!loadR3ShipData(r3, shapeName))
		return;

	r3->pos = pos;

	debugC(5, kDebugSpace, "%s: hull %d, shields %d, torpedoes %d/%d, phasers %d/%d, accel %d",
	       shapeName.c_str(), r3->systems[kR3SystemHull].charge, r3->shields[kR3SideForward].charge,
	       r3->systems[kR3SystemPortTorpedoes].charge, r3->systems[kR3SystemStarboardTorpedoes].charge,
	       r3->systems[kR3SystemPortPhasers].charge, r3->systems[kR3SystemStarboardPhasers].charge,
	       r3->maxAccel);

	addR3(r3);
}

void StarTrekEngine::BridgeBattle::reset() {
	active = false;
	endSequence = kSeqNone;
	endsOnOwnDamage = false;
}

void StarTrekEngine::EmergencyPower::reset() {
	active = 0;
	framesLeft = 0;
	perFrame = 0;
	// What a fresh ship can hold: 30 a frame for 450 frames (2f0d:30df, 2f0d:30e5).
	reloadPerFrame = 30;
	reloadFrames = 450;
}

// FUN_2f0d_30ef. It can only be asked for once per engagement; standing down puts
// it back. Whatever the reserve has grown to is committed whole.
bool StarTrekEngine::engageEmergencyPower() {
	if (_emergencyPower.active != 0)
		return false;

	_emergencyPower.active = 1;
	_emergencyPower.framesLeft = _emergencyPower.reloadFrames;
	_emergencyPower.perFrame = _emergencyPower.reloadPerFrame;
	return true;
}

// The DOS build's chapter handlers drop the one ship they spawned, guarded on its
// type (3c13:03ea, 3cb2:057a).
void StarTrekEngine::removeBridgeShips() {
	for (int i = 0; i < _bridgeShipCount; i++) {
		// A ship that broke off has already removed itself from the list.
		if (_bridgeShipR3[i].objectType != kR3ObjectNone)
			delR3(&_bridgeShipR3[i]);
		_bridgeShipR3[i].objectType = kR3ObjectNone;
	}
	_bridgeShipCount = 0;
}

// Seeds and classes of the twenty systems' planets, in the order of the Planet
// enum, from FUN_3383_0008.
static const struct {
	int16 seed, planetClass;
} bridgePlanetSurfaces[] = {
	{ 0x1c5,  6 },	//  0 Centurius
	{ 0x125, 10 },	//  1 Cameron's Star
	{ 0x205, 11 },	//  2 Ark 7
	{ 0x13e, 12 },	//  3 Harlequin
	{ 0x39c, 18 },	//  4 Harrapa
	{ 0x155,  7 },	//  5 Elasi Prime
	{ 0x358,  8 },	//  6 Digifal
	{ 0x087,  0 },	//  7 Strahkeer
	{ 0x188, 14 },	//  8 Hrakkour
	{ 0x283, 13 },	//  9 Tri-Rho Nautica
	{ 0x340, 12 },	// 10 Shiva Omicron
	{ 0x155, 11 },	// 11 Alpha Proxima
	{ 0x347, 10 },	// 12 Omega Maelstrom
	{ 0x3a4,  7 },	// 13 Argos IV
	{ 0x285, 14 },	// 14 Beta Myamid
	{ 0x0ea, 15 },	// 15 Sirius
	{ 0x155, 16 },	// 16 Sigma Zhukova
	{ 0x373, 17 },	// 17 Castor
	{ 0x2f0,  9 },	// 18 Pollux
	{ 0x0ea,  9 },	// 19 Christgen
};

// There is one planet, listed for as long as the bridge is up and drawn whenever
// it is in view. The DOS build creates it at startup (FUN_2d4b_0c65) and only ever
// changes its surface.
void StarTrekEngine::addBridgePlanet() {
	_bridgePlanetR3 = R3();
	_bridgePlanetR3.matrix = initMatrix();
	_bridgePlanetR3.pos = Point3(0, 0, 15300);
	_bridgePlanetR3.objectType = kR3ObjectPlanet;
	_bridgePlanetR3.planetRadius = 500;
	_bridgePlanetR3.boundRadius = _bridgePlanetR3.planetRadius * 11;
	_bridgePlanetSpin = 0;
	addR3(&_bridgePlanetR3);

	// Only before a course is set is there no system to draw; anywhere else, named
	// or not, chooseBridgePlanetSurface() picks the right one.
	if (_currentPlanet == kPlanetNone)
		setBridgePlanetSurface(0x2ca, 10);
	else
		chooseBridgePlanetSurface(_currentPlanet);
}

// The surface half of FUN_2d4b_0d7c (2d4b:0de1 the seed, 2d4b:0deb the class).
void StarTrekEngine::setBridgePlanetSurface(int16 seed, int16 planetClass) {
	_bridgePlanetR3.planetSeed = seed;
	_bridgePlanetR3.planetClass = planetClass;
}

// A system's planet always looks the same (FUN_3383_0008); anywhere else one is
// drawn at random from the frame counter (FUN_2d4b_0d14).
void StarTrekEngine::chooseBridgePlanetSurface(int planet) {
	if (planet >= 0 && planet < ARRAYSIZE(bridgePlanetSurfaces)) {
		setBridgePlanetSurface(bridgePlanetSurfaces[planet].seed, bridgePlanetSurfaces[planet].planetClass);
		return;
	}

	_planetRandom.setSeed(_frameIndex);
	int16 seed = (int16)_planetRandom.getRandomNumber(999);
	int16 planetClass = (int16)(_planetRandom.getRandomNumber(15) + 6);
	setBridgePlanetSurface(seed, planetClass);
}

// 11dc:1e32 pushes the 4 to FUN_2407_09f4. Rebuilding the matrix from the count
// rather than multiplying it up each tick is what the DOS build's periodic
// re-orthonormalisation amounts to.
void StarTrekEngine::spinBridgePlanet() {
	_bridgePlanetSpin = (_bridgePlanetSpin + 4) & (FULL_TURN - 1);
	_bridgePlanetR3.matrix = initSpeedMatrixForXZMovement(Angle(r3Radians(_bridgePlanetSpin)), initMatrix());
}

// FUN_11dc_0ab2: the crew come off in FUN_1000_1190, then the console sprites.
void StarTrekEngine::removeBridgeActors() {
	for (int i = 0; i < ARRAYSIZE(bridgeActorsAndMenus); ++i)
		removeActorFromScreen(bridgeActorsAndMenus[i].id);

	if (_gfx->hasSprite(&_tacticalScopeSprite))
		_gfx->delSprite(&_tacticalScopeSprite);
	if (_gfx->hasSprite(&_bridgeScannerSprite))
		_gfx->delSprite(&_bridgeScannerSprite);
}

// FUN_11dc_13e4. The light is part of the console, so it stands still while the
// starfield has the whole screen (11dc:13ea), and it steps every fourth frame.
void StarTrekEngine::advanceBridgeScannerLight() {
	if (_bridgeFullScreen || (_frameIndex & 3) != 0)
		return;

	int16 x = BRIDGE_SCANNER_X + _bridgeScannerStep * BRIDGE_SCANNER_PITCH;
	_bridgeScannerStep = (_bridgeScannerStep + 1) % BRIDGE_SCANNER_STEPS;
	_bridgeScannerSprite.setXYAndPriority(x, BRIDGE_SCANNER_Y, 2);
}

// The viewscreen's own corners, as pushed at 11dc:08fc, 11dc:08fa, 11dc:08f7 and
// 11dc:08f5. All four are inclusive, which puts the projection centre at
// (72 + 247) / 2 = 159 (1972:003a). FUN_11dc_08e6 takes the half angle from
// whatever magnification is set (11dc:08f0).
void StarTrekEngine::initBridgeViewscreenStarfield() {
	initStarfield(72, 30, 247, 102, HALF_TURN / _starfieldMagnification);
}

// Put the bridge back after a full screen starfield has been up: the viewport has
// to be restored along with the art, or the starfield keeps the full screen rect.
// FUN_11dc_08e6, which 11dc:2732 calls on the way out of that view.
void StarTrekEngine::restoreBridgeScreen() {
	// Giving up the whole screen puts the viewscreen's own magnification back
	// (11dc:2727), whatever the player had set.
	_starfieldMagnification = BRIDGE_VIEW_MAGNIFICATION;
	initBridgeViewscreenStarfield();
	_gfx->setBackgroundImage("bridge");
	_gfx->loadPri("bridge");
	_gfx->copyBackgroundScreen();
	loadBridgeActors();
	_gfx->addSprite(&_tacticalScopeSprite);
	_gfx->addSprite(&_bridgeScannerSprite);
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
}

// FUN_11dc_26ed enters this view and FUN_11dc_2717 leaves it: the crew and
// consoles come off and the viewscreen takes the whole display but for its
// leftmost column and top row.
void StarTrekEngine::initFullScreenStarfield() {
	// Taking the whole screen forces its own magnification (11dc:26fd).
	_starfieldMagnification = FULL_SCREEN_VIEW_MAGNIFICATION;
	initFullScreenViewStarfield();
}

// The whole display but for its leftmost column and top row, as FUN_11dc_086d
// builds it, again at whatever magnification is set (11dc:0877).
void StarTrekEngine::initFullScreenViewStarfield() {
	initStarfield(2, 2, 319, 199, HALF_TURN / _starfieldMagnification);
}

// The ',' and '.' keys, which share every instruction but the limit and the
// direction (11dc:19e2 and 11dc:1a0f fall into the common tail at 11dc:1a39).
void StarTrekEngine::setStarfieldMagnification(int step) {
	// At the limit the key does nothing at all, not even speak (11dc:19e7,
	// 11dc:1a14).
	int16 wanted = CLIP<int16>(_starfieldMagnification + step, MIN_VIEW_MAGNIFICATION, MAX_VIEW_MAGNIFICATION);
	if (wanted == _starfieldMagnification)
		return;
	_starfieldMagnification = wanted;

	// The helm reports the new level before the viewport is rebuilt (11dc:1a47
	// formats the message and 11dc:1a60 speaks it, 11dc:1a85 rebuilds), counting
	// from one where the divisor counts from four (11dc:1a3c subtracts three).
	showTextboxBridge(kBridgeTalkerSulu,
	                  Common::String::format("Magnification %d", _starfieldMagnification - MIN_VIEW_MAGNIFICATION + 1));

	// Only the camera distance changes; whichever rect is up keeps its corners
	// (11dc:1a72 for the full screen, 11dc:1a90 for the viewscreen).
	if (_bridgeFullScreen)
		initFullScreenViewStarfield();
	else
		initBridgeViewscreenStarfield();
}

// One setter for the pair FUN_11dc_26ed and FUN_11dc_2717, each of which tests the
// flag it sets (11dc:26f3, 11dc:271d).
void StarTrekEngine::setBridgeFullScreen(bool fullScreen) {
	if (_bridgeFullScreen == fullScreen)
		return;
	_bridgeFullScreen = fullScreen;

	if (fullScreen) {
		removeBridgeActors();
		// The starfield leaves the leftmost column and top row unpainted; clear the
		// bridge first or it shows through as a border.
		_gfx->clearScreenAndPriBuffer();
		initFullScreenStarfield();
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
	} else {
		restoreBridgeScreen();
	}

	setBridgeControlMode(_mouseControllingShip);
}

// The silhouettes and overlays are held per ship class, under these names. The
// original keeps the same four pointers at DS:0x014e, indexed by R3::shapeId.
static const char *const r3AnalysisPrefixes[] = {
	"ent",	// Enterprise
	"klg",	// Klingon
	"ori",	// Orion
	"rom"	// Romulan
};

// FUN_11dc_1166, with FUN_11dc_11e5's recolor folded in as the shade argument.
// Each bitmap carries its own position and color zero is transparent, so the pieces
// stack. A non-zero shade repaints the whole piece, used for shield facings.
void StarTrekEngine::drawAnalysisBitmap(const Common::String &filename, byte shade) {
	Common::MemoryReadStreamEndian *stream = _resource->loadFile(filename, 0, false);
	if (stream == nullptr)
		return;

	Bitmap *bitmap = new Bitmap(stream);
	if (shade != 0) {
		int count = bitmap->width * bitmap->height;
		for (int i = 0; i < count; i++) {
			if (bitmap->pixels[i] != 0)
				bitmap->pixels[i] = shade;
		}
	}

	// A bitmap stores its position as a negative offset, so negate to get it back.
	int16 left = -bitmap->xoffset;
	int16 top = -bitmap->yoffset;
	Common::Rect rect(left, top, left + bitmap->width, top + bitmap->height);
	Common::Rect drawRect = Common::Rect(SCREEN_WIDTH, SCREEN_HEIGHT).findIntersectingRect(rect);
	if (!drawRect.isEmpty())
		_gfx->drawBitmapToBackground(rect, drawRect, bitmap);
	delete bitmap;
}

// The DOS build leaves the consoles as sprites and forces those to refresh instead
// (11dc:0f4b); its own panel rects, at DS:0x010c and DS:0x0114, are 0,66-61,107 and
// 257,68-319,108, which these cover. Common::Rect has a constructor and ScummVM
// builds with -Wglobal-constructors, so the panels are kept as plain left, top,
// right, bottom and made into rects on use.
static const int16 analysisPanelRects[][4] = {
	{ 0, 30, 66, 110 },
	{ 254, 0, 320, 110 }
};

static Common::Rect analysisPanelRect(int i) {
	const int16 *r = analysisPanelRects[i];
	return Common::Rect(r[0], r[1], r[2], r[3]);
}

// Copy the bridge art behind the condition panels, so each redraw starts clean.
// No counterpart in the DOS build: FUN_11dc_0f0c only flags the console sprites
// for refresh (11dc:0f4b).
void StarTrekEngine::captureAnalysisPanels() {
	const byte *pixels = _gfx->getBackgroundPixels();
	if (pixels == nullptr)
		return;

	if (_analysisPanelBackup == nullptr) {
		int total = 0;
		for (int i = 0; i < ARRAYSIZE(analysisPanelRects); i++)
			total += analysisPanelRect(i).width() * analysisPanelRect(i).height();
		_analysisPanelBackup = new byte[total];
	}

	byte *dest = _analysisPanelBackup;
	for (int i = 0; i < ARRAYSIZE(analysisPanelRects); i++) {
		const Common::Rect r = analysisPanelRect(i);
		for (int y = r.top; y < r.bottom; y++) {
			memcpy(dest, pixels + y * SCREEN_WIDTH + r.left, r.width());
			dest += r.width();
		}
	}
}

// The other half of captureAnalysisPanels(), and has no counterpart either.
void StarTrekEngine::restoreAnalysisPanels() {
	if (_analysisPanelBackup == nullptr)
		return;

	byte *pixels = _gfx->getBackgroundPixels();
	if (pixels == nullptr)
		return;

	const byte *src = _analysisPanelBackup;
	for (int i = 0; i < ARRAYSIZE(analysisPanelRects); i++) {
		const Common::Rect r = analysisPanelRect(i);
		for (int y = r.top; y < r.bottom; y++) {
			memcpy(pixels + y * SCREEN_WIDTH + r.left, src, r.width());
			src += r.width();
		}
	}
}

// FUN_11dc_0f0c. Plan and side outlines, a damage graphic over any system below
// three quarters charge, and the six shield facings shaded by remaining charge.
// Target analysis selects the enemy; otherwise the Enterprise is shown.
void StarTrekEngine::drawTargetAnalysis(R3 *ship) {
	if (_bridgeFullScreen || ship == nullptr)
		return;
	if (ship->shapeId < 0 || ship->shapeId >= ARRAYSIZE(r3AnalysisPrefixes))
		return;

	restoreAnalysisPanels();

	const char *prefix = r3AnalysisPrefixes[ship->shapeId];

	drawAnalysisBitmap(Common::String::format("t%s.bmp", prefix));
	drawAnalysisBitmap(Common::String::format("s%s.bmp", prefix));

	for (int i = 0; i < kR3NumSystems; i++) {
		const R3System &system = ship->systems[i];
		if (system.charge * 4 < system.maxCharge * 3) {
			drawAnalysisBitmap(Common::String::format("t%s%02d.bmp", prefix, i));
			drawAnalysisBitmap(Common::String::format("s%s%02d.bmp", prefix, i));
		}
	}

	for (int i = 0; i < NUM_R3_SIDES; i++) {
		const R3System &shield = ship->shields[i];
		// A facing is shaded by how much charge it has lost: eight shades from 0xb0
		// over the whole range (11dc:10c8, 11dc:10d4, 11dc:10e6). With the shields
		// down every facing takes 0xb7 instead (11dc:10fb).
		byte shade = 0xb7;
		if (ship->shieldsUp != 0)
			shade = (byte)(0xb0 + ((shield.maxCharge - shield.charge) * 8) / (shield.maxCharge + 1));
		drawAnalysisBitmap(Common::String::format("%sshd%02d.bmp", prefix, i), shade);
	}

	// Nothing covers the panels, so the compositor never refreshes them; push
	// them to the screen as the DOS build forces the console sprites.
	for (int i = 0; i < ARRAYSIZE(analysisPanelRects); i++) {
		const Common::Rect r = analysisPanelRect(i);
		_gfx->copyBackgroundScreenRect(r);
	}
}

void StarTrekEngine::loadBridgeActors() {
	for (int i = 0; i < ARRAYSIZE(bridgeActorsAndMenus); ++i) {
		BridgeActorAndMenu a = bridgeActorsAndMenus[i];
		loadActorAnim(a.id, a.anim, 0, 0, 1.0);
	}
}

// The cursor selection at the tail of FUN_11dc_033a: 11dc:0376 chooses between
// "cursor" and "entcur", and 11dc:03a1 is the one place that names "pushbtn".
// The two-parameter FUN_2f0d_315a repeats the same choice after writing both
// requests into the Enterprise, but leaves the cursor alone entirely while the
// ship is not being flown (2f0d:3173).
void StarTrekEngine::setBridgeMouseCursor() {
	if (!_mouseControllingShip) {
		_gfx->replaceMouseBitmap("pushbtn");
		return;
	}

	// Flying the ship. The cursor shows which job the helm is doing: flying while
	// the weapons are cold, aiming once they are armed.
	_gfx->replaceMouseBitmap(_enterpriseR3.weaponsRequested == 0 ? "entcur" : "cursor");
}

// Where the cursor keys put the cursor: one spot per station, from DS:0x0126
// (11dc:0202). The captain and Uhura sit below the others, so the rows split at
// y 149, which the DOS build tests as 0x95 at 11dc:01e2, 11dc:0240 and 11dc:0298.
static const Common::Point bridgeStationSpots[] = {
	Common::Point( 62, 121),	// Scotty
	Common::Point(125, 132),	// Sulu
	Common::Point(160, 166),	// Kirk
	Common::Point(199, 131),	// Chekov
	Common::Point(283, 127),	// Spock
	Common::Point(291, 176)		// Uhura
};

// Left and right step along the cursor's row and wrap; up selects the upper row and
// down the lower, wrapping rightward if the cursor is already there; the corner keys
// do both. FUN_11dc_01ae in the DOS build.
void StarTrekEngine::moveBridgeCursorToStation(int dx, int dy) {
	Common::Point at = _gfx->getMousePos();
	bool upperRow = at.y < 149;

	if (dy == 0)
		dy = upperRow ? -1 : 1;

	int best = 0x7fff;
	int chosen = 0;
	for (int i = ARRAYSIZE(bridgeStationSpots) - 1; i >= 0; i--) {
		int ahead = bridgeStationSpots[i].x - at.x;
		if (dx < 0)
			ahead = -ahead;
		if (ahead < 1) {
			if (dx == 0 && dy != 0 && upperRow != (dy == -1))
				ahead = -ahead;
			else
				ahead += SCREEN_WIDTH;
		}
		bool onRow = (bridgeStationSpots[i].y < 149) == (dy == -1);
		if (onRow && ahead < best) {
			best = ahead;
			chosen = i;
		}
	}

	_gfx->warpMouse(bridgeStationSpots[chosen].x, bridgeStationSpots[chosen].y);
}

// The scan-code switch at 11dc:06c1, guarded on the control mode at 11dc:06b7; its
// default arm hands the event on to FUN_11dc_1795.
bool StarTrekEngine::handleBridgeCursorKey(Common::KeyCode key) {
	switch (key) {
	case Common::KEYCODE_RETURN:
	case Common::KEYCODE_KP_ENTER:
	case Common::KEYCODE_F1:
		bridgeLeftClick();
		break;
	case Common::KEYCODE_KP8:
	case Common::KEYCODE_UP:
		moveBridgeCursorToStation(0, -1);
		break;
	case Common::KEYCODE_KP2:
	case Common::KEYCODE_DOWN:
		moveBridgeCursorToStation(0, 1);
		break;
	case Common::KEYCODE_KP4:
	case Common::KEYCODE_LEFT:
		moveBridgeCursorToStation(-1, 0);
		break;
	case Common::KEYCODE_KP6:
	case Common::KEYCODE_RIGHT:
		moveBridgeCursorToStation(1, 0);
		break;
	case Common::KEYCODE_KP7:
	case Common::KEYCODE_HOME:
		moveBridgeCursorToStation(-1, -1);
		break;
	case Common::KEYCODE_KP1:
	case Common::KEYCODE_END:
		moveBridgeCursorToStation(-1, 1);
		break;
	case Common::KEYCODE_KP9:
	case Common::KEYCODE_PAGEUP:
		moveBridgeCursorToStation(1, -1);
		break;
	case Common::KEYCODE_KP3:
	case Common::KEYCODE_PAGEDOWN:
		moveBridgeCursorToStation(1, 1);
		break;
	default:
		return false;
	}
	return true;
}

// The cursor stays below the viewscreen while the stations are worked, at the full
// width of the screen, and inside it while flying, as FUN_11dc_1b92 keeps it in the
// original.
void StarTrekEngine::confineBridgeCursor() {
	Common::Point at = _gfx->getMousePos();
	Common::Point to = at;

	if (!_mouseControllingShip) {
		// The full screen starfield reaches the last row, so the floor below it has
		// to be clamped back onto the screen.
		int16 floor = MIN<int16>(_starfieldRect.bottom + 4, SCREEN_HEIGHT - 1);
		if (to.y < floor)
			to.y = floor;
	} else {
		to.x = CLIP<int16>(to.x, _starfieldRect.left, _starfieldRect.right - 1);
		to.y = CLIP<int16>(to.y, _starfieldRect.top, _starfieldRect.bottom - 1);
	}

	if (to != at)
		_gfx->warpMouse(to.x, to.y);
}

// FUN_11dc_033a in the DOS build. Also parks the cursor where the mode expects it:
// a fixed 160,166 for the stations (11dc:03d8 and 11dc:03f7), the middle of the
// viewscreen rect for flying (11dc:03f2 halves its top plus bottom).
void StarTrekEngine::setBridgeControlMode(bool controllingShip) {
	_mouseControllingShip = controllingShip;
	_keyboardControlsMouse = controllingShip;
	setBridgeMouseCursor();
	_gfx->warpMouse(SCREEN_WIDTH / 2,
	                controllingShip ? (_starfieldRect.top + _starfieldRect.bottom) / 2 : 166);
}

void StarTrekEngine::showTextboxBridge(int talker, int textId) {
	showTextboxBridge(talker, _resource->getLoadedText(textId));
}

void StarTrekEngine::showTextboxBridge(int talker, Common::String text) {
	switch (talker) {
	case kBridgeTalkerKirk:
		showTextbox("Captain Kirk", text, 160, 130, 176, 0);
		break;
	case kBridgeTalkerSpock:
		showTextbox("Mr. Spock", text, 294, 106, 44, 0);
		break;
	case kBridgeTalkerSulu:
		showTextbox("Mr. Sulu", text, 122, 116, 176, 0);
		break;
	case kBridgeTalkerChekov:
		showTextbox("Mr. Chekov", text, 196, 116, 176, 0);
		break;
	case kBridgeTalkerUhura:
		showTextbox("Lieutenant Uhura", text, 298, 150, 161, 0);
		break;
	case kBridgeTalkerScotty:
		showTextbox("Mr. Scott", text, 64, 100, 161, 0);
		break;
	case kBridgeTalkerMcCoy:
		showTextbox("Dr. McCoy", text, 160, 100, 44, 0);
		break;
	case kBridgeTalkerCaptainsLog:
		showTextbox("Captain's Log", text, 160, 130, 176, 0);
		break;
	case kBridgeTalkerElasiCaptain:
		showTextbox("Elasi Captain", text, 160, 190, 44, 0);
		break;
	case kBridgeTalkerElasiCereth:
		showTextbox("Elasi Cereth", text, 160, 190, 44, 0);
		break;
	case kBridgeTalkerAutobeacon:
		showTextbox("Autobeacon", text, 160, 130, 161, 0);
		break;
	case kBridgeTalkerHarryMuddsVoice:
		showTextbox("Voice", text, 160, 130, 44, 0);
		break;
	case kBridgeTalkerHarryMudd:
		showTextbox("Harry Mudd", text, 160, 190, 44, 0);
		break;
	case kBridgeTalkerTaraz:
		showTextbox("Taraz", text, 160, 190, 44, 0);
		break;
	case kBridgeTalkerAdmiralKenka:
		showTextbox("Admiral Kenka", text, 160, 190, 44, 0);
		break;
	case kBridgeTalkerKallarax:
		showTextbox("KALLARAX", text, 160, 190, 44, 0);
		break;
	}
}

// Runs the bridge tick without input for a number of ticks, as the main loop
// does while a sequence handler counts frames (11dc:057e).
void StarTrekEngine::waitBridgeTicks(int ticks) {
	for (int i = 0; i < ticks; i++) {
		updateActorAnimations();
		updateEnterprise();
		spinBridgePlanet();
		updateStarfieldAndShips(rollViewscreenStatic());
		if (!_bridgeFullScreen)
			drawTacticalScope();
		advanceBridgeScannerLight();

		TrekEvent event;
		do {
			if (!popNextEvent(&event))
				break;
		} while (event.type != TREKEVENT_TICK);

		renderBanBelowSprites();
		_gfx->drawAllSprites(false);
		renderBanAboveSprites();
		_gfx->updateScreen();

		// The fade and the looping music run off the tick, so a wait that skipped
		// them would hold a fade-in frozen for its whole length.
		_sound->checkLoopMusic();
		_roomFrameCounter++;
		if (_roomFrameCounter >= 2)
			_gfx->incPaletteFadeLevel();
		_frameIndex++;
	}
}

void StarTrekEngine::playBridgeSequence(int sequenceId) {
	const char *lowerShieldsText = "#BRID\\B_336#Lowering shields and disarming weapons.";

	switch (sequenceId) {
	case kSeqStartMissionDemon: // Chapter 1: Demon world (demon)
		_targetPlanet = kPlanetPollux;	// We set it earlier for uniformity
		_missionName = _missionToLoad = "DEMON";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridgew");
		standDownEnterprise();	// 3c13:0041
		showMissionStartEnterpriseFlyby("DEM0\\FLYBY", "demon");
		showTextboxBridge(kBridgeTalkerCaptainsLog, 0);
		// The log has a tick case of its own at 151 (3c13:0142); the two crew lines
		// and the drill share the one at 165 (3c13:0152).
		waitBridgeTicks(14);
		showTextboxBridge(kBridgeTalkerUhura, 1);
		showTextboxBridge(kBridgeTalkerSpock, 2);

		// The battle drill proper. An opposing ship goes on the viewscreen and the
		// sequence waits there until the crew has seen it off. The ship goes up at
		// 3c13:00f8, ahead of the music and the red alert at 3c13:011a.
		startBattle("enterpri");
		_battle.endSequence = kSeqEndMockBattle;
		// FUN_3c13_0181 ends the drill when either ship reaches half hull.
		_battle.endsOnOwnDamage = true;

		_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3c13:0116
		_sound->playSoundEffectIndex(kSfxRedAlert);
		break;
	case kSeqEndMockBattle:
		if (!_battle.lost) {
			_sound->playMidiMusicTracks(MIDITRACK_3);
			showTextboxBridge(kBridgeTalkerSpock, 4);
			showTextboxBridge(kBridgeTalkerUhura, 5);
		} else {
			// The Enterprise reached half hull first.
			// Track 4 in the DOS build; the name this slot carries in the enum is a
			// guess made elsewhere in the engine, not what it plays here.
			_sound->playMidiMusicTracks((MidiTracks)4);
			showTextboxBridge(kBridgeTalkerSpock, 6);
			showTextboxBridge(kBridgeTalkerScotty, 7);
			showTextboxBridge(kBridgeTalkerKirk, 8);
			showTextboxBridge(kBridgeTalkerUhura, 9);
		}
		// Either way the drill ends the same: the ship stands down and is put
		// right, it having been a simulation (FUN_3c13_0181).
		standDownEnterprise();
		showTextboxBridge(kBridgeTalkerSulu, lowerShieldsText);
		_battle.lost = false;

		_bridgeSequenceToLoad = kSeqShowDebriefDemon;
		break;
	case kSeqShowDebriefDemon:
		// FUN_2f0d_315a(0, 0) when Sulu's line finishes (3c13:03db); standing down
		// already zeroed both requests, so only the cursor is left to refresh.
		setBridgeMouseCursor();
		// FUN_3c13_03b1 fires 20 ticks after Sulu's line (3c13:02d4 zeroes the counter):
		// the hail, Uhura, then Kirk, whose mode 1 queues the Admiral (3c13:04ad).
		waitBridgeTicks(20);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 13);	// Message coming in from Starfleet.
		showTextboxBridge(kBridgeTalkerKirk, 14);	// On screen, Lieutenant.
		showBridgeScreenTalkerWithMessage(12, "Admiral", "woman");
		break;
	case kSeqArrivedAtPolluxV:
		showTextboxBridge(kBridgeTalkerSpock, 15); // We have arrived at Pollux V
		_hailedTarget = false;
		// In the original, this is actually a handler for Spock, Uhura and Chekov.
		// We moved their actions in separate functions instead.
		break;
	case kSeqEndMissionDemon:
		_resource->setTxtFileName("DEMON");
		loadActorAnim(1, ACTOR_STANDING_SPOCK, 0, 0, 1.0);
		loadActorAnim(2, ACTOR_STANDING_MCCOY, 0, 0, 1.0);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 23); // Message from Starfleet
		showTextboxBridge(kBridgeTalkerKirk, 24);
		showMissionPerformance(_awayMission.demon.missionScore, 0x24, 29, 0);
		showTextboxBridge(kBridgeTalkerMcCoy, 25);
		showTextboxBridge(kBridgeTalkerKirk, 26);
		showTextboxBridge(kBridgeTalkerSpock, 27);
		showTextboxBridge(kBridgeTalkerMcCoy, 28);
		loadActorAnim(1, ACTOR_SITTING_SPOCK, 0, 0, 1.0);
		removeActorFromScreen(2);
		// The ship leaves orbit quietly before the next chapter (3c13:094c).
		orbitPlanet(false, false);
		_bridgeSequenceToLoad = kSeqStartMissionTug;
		break;
	case kSeqStartMissionTug: // Chapter 2: Hijacked (tug)
		_targetPlanet = kPlanetBetaMyamid;
		_missionName = _missionToLoad = "TUG";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridge");
		standDownEnterprise();	// 3cb2:0096
		showMissionStartEnterpriseFlyby("TUG0\\FLYBY", "hijacked");
		_sound->playMidiMusicTracks(MIDITRACK_0);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 0);
		showTextboxBridge(kBridgeTalkerKirk, 1);
		showBridgeScreenTalkerWithMessage(2, "Admiral", "woman");
		showTextboxBridge(kBridgeTalkerChekov, 3);
		break;
	case kSeqStartElasiPirateBattle:
		showTextboxBridge(kBridgeTalkerSpock, 6);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 7);
		showTextboxBridge(kBridgeTalkerKirk, 8);
		showBridgeScreenTalkerWithMessage(9, "Elasi Captain", "pira", false);
		showTextboxBridge(kBridgeTalkerKirk, 10);
		showTextboxBridge(kBridgeTalkerElasiCaptain, 11);
		removeActorFromScreen(_currentScreenTalker);
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
		_sound->playSoundEffectIndex(kSfxRedAlert);
		_enterpriseState.underAttack = true;
		// The battle track loops, so it comes back when it ends (3cb2:03a0).
		_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);
		startBattle("orion"); // Elasi Pirate battle
		_battle.endSequence = kSeqAfterElasiPirateBattle;
		break;
	case kSeqAfterElasiPirateBattle:
		_sound->playMidiMusicTracks(MIDITRACK_3);
		showTextboxBridge(kBridgeTalkerChekov, 14);	// Captain they are fleeing!
		showTextboxBridge(kBridgeTalkerSpock, 15);	// The enemy ship's initial intercept course...
		_bridgeSequenceToLoad = kSeqArrivedAtBetaMyamid;
		break;
	case kSeqArrivedAtBetaMyamid:
		// In the original, this is actually a handler for Spock, Uhura and Chekov.
		// We moved their actions in separate functions instead.
		break;
	case kSeqApproachedTheMasada:
		// Spock waits sixteen ticks after the shot before speaking (3cb2:059f zeroes
		// the counter, 3cb2:06ca picks the line off 0x10).
		waitBridgeTicks(16);
		showTextboxBridge(kBridgeTalkerSpock, 20); // There she is, Captain. She does not appear to be seriously damaged
		_hailedTarget = false;
		_beamDownAllowed = false;
		break;
	case kSeqEndMissionTug:
		_resource->setTxtFileName("TUG");
		loadActorAnim(1, ACTOR_STANDING_SPOCK, 0, 0, 1.0); // Standing Spock
		loadActorAnim(2, ACTOR_STANDING_MCCOY, 0, 0, 1.0); // Standing McCoy
		if (_missionEndFlag == 0) {
			// Good ending
			_sound->playSoundEffectIndex(kSfxHailing);
			showTextboxBridge(kBridgeTalkerUhura, 29);
			showTextboxBridge(kBridgeTalkerKirk, 30);
			showMissionPerformance(_awayMission.tug.missionScore, _awayMission.tug.missionScoreMax, 31, 1);
			showTextboxBridge(kBridgeTalkerMcCoy, 32); // Trying to hold a Federation starship captive. Can you believe it?
			showTextboxBridge(kBridgeTalkerSpock, 33); // Since we just witnessed that very event, Doctor, I'm surprised you ask.
			showTextboxBridge(kBridgeTalkerMcCoy, 34);
			showTextboxBridge(kBridgeTalkerKirk, 35);
			showTextboxBridge(kBridgeTalkerSpock, 36);
			showTextboxBridge(kBridgeTalkerKirk, 37);
		} else if (_missionEndFlag == 1) {
			// Bad ending 1 (0 score): the Masada got destroyed, everyone died
			_sound->playSoundEffectIndex(kSfxHailing);
			showTextboxBridge(kBridgeTalkerUhura, 39);
			showTextboxBridge(kBridgeTalkerKirk, 40);
			showMissionPerformance(0, 0, 41, 1);
		} else if (_missionEndFlag == 2) {
			// Bad ending 2 (0 score): bad handling of the situation, some prisoners died
			_sound->playSoundEffectIndex(kSfxHailing);
			showTextboxBridge(kBridgeTalkerUhura, 42);
			showMissionPerformance(0, 0, 43, 1);
		}
		loadActorAnim(1, ACTOR_SITTING_SPOCK, 0, 0, 1.0);
		removeActorFromScreen(2);
		_bridgeSequenceToLoad = kSeqStartMissionLove;
		break;
	case kSeqStartMissionLove:	// Chapter 3: Love's Labor Jeopardized (love)
		_targetPlanet = kPlanetArk7;	// We set it earlier for uniformity
		_missionName = _missionToLoad = "LOVE";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridge");
		standDownEnterprise();	// 3ddd:0045
		showMissionStartEnterpriseFlyby("LOV0\\FLYBY", "tlove");
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 0);
		showTextboxBridge(kBridgeTalkerKirk, 1);
		showBridgeScreenTalkerWithMessage(2, "Admiral", "woman");
		// Chapter 3 sets the flag and nothing else (3ddd:0165), leaving the pointer
		// and its position alone.
		_mouseControllingShip = true;
		break;
	case kSeqAfterLoveDebrief:
		// In the original, this is actually a handler for Spock, Uhura and Chekov.
		// We moved their actions in separate functions instead.
		break;
	case kSeqStartRomulanBattle:
		showTextboxBridge(kBridgeTalkerSpock, "#BRID\\B_160#Romulan ship decloaking, Captain.");
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 6);	// Message from the Romulan ship, Sir
		showBridgeScreenTalkerWithMessage(9, "Romulan Captain", "romula");
		showTextboxBridge(kBridgeTalkerSpock, 10);
		_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3ddd:051e
		_enterpriseState.underAttack = true;
		startBattle("romulan");
		_battle.endSequence = kSeqAfterRomulanBattle;
		break;
	case kSeqAfterRomulanBattle:
		removeBridgeShips();
		_enterpriseState.underAttack = false;
		showTextboxBridge(kBridgeTalkerSpock, 11);	// They activated a self-destruct device...
		showTextboxBridge(kBridgeTalkerSulu, 12);	// Resuming course to ARK7, Captain
		orbitPlanetSequence(kR3BillboardArk7);
		_bridgeSequenceToLoad = kSeqArrivedAtArk7;
		break;
	case kSeqArrivedAtArk7:
		_hailedTarget = false;
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 17);
		showTextboxBridge(kBridgeTalkerAutobeacon, 16);
		break;
	case kSeqEndMissionLove:
		_resource->setTxtFileName("LOVE");
		loadActorAnim(1, ACTOR_STANDING_SPOCK, 0, 0, 1.0); // Standing Spock
		loadActorAnim(2, ACTOR_STANDING_MCCOY, 0, 0, 1.0); // Standing McCoy
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 18);
		showTextboxBridge(kBridgeTalkerKirk, 19);
		showMissionPerformance(_awayMission.love.missionScore, 0x2c, 26, 2);
		showTextboxBridge(kBridgeTalkerKirk, 20);
		showTextboxBridge(kBridgeTalkerMcCoy, 21);
		showTextboxBridge(kBridgeTalkerKirk, 22);
		showTextboxBridge(kBridgeTalkerMcCoy, 23);
		showTextboxBridge(kBridgeTalkerScotty, 24);
		showTextboxBridge(kBridgeTalkerKirk, 25);
		loadActorAnim(1, ACTOR_SITTING_SPOCK, 0, 0, 1.0);
		removeActorFromScreen(2);
		_bridgeSequenceToLoad = kSeqStartMissionMudd;
		break;
	case kSeqStartMissionMudd: // Chapter 4: Another Fine Mess (mudd)
		_targetPlanet = kPlanetHarlequin;	// We set it earlier for uniformity
		_missionName = _missionToLoad = "MUDD";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridge");
		standDownEnterprise();	// 3e8d:0078
		showMissionStartEnterpriseFlyby("MUD0\\FLYBY", "another");
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 0);
		showTextboxBridge(kBridgeTalkerKirk, 1);
		showBridgeScreenTalkerWithMessage(2, "Admiral", "woman");
		setBridgeControlMode(true);	// 3e8d:0199 passes 1
		// Spock's planet arrival quote has been moved to kSeqFightElasiShipsAndContactMudd
		break;
	case kSeqFightElasiShipsAndContactMudd:
		showTextboxBridge(kBridgeTalkerSpock, 5);	// We have arrived at Harlequin
		showTextboxBridge(kBridgeTalkerSpock, 6);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 7);
		showBridgeScreenTalkerWithMessage(14, "Elasi Pirate", "pira");
		_enterpriseState.underAttack = true;
		_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3e8d:0547
		startBattle("orion");	// Pirate Ship 1
		startBattle("orion");	// Pirate Ship 2
		_battle.endSequence = kSeqAfterMuddElasiBattle;
		break;
	case kSeqAfterMuddElasiBattle:
		showTextboxBridge(kBridgeTalkerSpock, 8);	// The ion trail of the scout ship leads to the Harrapan system, Captain
		showTextboxBridge(kBridgeTalkerUhura, 9);
		showTextboxBridge(kBridgeTalkerKirk, 10);
		showTextboxBridge(kBridgeTalkerHarryMuddsVoice, 11);
		showTextboxBridge(kBridgeTalkerKirk, 12);
		showTextboxBridge(kBridgeTalkerUhura, 13);
		showBridgeScreenTalkerWithMessage(15, "Harry Mudd", "mudd", false);
		showTextboxBridge(kBridgeTalkerKirk, 16);
		showTextboxBridge(kBridgeTalkerHarryMudd, 17);
		removeActorFromScreen(_currentScreenTalker);
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
		showTextboxBridge(kBridgeTalkerSpock, 18);
		break;
	case kSeqEndMissionMudd:
		_resource->setTxtFileName("MUDD");
		loadActorAnim(1, ACTOR_STANDING_SPOCK, 0, 0, 1.0); // Standing Spock
		loadActorAnim(2, ACTOR_STANDING_MCCOY, 0, 0, 1.0); // Standing McCoy
		showMissionPerformance(_awayMission.mudd.missionScore, 0x1b, 35, 3);
		if (_missionEndFlag != 0) {
			// Obtained alien contraption
			showTextboxBridge(kBridgeTalkerScotty, 36);
			showTextboxBridge(kBridgeTalkerKirk, 37);
		} else {
			// Did not obtain alien contraption
			showTextboxBridge(kBridgeTalkerKirk, 38);
		}
		showTextboxBridge(kBridgeTalkerUhura, 41);
		showTextboxBridge(kBridgeTalkerKirk, 42);
		showTextboxBridge(kBridgeTalkerUhura, 43);
		showTextboxBridge(kBridgeTalkerKirk, 44);
		loadActorAnim(1, ACTOR_SITTING_SPOCK, 0, 0, 1.0);
		removeActorFromScreen(2);
		_bridgeSequenceToLoad = kSeqStartMissionFeather;
		break;
	case kSeqStartMissionFeather:
		_targetPlanet = kPlanetDigifal; // We set it earlier for uniformity
		_missionName = _missionToLoad = "FEATHER";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridgeb");
		standDownEnterprise();	// 3f59:0045
		showMissionStartEnterpriseFlyby("FEA0\\FLYBY", "feather");
		showTextboxBridge(kBridgeTalkerKirk, 5);	// Captain's log, Stardate 5097.3. Starfleet reports major military activity...
		break;
	case kSeqTarazArrives: {
		// Taraz arrives with his weapons stowed - the ship comes up like any other
		// and then loses both phaser banks and its port torpedoes (3f59:0172 spawns
		// it, 3f59:017a onwards clears the three hardpoints).
		startBattle("klingon");
		if (_bridgeShipCount > 0) {
			R3 *taraz = &_bridgeShipR3[_bridgeShipCount - 1];
			taraz->systems[kR3SystemPortPhasers].fitted = 0;
			taraz->systems[kR3SystemStarboardPhasers].fitted = 0;
			taraz->systems[kR3SystemPortTorpedoes].fitted = 0;
		}

		// He is on the viewscreen before a word is said (3f59:0192 rebuilds the
		// scope, 3f59:019a the analysis panels, 3f59:01a4 the viewscreen itself).
		drawTacticalScope();
		drawTargetAnalysis(&_enterpriseR3);
		updateStarfieldAndShips(false);
		_gfx->drawAllSprites();

		showTextboxBridge(kBridgeTalkerUhura, 6);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerKirk, 7);
		showBridgeScreenTalkerWithMessage(8, "Taraz", "klg1", false);

		// Kirk's replies are text ids in feather.txt: the first list at DS:0x1438
		// (3f59:0247) and the second at DS:0x1440 (3f59:0312). Only the middle reply
		// of the first three keeps him talking (3f59:0252 and 3f59:025b send the
		// other two to the same arm), and only the first of the two after that
		// leaves him at peace (3f59:031d).
		static const int16 firstReplies[] = { 0, 1, 2, -1 };
		static const int16 secondReplies[] = { 3, 4, -1 };
		bool refused = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)firstReplies, 160, 130, 176, true, false, false) != 1;
		if (!refused) {
			showTextboxBridge(kBridgeTalkerTaraz, 11);
			refused = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)secondReplies, 160, 130, 176, true, false, false) == 1;
		}

		if (!refused) {
			// He takes the offer and the viewscreen clears (3f59:032c).
			removeActorFromScreen(_currentScreenTalker);
			initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
			break;
		}

		showTextboxBridge(kBridgeTalkerTaraz, 9);
		removeActorFromScreen(_currentScreenTalker);
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
		_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3f59:028d
		_sound->playSoundEffectIndex(kSfxRedAlert);
		showTextboxBridge(kBridgeTalkerSpock, 10);
		provokeTaraz();
		break;
	}
	case kSeqEndMissionFeather: {
		_resource->setTxtFileName("FEATHER");
		_enterpriseState.underAttack = false;
		orbitPlanet(true, true);	// 3f59:04d4
		_gfx->fadeinScreen();
		showTextboxBridge(kBridgeTalkerUhura, 21);
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 22);
		showBridgeScreenTalkerWithMessage(23, "Admiral Kenka", "klg2", false);

		// Kirk's replies are text ids in feather.txt: the first set at DS:0x1446
		// (3f59:0648) and the second at DS:0x144e (3f59:06df). The first two of
		// either take the Admiral's terms and the third refuses them, and both
		// refusals reach the same place (3f59:065c and 3f59:06f3 both go to
		// 3f59:0870).
		static const int16 firstReplies[] = { 14, 15, 16, -1 };
		static const int16 secondReplies[] = { 17, 18, 19, -1 };
		int reply = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)firstReplies, 160, 130, 176, true, false, false);
		if (reply != 2) {
			showTextboxBridge(kBridgeTalkerAdmiralKenka, 24);
			showTextboxBridge(kBridgeTalkerKirk, 25);
			showTextboxBridge(kBridgeTalkerAdmiralKenka, 26);
			reply = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)secondReplies, 160, 130, 176, true, false, false);
		}
		if (reply == 2) {
			removeActorFromScreen(_currentScreenTalker);
			initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
			showTextboxBridge(kBridgeTalkerSulu, 34);
			_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3f59:0899
			_sound->playSoundEffectIndex(kSfxRedAlert);
			startBattle("K'LRTA");	// 3f59:08ae
			_battle.endSequence = kSeqAfterKlrtaBattle;
			break;
		}

		showTextboxBridge(kBridgeTalkerAdmiralKenka, 27);
		showTextboxBridge(kBridgeTalkerUhura, 28);
		showTextboxBridge(kBridgeTalkerKirk, 29);
		showTextboxBridge(kBridgeTalkerAdmiralKenka, 30);
		showBridgeScreenTalkerWithMessage(31, "Admiral", "woman");
		showTextboxBridge(kBridgeTalkerScotty, 32);
		showTextboxBridge(kBridgeTalkerKirk, 33);

		// The ship goes to warp for Hrakkour before the chapter's second half: the
		// starfield takes the whole screen (3f59:0801), the jump plays (3f59:080c) and
		// the bridge comes back on the new system (3f59:0836, 3f59:0848) with the
		// cursor on the helm (3f59:0840).
		_currentPlanet = _targetPlanet = kPlanetHrakkour;
		chooseBridgePlanetSurface(kPlanetHrakkour);
		_mouseControllingShip = false;
		_gfx->fadeoutScreen();
		playWarpAnimation();
		_gfx->fadeoutScreen();
		restoreBridgeScreen();
		setBridgeControlMode(true);
		_gfx->drawAllSprites();
		_gfx->fadeinScreen();

		_bridgeSequenceToLoad = kSeqStartMissionTrial;
		break;
	}
	case kSeqAfterKlrtaBattle:
		// FUN_3f59_0931, the handler the fight installs, spawns another Klingon
		// every time it is called (3f59:093a), and FUN_2f0d_0e49 only ever takes a
		// free slot (2f0d:0e5a), so the slots stay full.
		for (int i = _bridgeShipCount; i < ARRAYSIZE(_bridgeShipR3); i++)
			startBattle("klingon");
		_battle.endSequence = kSeqAfterKlrtaBattle;
		break;
	case kSeqStartMissionTrial:
		_currentPlanet = _targetPlanet = kPlanetHrakkour;
		_missionName = _missionToLoad = "TRIAL";
		_resource->setTxtFileName(_missionName);
		orbitPlanet(true, false);	// 3fed:0080
		showTextboxBridge(kBridgeTalkerKirk, 0);	// Captain's Log. We have come to the ruined Klingon planet of Hrakkour...
		// 3fed:00b1 queues a station action for the transporter, which the chapter's
		// own handler passes straight to the default one (3fed:0103).
		handleBridgeMenu(kBridgeKirkTransporter);
		break;
	case kSeqEndMissionTrial:
		// In the original, this was in the same function as the start. It's a separate function in our implementation
		_resource->setTxtFileName("TRIAL");
		orbitPlanet(false, false);	// 3fed:012b
		switch (_awayMission.trial.missionEndMethod) {
		case 0:
			// Bad ending, returned to enterprise in the middle of the trial
			_sound->playSoundEffectIndex(kSfxHailing);
			showTextboxBridge(kBridgeTalkerUhura, 1);
			// The DOS build heads this line "Vlict Kenka" (3fed:0252 pushes DS:0x40da).
			showBridgeScreenTalkerWithMessage(2, "Vlict Kenka", "klg2");
			showTextboxBridge(kBridgeTalkerUhura, 3);
			showTextboxBridge(kBridgeTalkerKirk, 4);
			break;
		case 1:
		case 2:
			// Bad ending, Queztecoatl died
			showTextboxBridge(kBridgeTalkerKirk, 5);
			showTextboxBridge(kBridgeTalkerSpock, 6);
			showTextboxBridge(kBridgeTalkerKirk, 7);
			showTextboxBridge(kBridgeTalkerSpock, 8);
			showTextboxBridge(kBridgeTalkerKirk, 9);
			break;
		case 3:
			// Bad ending, people died
			showTextboxBridge(kBridgeTalkerSulu, 10);
			showTextboxBridge(kBridgeTalkerKirk, 11);
			showTextboxBridge(kBridgeTalkerSpock, 12);
			showTextboxBridge(kBridgeTalkerKirk, 13);
			break;
		case 4: {
			// Good ending
			_sound->playSoundEffectIndex(kSfxHailing);
			showTextboxBridge(kBridgeTalkerUhura, 17);
			// 3fed:05a3 and 3fed:05f8 both push "KALLARAX" (DS:0x40f0, DS:0x40f9).
			showBridgeScreenTalkerWithMessage(18, "KALLARAX", "klg1", false);
			// Kirk's three replies are text ids in trial.txt, the list at DS:0x1456
			// (3fed:05c6). The first two part on good terms; the third insults
			// Kallarax, and 3fed:05da sends it to the handler at 3fed:066a.
			static const int16 replies[] = { 14, 15, 16, -1 };
			int reply = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)replies, 160, 130, 176, true, false, false);
			if (reply == 2) {
				showTextboxBridge(kBridgeTalkerKallarax, 22);
				removeActorFromScreen(_currentScreenTalker);
				initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
				_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);	// 3fed:0713
				_sound->playSoundEffectIndex(kSfxRedAlert);
				showTextboxBridge(kBridgeTalkerSpock, 23);
				startBattle("K'LRTA");	// 3fed:0748
				_battle.endSequence = kSeqAfterTrialKlrtaBattle;
				break;
			}
			showTextboxBridge(kBridgeTalkerKallarax, 19);
			removeActorFromScreen(_currentScreenTalker);
			initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
			showTextboxBridge(kBridgeTalkerUhura, 20);	// Quetzecoatl is safely aboard, Captain, and wishes to return to his home world
			showTextboxBridge(kBridgeTalkerKirk, 21);
			break;
		}
		}

		// Insulting Kallarax puts the debrief off until his ship has been dealt
		// with; 3fed:07f3 reaches the same wrap-up from there.
		if (_battle.endSequence == kSeqAfterTrialKlrtaBattle)
			break;

		finishTrialDebrief();
		break;
	case kSeqAfterTrialKlrtaBattle:
		// FUN_3fed_06ba waits for the fight to end (3fed:0778 tests the under attack
		// flag) and then gives these two lines before the wrap-up.
		_resource->setTxtFileName("TRIAL");
		_sound->playMidiMusicTracks(MIDITRACK_NONE);	// 3fed:0799
		showTextboxBridge(kBridgeTalkerKirk, 24);
		showTextboxBridge(kBridgeTalkerSpock, 25);
		finishTrialDebrief();
		break;
	case kSeqStartMissionSins:
		_targetPlanet = kPlanetAlphaProxima; // We set it earlier for uniformity
		_missionName = _missionToLoad = "SINS";
		_resource->setTxtFileName(_missionName);
		_sound->loadMusicFile("bridge");
		standDownEnterprise();	// 4074:0049
		showMissionStartEnterpriseFlyby("SIN0\\FLYBY", "devilmon");
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 0);
		showTextboxBridge(kBridgeTalkerKirk, 1);
		showBridgeScreenTalkerWithMessage(2, "Admiral", "woman");
		showTextboxBridge(kBridgeTalkerSpock, 3);
		showTextboxBridge(kBridgeTalkerKirk, 4);
		showTextboxBridge(kBridgeTalkerSpock, 5);
		showTextboxBridge(kBridgeTalkerChekov, 6);
		showTextboxBridge(kBridgeTalkerSpock, 7);
		showTextboxBridge(kBridgeTalkerKirk, 8);
		showTextboxBridge(kBridgeTalkerSpock, 9);
		break;
	case kSeqEndMissionSins:
		updateStarfieldAndShips(0);
		_resource->setTxtFileName("SINS");
		loadActorAnim(1, ACTOR_STANDING_SPOCK, 0, 0, 1.0); // Standing Spock
		loadActorAnim(2, ACTOR_STANDING_MCCOY, 0, 0, 1.0); // Standing McCoy
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 22);
		showTextboxBridge(kBridgeTalkerKirk, 23);
		showMissionPerformance(_awayMission.sins.missionScore, 28, 24, 5);
		showTextboxBridge(kBridgeTalkerMcCoy, 25);
		showTextboxBridge(kBridgeTalkerSpock, 26);
		showTextboxBridge(kBridgeTalkerMcCoy, 27);
		showTextboxBridge(kBridgeTalkerKirk, 28);
		showTextboxBridge(kBridgeTalkerKirk, 29);
		showTextboxBridge(kBridgeTalkerMcCoy, 30);
		showTextboxBridge(kBridgeTalkerKirk, 31);
		// The ship leaves orbit quietly before the crew sit down again (4074:06b8
		// runs the shot, 4074:06cc puts Spock back in his chair).
		orbitPlanet(false, false);
		loadActorAnim(1, ACTOR_SITTING_SPOCK, 0, 0, 1.0);
		removeActorFromScreen(2);
		_bridgeSequenceToLoad = kSeqStartMissionVeng;
		break;
	case kSeqStartMissionVeng: {
		_missionName = _missionToLoad = "VENG";
		_resource->setTxtFileName(_missionName);
		// Chapter 7 has no travel leg: its destination is wherever the ship already
		// is (40e6:0041).
		_targetPlanet = _currentPlanet;
		_sound->loadMusicFile("bridgew");
		standDownEnterprise();	// 40e6:0047
		showMissionStartEnterpriseFlyby("VEN0\\FLYBY", "vengence");		// a typo in the original
		showTextboxBridge(kBridgeTalkerKirk, 10);
		showTextboxBridge(kBridgeTalkerSpock, 11);
		orbitPlanetSequence(kR3BillboardRepublic);	// 40e6:00d9
		showTextboxBridge(kBridgeTalkerKirk, 12);
		showTextboxBridge(kBridgeTalkerUhura, 13);

		// Kirk's two replies come from veng.txt, the list at DS:0x1466 (40e6:013d).
		// Which one he gives changes nothing: 40e6:0145 keeps the answer in a local
		// that is never read again.
		static const int16 replies[] = { 0, 1, -1 };
		showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)replies, 160, 130, 176, true, false, false);

		// The ship is in orbit as soon as the talking is done (40e6:0148) and the
		// chapter beams the party down itself (40e6:0156).
		_enterpriseState.inOrbit = true;
		handleBridgeMenu(kBridgeKirkTransporter);
		break;
	}
	case kSeqEndMissionVengAndGame:
		_resource->setTxtFileName("VENG");
		if (_enterpriseState.underAttack) {
			_sound->playSoundEffectIndex(kSfxRedAlert);
			showTextboxBridge(kBridgeTalkerSpock, 34);
			startBattle("3PIRATE");
			startBattle("orion");
		} else {
			showTextboxBridge(kBridgeTalkerSpock, 37);
			showTextboxBridge(kBridgeTalkerKirk, 38);
			showTextboxBridge(kBridgeTalkerScotty, 39);
			showTextboxBridge(kBridgeTalkerChekov, 40);
			showTextboxBridge(kBridgeTalkerKirk, 41);
			showTextboxBridge(kBridgeTalkerUhura, 42);
			showTextboxBridge(kBridgeTalkerKirk, 43);
			showMissionPerformance(_awayMission.veng.missionScore, 21, 44, 6);

			// The career total: the seven missions' commendation points out of the
			// four apiece they are worth, as a percentage (40e6:0843 sums the table
			// showMissionPerformance() writes, 40e6:085c scales it and 40e6:0878
			// through 40e6:089d clamp it). The Admiral reads it out, the number
			// spoken from the samples and printed into text 45 (40e6:08bb builds the
			// speech, 40e6:08d9 the line).
			int total = 0;
			for (int i = 0; i < ARRAYSIZE(_missionPoints); i++)
				total += _missionPoints[i];
			int career = CLIP(total * 100 / (4 * (int)ARRAYSIZE(_missionPoints)), 0, 100);
			showTextbox("Admiral", Common::String::format(_resource->getLoadedText(45).c_str(),
			            getSpeechSampleForNumber(career).c_str(), career), 160, 190, 44, 0);

			// Three farewells, one per band of that total (40e6:08f9 and 40e6:0a08
			// are the two thresholds). Each opens with the Admiral's own closing
			// line and then gives the crew the bridge. The three routines the DOS
			// build calls between the lines - FUN_40e6_0cc8, FUN_40e6_0cd2 and
			// FUN_40e6_0cdc - are empty, so nothing is missing between them.
			if (career <= 50) {
				showTextbox("Admiral", _resource->getLoadedText(46), 160, 190, 44, 0);
				showTextboxBridge(kBridgeTalkerMcCoy, 47);
				showTextboxBridge(kBridgeTalkerSpock, 48);
				showTextboxBridge(kBridgeTalkerKirk, 49);
				showTextboxBridge(kBridgeTalkerMcCoy, 50);
				showTextboxBridge(kBridgeTalkerSpock, 51);
				showTextboxBridge(kBridgeTalkerKirk, 52);
			} else if (career <= 85) {
				showTextbox("Admiral", _resource->getLoadedText(53), 160, 190, 44, 0);
				showTextboxBridge(kBridgeTalkerKirk, 54);
				showTextboxBridge(kBridgeTalkerSpock, 55);
				showTextboxBridge(kBridgeTalkerMcCoy, 56);
				showTextboxBridge(kBridgeTalkerSpock, 57);
				showTextboxBridge(kBridgeTalkerKirk, 58);
				showTextboxBridge(kBridgeTalkerMcCoy, 59);
				showTextboxBridge(kBridgeTalkerKirk, 60);
			} else {
				showTextbox("Admiral", _resource->getLoadedText(61), 160, 190, 44, 0);
				showTextboxBridge(kBridgeTalkerMcCoy, 62);
				showTextboxBridge(kBridgeTalkerSpock, 63);
				showTextboxBridge(kBridgeTalkerMcCoy, 64);
				showTextboxBridge(kBridgeTalkerKirk, 65);
				showTextboxBridge(kBridgeTalkerSpock, 66);
				showTextboxBridge(kBridgeTalkerMcCoy, 67);
				showTextboxBridge(kBridgeTalkerKirk, 68);
			}

			// The ship goes to warp one last time (40e6:0c71 puts the starfield on
			// the whole screen, 40e6:0c76 makes the jump).
			_mouseControllingShip = false;
			_gfx->fadeoutScreen();
			playWarpAnimation();
			_gfx->fadeoutScreen();
			_gfx->clearScreenAndPriBuffer();

			// The menu the game ends on (40e6:0c90).
			showGameOverMenu();
		}
		break;
	default:
		break;
	}
}

// FUN_3fed_081a, which every Trial ending reaches. The ship leaves Hrakkour under
// warp before Starfleet is heard from: 3fed:0820 puts the starfield on the whole
// screen, 3fed:082b makes the jump and 3fed:0830 brings the bridge back with the
// cursor on the helm (3fed:0837).
void StarTrekEngine::finishTrialDebrief() {
	_mouseControllingShip = false;
	_gfx->fadeoutScreen();
	playWarpAnimation();
	_gfx->fadeoutScreen();
	restoreBridgeScreen();
	setBridgeControlMode(true);
	_gfx->drawAllSprites();
	_gfx->fadeinScreen();

	showMissionPerformance(_awayMission.trial.missionScore, _awayMission.trial.missionScoreMax, 26, 4);
	_bridgeSequenceToLoad = kSeqStartMissionSins;
}

// Taraz arms his ship and means to use it. The hardpoints his approach stowed come
// back with the chapter's own flag (3f59:02bf sets it and 3f59:02c5 onwards restores
// the three), and the firing case does exactly the same at 3f59:03ba and 3f59:03d9.
void StarTrekEngine::provokeTaraz() {
	_featherTarazHostile = true;
	if (_bridgeShipCount > 0) {
		_bridgeShipR3[0].systems[kR3SystemPortPhasers].fitted = 1;
		_bridgeShipR3[0].systems[kR3SystemStarboardPhasers].fitted = 1;
		_bridgeShipR3[0].systems[kR3SystemPortTorpedoes].fitted = 1;
	}
}

// Chapter 5A's encounter. Its handler reaches this from the state its tick
// dispatch falls through to on every tick that is neither 1 nor 151 (3f59:00d1
// tests the second of the two, 3f59:00e1 is the jump into the state), and that
// state does nothing until Taraz has turned hostile, which is the latch set at
// 3f59:02bf.
void StarTrekEngine::updateFeatherEncounter() {
	if (_missionToLoad != "FEATHER")
		return;

	if (_featherTarazHostile) {
		// He does not fight alone. When the ship in the first slot has lost a third
		// of its shields it breaks off and another Klingon takes its place
		// (3f59:00ff sums the six facings, 3f59:012a compares them and 3f59:013a
		// sets it retreating before the spawn). The DOS build repeats that on every
		// tick until the slots are full; once is enough here, and it keeps
		// startBattle() from moving the player's cursor several frames running.
		if (_bridgeShipCount > 0 && _bridgeShipR3[0].retreating == 0) {
			int32 charge = 0, maxCharge = 0;
			for (int i = 0; i < NUM_R3_SIDES; i++) {
				charge += _bridgeShipR3[0].shields[i].charge;
				maxCharge += _bridgeShipR3[0].shields[i].maxCharge;
			}
			if (charge * 3 < maxCharge * 2) {
				_bridgeShipR3[0].retreating = 1;
				startBattle("klingon");
			}
		}
		return;
	}

	// Otherwise he is still on his way, the count having started when the ship
	// reached Digifal (3f59:0423) and running down a tick at a time (3f59:0334).
	if (!_featherTarazDue)
		return;
	if (_featherTarazDelay > 0) {
		_featherTarazDelay--;
		return;
	}
	_featherTarazDue = false;
	_bridgeSequenceToLoad = kSeqTarazArrives;
}

struct CrewTextsForChapter {
	int targetPlanet;
	int talker;
	int underAttackTextId;
	int notReachedPlanetTextId;
	int notInOrbitTextId;
	int inOrbitTextId;
};

CrewTextsForChapter crewTexts[] = {
	// -- Chapter 1 ----
	{ kPlanetPollux,       kBridgeTalkerSpock, 10, 20, 21, 22 },
	{ kPlanetPollux,       kBridgeTalkerUhura,  9, 16, 19, 19 },
	// -- Chapter 2 ----
	{ kPlanetBetaMyamid,   kBridgeTalkerSpock, 13,  5, 17, 27 },
	{ kPlanetBetaMyamid,   kBridgeTalkerUhura, 12,  4, 16, -1 },
	// -- Chapter 3 ----
	{ kPlanetArk7,         kBridgeTalkerSpock,  8,  4, -1, 13 },
	{ kPlanetArk7,         kBridgeTalkerUhura,  7,  5, -1, -1 },
	// -- Chapter 4 ----
	{ kPlanetHarlequin,    kBridgeTalkerSpock, 21,  4, 22, -1 },
	{ kPlanetHarlequin,    kBridgeTalkerUhura, 19,  3, 20, -1 },
	// -- Chapter 5A ----
	// The Feather handler has no case for Spock at all, so he falls through to the
	// default answer, and Uhura's is the same whatever the ship is doing (3f59:0432).
	{ kPlanetDigifal,      kBridgeTalkerUhura, 13, 13, 13, 13 },
	// -- Chapter 6 ----
	// These two are the travel leg (4074:0239, 4074:027a); the answers once the ship
	// has arrived turn on more than a row can express and are in bridgeCrewAction().
	{ kPlanetAlphaProxima, kBridgeTalkerSpock, -1, 11, -1, -1 },
	{ kPlanetAlphaProxima, kBridgeTalkerUhura, -1, 10, -1, -1 },
	{ kPlanetNone,       kBridgeTalkerNone,   0,  0,  0,  0 }
};

void StarTrekEngine::bridgeCrewAction(int crewId) {
	CrewTextsForChapter *curCrewTexts = crewTexts;
	int textId = -1;
	const char *underAttackText = "#BRID\\B_348#Unable to comply, Captain.  We're under attack.";
	const char *missionNotOverText = "#BRID\\B_338#May I respectfully remind the Captain that we haven't accomplished our mission, Sir.";
	const char *leaveOrbitText = "#BRID\\B_349#We must first leave orbit, Sir.";
	// The two answers a station falls back on when the chapter has nothing for it:
	// 11dc:2339 speaks this one under Spock's header and 11dc:23b3 the next under
	// Uhura's; neither speech id carries a space (DS:0x1f8c, DS:0x2025).
	const char *nothingToReportText = "#BRID\\B_155#Nothing to report, Captain.";
	const char *hailingFrequenciesOpenText = "#BRID\\BRIDU016#Hailing frequencies open.";
	const char *shieldsUpText = "#BRID\\B_332#Captain, the shields are up.";
	const char *notInOrbitText = "#BRID\\B_350#We're not in orbit, Captain.";
	const char *wrongDestinationText = "#BRID\\B_346#This isn't our destination.";
	const char *transporterText = "#BRID\\C_060#Spock, come with me. Mr Scott, you have the conn.";
	const char *transporterTextFeather = "#BRID\\C_006#Assemble a landing party. Unless we find this so-called criminal, we're going to war.";

	switch (crewId) {
	case kBridgeTalkerSpock:
	case kBridgeTalkerUhura:
		// Chapter 7 has no travel leg - it points the ship at the system it is
		// already in (40e6:0041) - so it is keyed on the mission rather than the
		// planet, and both answers are unconditional (40e6:0675, 40e6:06c4).
		if (_missionToLoad == "VENG") {
			showTextboxBridge(crewId, crewId == kBridgeTalkerSpock ? 35 : 36);
			return;
		}

		// Chapter 6 answers differently once the ship has arrived, which is when it
		// installs the handler that does it (4074:02c1 tests the two systems,
		// 4074:02d6 installs FUN_4074_0307).
		if (_targetPlanet == kPlanetAlphaProxima && _currentPlanet == _targetPlanet) {
			if (crewId == kBridgeTalkerUhura) {
				// 4074:038a: the briefing decides which she gives.
				showTextboxBridge(kBridgeTalkerUhura, _sinsBriefingGiven ? 12 : 13);
			} else if (!_enterpriseState.inOrbit) {
				showTextboxBridge(kBridgeTalkerSpock, 14);	// 4074:0404
			} else if (!_sinsBriefingGiven) {
				_sinsBriefingGiven = true;	// 4074:0431
				showTextboxBridge(kBridgeTalkerSpock, 15);
				showTextboxBridge(kBridgeTalkerSulu, 16);
				showTextboxBridge(kBridgeTalkerKirk, 17);
				showTextboxBridge(kBridgeTalkerUhura, 18);
				showTextboxBridge(kBridgeTalkerKirk, 19);
				showTextboxBridge(kBridgeTalkerSpock, 20);
			} else {
				showTextboxBridge(kBridgeTalkerSpock, 21);	// 4074:0500
			}
			return;
		}

		while (curCrewTexts->targetPlanet != kPlanetNone) {
			if (_targetPlanet == curCrewTexts->targetPlanet && curCrewTexts->talker == crewId) {
				if (_enterpriseState.underAttack) {
					textId = curCrewTexts->underAttackTextId;
				} else if (_currentPlanet != _targetPlanet) {
					textId = curCrewTexts->notReachedPlanetTextId;
				} else if (!_enterpriseState.inOrbit) {
					textId = curCrewTexts->notInOrbitTextId;
				} else {
					textId = curCrewTexts->inOrbitTextId;
				}
				break;
			}

			curCrewTexts++;
		}

		// Uhura's hailing sequences. Only a chapter that has a viewscreen contact
		// takes her station event: a chapter handler with no case for her leaves it
		// on the queue for the generic handler to answer instead of advancing the
		// head itself (3e8d:0201 hands it to FUN_11dc_1c82 once the ship has
		// arrived, which advances the head at 11dc:1cb9), so her own line still
		// has to come out below.
		if (crewId == kBridgeTalkerUhura && _currentPlanet == _targetPlanet) {
			if (!_hailedTarget) {
				if (contactTargetAction()) {
					_hailedTarget = true;
					return;
				}
			} else if (_currentPlanet == kPlanetBetaMyamid && _hailedTarget) {
				hailTheMasada();
				return;
			}
		}
		break;
	case kBridgeTalkerChekov:
		if (_enterpriseState.underAttack) {
			showTextboxBridge(kBridgeTalkerSulu, underAttackText);
		} else if (_currentPlanet == _targetPlanet) {
			showTextboxBridge(kBridgeTalkerSulu, missionNotOverText);
		} else if (_enterpriseState.inOrbit) {
			showTextboxBridge(kBridgeTalkerSulu, leaveOrbitText);
		} else {
			showStarMap();
			if (_currentPlanet != _targetPlanet)
				wrongDestinationRandomEncounter();
			// Both arms converge on the redraw: 11dc:24fd branches and 11dc:2507
			// is where they meet.
			updateStarfieldAndShips(false);
			_gfx->drawAllSprites();
		}
		break;
	case kBridgeTalkerSulu:
		// 11dc:23c5 tests these in the same order.
		if (_enterpriseState.underAttack) {
			showTextboxBridge(kBridgeTalkerSulu, underAttackText);
		} else if (_currentPlanet != _targetPlanet || _enterpriseState.inOrbit) {
			// 11dc:23ea and 11dc:23f6 branch to the same textbox at 11dc:2421.
			showTextboxBridge(kBridgeTalkerSulu, missionNotOverText);
		} else if (_targetPlanet == kPlanetBetaMyamid) {
			// 3cb2:0591 runs the shot and 3cb2:0599 sets the flag; the helm says
			// nothing.
			orbitPlanetSequence(kR3BillboardMasada);
			_enterpriseState.inOrbit = true;
			_bridgeSequenceToLoad = kSeqApproachedTheMasada;
		} else {
			// 3e8d:0746 catches the navigation order and 3e8d:0758 hands it to the
			// default handler; the shot follows the orbit (3e8d:0769).
			orbitPlanet(true, true);
			if (_targetPlanet == kPlanetHarlequin)
				orbitPlanetSequence(kR3BillboardDerelict);
		}
		break;
	case kBridgeTalkerKirk:
		if (_enterpriseR3.shieldsRequested != 0) {
			showTextboxBridge(kBridgeTalkerSulu, shieldsUpText);
		} else if (!_enterpriseState.inOrbit) {
			showTextboxBridge(kBridgeTalkerSulu, notInOrbitText);
		} else if (_currentPlanet != _targetPlanet) {
			showTextboxBridge(kBridgeTalkerSulu, wrongDestinationText);
		} else {
			if (_targetPlanet == kPlanetBetaMyamid && !_beamDownAllowed) {
				// Chapter 2, disallow beaming down until the correct code is set
				showTextboxBridge(kBridgeTalkerSulu, 28); // Captain, the Masada's shields are still up
			} else {
				// VENG gets no line at all and FEATHER its own; every other
				// mission gets C_060 (11dc:2278, 11dc:228e, 11dc:22c1).
				if (_missionToLoad == "FEATHER")
					showTextboxBridge(kBridgeTalkerKirk, transporterTextFeather);
				else if (_missionToLoad != "VENG")
					showTextboxBridge(kBridgeTalkerKirk, transporterText);
				_gameMode = GAMEMODE_BEAMDOWN;
			}
		}
		break;
	}

	if (textId >= 0) {
		showTextboxBridge(crewId, textId);
	} else if (crewId == kBridgeTalkerSpock) {
		showTextboxBridge(crewId, nothingToReportText);
	} else if (crewId == kBridgeTalkerUhura) {
		showTextboxBridge(crewId, hailingFrequenciesOpenText);
	}
}

// Whether the chapter had a contact to make, which is the caller's cue to stop
// rather than answer Uhura itself. Each chapter handler has its own arm: 3c13:060d
// hails Pollux, 3ddd:0762 puts the Centurion on the viewscreen for Ark 7.
bool StarTrekEngine::contactTargetAction() {
	switch (_targetPlanet) {
	case kPlanetPollux:	// Chapter 1: Demon world (demon)
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 17);
		showBridgeScreenTalkerWithMessage(18, "Priest", "prst");
		return true;
	case kPlanetBetaMyamid: // Chapter 2: Hijacked (tug)
		if (!_hailedTarget) {
			showTextboxBridge(kBridgeTalkerUhura, 21);
			showBridgeScreenTalkerWithMessage(65, "Elasi Captain", "pira", false);
			negotiateWithElasiCereth();
			removeActorFromScreen(_currentScreenTalker);
			initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
		} else {
			hailTheMasada();
		}
		return true;
	case kPlanetArk7:	// Chapter 3: Love's Labor Jeopardized (love)
		_sound->playSoundEffectIndex(kSfxHailing);
		showTextboxBridge(kBridgeTalkerUhura, 14);
		showBridgeScreenTalkerWithMessage(15, "Centurion Preax", "romula");
		return true;
	default:
		return false;
	}
}

void StarTrekEngine::negotiateWithElasiCereth() {
	// The three lists are at DS:0x1430, DS:0x141c and DS:0x1422, passed in this
	// order (3cb2:0f45, 3cb2:0fce, 3cb2:103c).
	static const int16 options1[] = { 66, 67, 68, -1 };
	static const int16 options2[] = { 48, 49, -1 };
	static const int16 options3[] = { 55, 56, 57, -1 };

	int choice = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)options1, 160, 130, 176, true, false, false);
	if (choice == 0) {
		showTextboxBridge(kBridgeTalkerElasiCereth, 44);	// Ah, the infamous captain Kirk...
		showTextboxBridge(kBridgeTalkerUhura, 45);
	} else if (choice == 1) {
		showTextboxBridge(kBridgeTalkerElasiCereth, 46);	// Well, Kirk, someone is about to pay the price for your insolence
		showTextboxBridge(kBridgeTalkerSpock, 60);
		_deadMasadaPrisoners++;
	} else if (choice == 2) {
		showTextboxBridge(kBridgeTalkerElasiCereth, 47);
		showTextboxBridge(kBridgeTalkerElasiCereth, 44); // Ah, the infamous captain Kirk...
		showTextboxBridge(kBridgeTalkerUhura, 45);
	}

	showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)options2, 160, 130, 176, true, false, false);
	// The choice here makes no difference
	showTextboxBridge(kBridgeTalkerElasiCereth, 51);
	showTextboxBridge(kBridgeTalkerScotty, 52);
	showTextboxBridge(kBridgeTalkerSulu, 53);
	showTextboxBridge(kBridgeTalkerElasiCereth, 54);

	choice = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)options3, 160, 130, 176, true, false, false);
	if (choice == 0) {
		// End of dialog
	} else if (choice == 1) {
		showTextboxBridge(kBridgeTalkerElasiCereth, 69);
	} else if (choice == 2) {
		showTextboxBridge(kBridgeTalkerElasiCereth, 70);
		showTextboxBridge(kBridgeTalkerSpock, 60);
		_deadMasadaPrisoners++;
		showTextboxBridge(kBridgeTalkerElasiCereth, 71);
		// The original checks for 4 dead prisoners here, but that is impossible at this point
	}

	// There are some more checks for dialog choices here, but all seem to be dead code
}

void StarTrekEngine::hailTheMasada() {
	// tug.txt again, the list at DS:0x142a (3cb2:118b).
	static const int16 options[] = { 61, 62, -1 };

	int choice = showText(&StarTrekEngine::readTextFromIdArrayWithChoices, (uintptr)options, 160, 130, 176, true, false, false);
	if (choice == 0) {
		showTextboxBridge(kBridgeTalkerUhura, 21);
		showBridgeScreenTalkerWithMessage(22, "Elasi Cereth", "pira", false);
		showTextboxBridge(kBridgeTalkerKirk, 23);
		removeActorFromScreen(_currentScreenTalker);
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
		showTextboxBridge(kBridgeTalkerSpock, 60);
		_deadMasadaPrisoners++;
		if (_deadMasadaPrisoners > 4) {
			_missionEndFlag = 2;
			_bridgeSequenceToLoad = kSeqEndMissionTug;
		}
	} else {
		Common::String code = showCodeInputBox();
		if (code == "293391-197736-3829") {
			showTextboxBridge(kBridgeTalkerUhura, 25);
			_beamDownAllowed = true;
		} else {
			showTextboxBridge(kBridgeTalkerUhura, 26);
		}
	}
}

Common::String StarTrekEngine::getSpeechSampleForNumber(int number) {
	const char *speechTemplate = ",BRID\\B_%03d";
	Common::String result;

	if (number <= 19) {
		// Speech samples 228 ("zero") - 247 ("nineteen")
		result = Common::String::format(speechTemplate, number + 228);
	} else if (number >= 20 && number <= 99) {
		// Speech samples 248 ("twenty") - 255 ("ninety")
		result = Common::String::format(speechTemplate, number / 10 - 2 + 248);
		if (number % 10 > 0)
			result += Common::String::format(speechTemplate, number % 10 + 228);
	} else if (number == 100) {
		result = Common::String::format(speechTemplate, 256);
	}

	return result;
}

// FUN_11dc_2d98 turns the raw score into a percentage and picks the band.
void StarTrekEngine::showMissionPerformance(int score, int scoreMax, int missionScoreTextId, int missionId) {
	Common::String performanceDescription;
	MidiTracks midiTrack = MIDITRACK_0;
	int commendationPoints = 0;

	// The total is the argument the room script hands endMission: the DOS build
	// stores it in DS:0xd1ce (1e8e:2b96) and the debriefs push it from there
	// (3c13:0929). Room::endMission drops it, so the call sites repeat it.

	// 11dc:2d98 is handed the raw score and the mission's point total, clamps the
	// score into [0, total] (11dc:2ddf) and works the percentage out itself
	// (11dc:2de2 multiplies by 100, 11dc:2de7 divides by the total). A total of
	// zero gives nothing (11dc:2d9e). The total is the away mission's: 1e8e:2b96
	// stores it in DS:0xd1ce ahead of the beam-up at 1e8e:0887, and the debriefs
	// push it from there (3c13:0929). Room::endMission drops the same argument, so
	// the callers above pass the total themselves: the room's field for tug and
	// trial, otherwise the literal that mission's endMission call carries.
	score = scoreMax > 0 ? CLIP(score, 0, scoreMax) * 100 / scoreMax : 0;

	if (score >= 0 && score <= 50) {
		performanceDescription = "#BRID\\B_199#I'll be frank, Kirk. Starfleet expects more of you than that. Try to do better on your next assignment.";
		commendationPoints = 0;
		midiTrack = MIDITRACK_13;
	} else if (score >= 51 && score <= 70) {	// 11dc:2e10 opens this band at 0x33
		performanceDescription = "#BRID\\B_197#A satisfactory performance, Captain, but there's still room for improvement.";
		commendationPoints = 1;
		midiTrack = MIDITRACK_13;
	} else if (score >= 71 && score <= 85) {
		performanceDescription = "#BRID\\B_214#Well done, Captain. Keep up the good work.";
		commendationPoints = 2;
		midiTrack = MIDITRACK_11;
	} else if (score >= 86 && score <= 99) {
		performanceDescription = "#BRID\\B_414#The top brass at Starfleet are impressed. Outstanding work, Jim.";
		commendationPoints = 3;
		midiTrack = MIDITRACK_12;
	} else if (score == 100) {
		performanceDescription = "#BRID\\B_195#A perfect mission, Jim! You are a model for all Starfleet!";
		commendationPoints = 4;
		midiTrack = MIDITRACK_14;
	}

	// 11dc:2e8b pushes -2 ahead of the track, and 2948:0c3c leaves the looping
	// track alone for -2 where the defaulted -1 overwrites it (2948:0c5a).
	_sound->playMidiMusicTracks(midiTrack, kLoopTypeLast);

	Common::String speechIdPerformance = getSpeechSampleForNumber(score);
	Common::String speechIdCommendationPoints = getSpeechSampleForNumber(commendationPoints);

	Common::String missionPerformanceText = Common::String::format(
		_resource->getLoadedText(missionScoreTextId).c_str(),
		speechIdPerformance.c_str(),
		speechIdCommendationPoints.c_str(),
		score,
		commendationPoints
	);

	Common::String texts[] = {
		missionPerformanceText,
		performanceDescription,
		""
	};

	showBridgeScreenTalkerWithMessages(texts, "Admiral", "woman");

	_lastMissionId = missionId;
	_missionPoints[missionId] = commendationPoints;

	// A well-flown mission earns the ship a deeper reserve for the next one, in the
	// same breath as the points themselves (11dc:2f9f, 11dc:2fa7).
	_emergencyPower.reloadPerFrame += commendationPoints / 2;
	_emergencyPower.reloadFrames += commendationPoints * 15;

	// 11dc:2fab walks systems 2 to 5 and 11dc:2fe0 all six shield facings. A
	// hardpoint's maxCharge is the damage it deals, so this is a stronger ship and
	// not just a tougher one.
	for (int i = kR3SystemPortTorpedoes; i <= kR3SystemStarboardPhasers; i++)
		_enterpriseR3.systems[i].maxCharge += commendationPoints / 4;
	for (int i = 0; i < NUM_R3_SIDES; i++)
		_enterpriseR3.shields[i].maxCharge += commendationPoints / 2;
}

void StarTrekEngine::showBridgeScreenTalkerWithMessage(int textId, Common::String talkerHeader, Common::String talkerId, bool removeTalker) {
	Common::String text = _resource->getLoadedText(textId);
	Common::String texts[] = {
		text,
		""
	};
	showBridgeScreenTalkerWithMessages(texts, talkerHeader, talkerId, removeTalker);
}

void StarTrekEngine::showBridgeScreenTalkerWithMessages(Common::String texts[], Common::String talkerHeader, Common::String talkerId, bool removeTalker) {
	if (talkerId == "romula" || talkerId == "pira" || talkerId == "klg1" || talkerId == "klg2" || talkerId == "maddoc")
		_sound->playMidiMusicTracks(MIDITRACK_15);
	else if (talkerId == "mudd")
		_sound->playMidiMusicTracks(MIDITRACK_17);

	// The viewscreen is cleared before the talker goes on it (FUN_11dc_28d1).
	clearStarfieldPixels();

	// The DOS build anchors it at 72,30, priority 13 (11dc:29b8) and passes the same
	// 72,30 to the animation loader unadjusted (11dc:29ce, 11dc:29cc).
	_starfieldSprite.setBitmap(new Bitmap(_resource->loadBitmapFile(talkerId)));
	_starfieldSprite.setXYAndPriority(72, 30, 13);
	_starfieldSprite.drawMode = 0;
	_currentScreenTalker = loadActorAnim(-1, talkerId, 72, 30, 1.0);
	int i = 0;
	Common::String text = texts[i];
	while (text != "") {
		showTextbox(talkerHeader, text, 160, 190, 44, 0);
		text = texts[++i];
	}

	if (removeTalker) {
		removeActorFromScreen(_currentScreenTalker);
		initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);
	}
}

void StarTrekEngine::bridgeLeftClick() {
	Sprite *sprite = _gfx->getSpriteAt(_gfx->getMousePos());
	int clickedActor = -1;

	if (sprite == nullptr)
		return;

	for (int i = 0; i < NUM_ACTORS; i++) {
		Actor *actor = &_actorList[i];
		if (sprite == &actor->sprite) {
			clickedActor = i;
			break;
		}
	}

	if (clickedActor == -1)
		return;

	for (int i = 0; i < ARRAYSIZE(bridgeActorsAndMenus); ++i) {
		BridgeActorAndMenu a = bridgeActorsAndMenus[i];
		if (a.id == clickedActor) {
			showBridgeMenu(a.menu, a.x, a.y);
			break;
		}
	}
}

void StarTrekEngine::cleanupBridge() {
	// Which teardown FUN_11dc_0b85 runs depends on the view that is up, so the flag
	// has to be read before it is cleared (11dc:0b8b).
	bool wasFullScreen = _bridgeFullScreen;
	_bridgeFullScreen = false;

	// Otherwise the hum carries on into an away mission.
	_sound->stopAllVocSounds();
	_sound->_loopingAudioName.clear();

	// Drop the viewscreen planet and any ships, otherwise the object list keeps
	// pointing at them after the bridge has been torn down.
	delR3(&_bridgePlanetR3);
	if (hasR3(&_bridgeBillboardR3))
		delR3(&_bridgeBillboardR3);
	removeBridgeShips();
	if (_gfx->hasSprite(&_tacticalScopeSprite))
		_gfx->delSprite(&_tacticalScopeSprite);

	// With the starfield on the whole screen there is nothing else on it, so only
	// its own sprite comes off (11dc:08d1). Otherwise the crew and the consoles are
	// still up and the wider teardown at 11dc:0ab2 takes them with it, ending by
	// clearing the screen and priority planes (11dc:015d).
	if (!wasFullScreen) {
		removeBridgeActors();
		_gfx->clearScreenAndPriBuffer();
	}
	// The starfield sprite is registered once and kept, and the wider arm drops it
	// too (11dc:0ade).
	if (_gfx->hasSprite(&_starfieldSprite))
		_gfx->delSprite(&_starfieldSprite);

	_mouseControllingShip = false;
	_keyboardControlsMouse = true;
}

void StarTrekEngine::runBridge() {
	while (_gameMode == GAMEMODE_BRIDGE && !_resetGameMode) {
		handleBridgeEvents();

		if (_bridgeSequenceToLoad != kSeqNone) {
			int bridgeSequence = _bridgeSequenceToLoad;
			_bridgeSequenceToLoad = kSeqNone;
			playBridgeSequence(bridgeSequence);
		}
	}
}

void StarTrekEngine::handleBridgeEvents() {
	TrekEvent event;

	// Only this view clamps the cursor; the sub-loops want the full screen.
	_confineBridgeCursor = !_gameIsPaused;
	bool haveEvent = popNextEvent(&event);
	_confineBridgeCursor = false;

	if (haveEvent) {
		if (_gameIsPaused) {
			if (event.type == TREKEVENT_LBUTTONDOWN || event.type == TREKEVENT_KEYDOWN) {
				_gameIsPaused = false;
			}
			return;
		}

		// Once the ship is lost only the tick gets through (11dc:051c).
		if (_enterpriseR3.destroyed != 0 && event.type != TREKEVENT_TICK)
			return;

		switch (event.type) {
		case TREKEVENT_TICK:
			updateActorAnimations();

			// FUN_11dc_042c latches once when the Enterprise is destroyed: the
			// viewscreen takes the whole screen (11dc:04a8) so the explosion plays
			// clear of the consoles, and FUN_11dc_033a(1) at 11dc:04af hands the
			// cursor to the helm whichever mode it was working in.
			if (_enterpriseR3.destroyed != 0) {
				setBridgeFullScreen(true);
				if (!_mouseControllingShip)
					setBridgeControlMode(true);
			}

			// The helm and the camera, then the viewscreen, before the bridge sprites
			// go on top of it.
			updateEnterprise();
			spinBridgePlanet();

			// Damaged sensors scramble the viewscreen, rolled against maxCharge each
			// tick (11dc:1e41 draws, 11dc:1e47 divides, 11dc:1e4b compares).
			updateStarfieldAndShips(rollViewscreenStatic());

			// Load and Restart from the game over menu tear the bridge down under
			// this tick, so the frame is left there.
			if (_resetGameMode)
				break;

			// The scope is off with the console in the full screen view.
			if (!_bridgeFullScreen)
				drawTacticalScope();
			advanceBridgeScannerLight();

			// Shows the analyzed ship while target analysis is on and that ship is intact,
			// otherwise the Enterprise. A destroyed target is forgotten.
			if ((_frameIndex & 3) == 0) {
				if (_r3LastTargetHit != nullptr && _r3LastTargetHit->objectType == kR3ObjectNone)
					_r3LastTargetHit = nullptr;

				R3 *analyzed = &_enterpriseR3;
				if (_enterpriseState.targetAnalysis && _r3LastTargetHit != nullptr)
					analyzed = _r3LastTargetHit;
				drawTargetAnalysis(analyzed);
			}

			speakBridgeEvent();
			updateFeatherEncounter();

			// A battle blocks the sequence until the last enemy is beaten. Some have
			// no follow-on sequence, so the cleanup must not depend on one.
			if (_battle.active && battleIsOver()) {
				removeBridgeShips();
				removeR3Projectiles();
				_enterpriseState.underAttack = false;
				if (_battle.endSequence != kSeqNone)
					_bridgeSequenceToLoad = _battle.endSequence;
				_battle.reset();
			}

			//updateMouseBitmap();
			renderBanBelowSprites();
			_gfx->drawAllSprites(false);
			renderBanAboveSprites();
			_gfx->updateScreen();

			_sound->checkLoopMusic();
			_frameIndex++;
			_roomFrameCounter++;
			if (_roomFrameCounter >= 2)
				_gfx->incPaletteFadeLevel();
			break;

		case TREKEVENT_LBUTTONDOWN:
			// Flying, the buttons fire; the stations only take clicks otherwise.
			if (_mouseControllingShip)
				handleBridgeMenu(kBridgeFirePhasers);
			else
				bridgeLeftClick();
			break;

		case TREKEVENT_MOUSEMOVE:
			// The cursor flies the ship under mouse control and out of orbit
			// (11dc:05e3); otherwise it works the stations. Opening a menu clears
			// the flag for as long as it is up.
			if (_mouseControllingShip && !_enterpriseState.inOrbit) {
				Common::Point at = _gfx->getMousePos();
				steerEnterpriseToCursor(at.x, at.y);
			}
			break;

		case TREKEVENT_RBUTTONDOWN:
			if (_mouseControllingShip)
				handleBridgeMenu(kBridgeFireTorpedoes);
			break;

		case TREKEVENT_KEYDOWN:
			// Working the stations, the cursor keys step between them and Enter
			// or F1 clicks; flying, every key reaches the helm.
			if (!_mouseControllingShip && handleBridgeCursorKey(event.kbd.keycode))
				break;
			switch (event.kbd.keycode) {
			case Common::KEYCODE_w:	// Toggle weapons on/off
				handleBridgeMenu(kBridgeChekovWeapons);
				break;
			case Common::KEYCODE_s:	// Toggle shields on/off
				handleBridgeMenu(kBridgeSuluShields);
				break;
			case Common::KEYCODE_a:	// Target analysis
				handleBridgeMenu(kBridgeSuluTargetAnalysis);
				break;
			case Common::KEYCODE_d:	// Damage control
				handleBridgeMenu(kBridgeScottyDamageControl);
				break;
			case Common::KEYCODE_RETURN:
			case Common::KEYCODE_KP_ENTER:
			case Common::KEYCODE_F1:
				handleBridgeMenu(kBridgeFirePhasers);
				break;
			case Common::KEYCODE_SPACE:
				// 11dc:18b2 tests the control mode before it queues the menu id.
				if (_mouseControllingShip)
					handleBridgeMenu(kBridgeFireTorpedoes);
				break;
			case Common::KEYCODE_v:	// Toggle between the normal bridge view and full screen view
				setBridgeFullScreen(!_bridgeFullScreen);
				break;
			case Common::KEYCODE_TAB:	// Toggle between flying the ship and the stations
				setBridgeControlMode(!_mouseControllingShip);
				break;
			case Common::KEYCODE_COMMA:	// Reduce the main view screen magnification
				setStarfieldMagnification(-1);
				break;
			case Common::KEYCODE_PERIOD:	// Enlarge the main view screen magnification
				setStarfieldMagnification(1);
				break;
			case Common::KEYCODE_o:	// Enter/exit orbit
				handleBridgeMenu(kBridgeSuluOrbit);
				break;
			case Common::KEYCODE_n:	// Main star navigational map
				handleBridgeMenu(kBridgeChekovNavigation);
				break;
			case Common::KEYCODE_k:	// Kirk's command menu (11dc:19a9 queues menu id 0)
				handleBridgeMenu(kBridgeKirkCommand);
				break;
			case Common::KEYCODE_t:	// Ask Mr. Spock for advice
				handleBridgeMenu(kBridgeSpock);
				break;
			case Common::KEYCODE_c:	// Spock's library computer
				handleBridgeMenu(kBridgeSpockComputer);
				break;
			case Common::KEYCODE_h:	// Uhura's communication icon
				handleBridgeMenu(kBridgeUhura);
				break;
			case Common::KEYCODE_p:	// Pause game
				_gameIsPaused = true;
				break;
			case Common::KEYCODE_e:	// Toggle SFX / emergency power
				if (event.kbd.flags & Common::KBD_CTRL)
					_sound->toggleSfx();
				else
					handleBridgeMenu(kBridgeScottyEmergencyPower);
				break;
			case Common::KEYCODE_m:
				if (event.kbd.flags & Common::KBD_CTRL)
					_sound->toggleMusic();
				break;
			case Common::KEYCODE_q:
				if (event.kbd.flags & Common::KBD_CTRL)
					showQuitGamePrompt(20, 20);
				break;
			case Common::KEYCODE_BACKQUOTE:
			case Common::KEYCODE_TILDE:	// Ship speed: reverse
				setEnterpriseThrottle(-1);
				break;
			case Common::KEYCODE_1:	// Ship speed: stop, then in ninths up to full
			case Common::KEYCODE_2:
			case Common::KEYCODE_3:
			case Common::KEYCODE_4:
			case Common::KEYCODE_5:
			case Common::KEYCODE_6:
			case Common::KEYCODE_7:
			case Common::KEYCODE_8:
			case Common::KEYCODE_9:
				setEnterpriseThrottle(event.kbd.keycode - Common::KEYCODE_1);
				break;
			case Common::KEYCODE_0:
				setEnterpriseThrottle(9);
				break;
			default:
				break;
			}
			break;

		default:
			break;
		}
	}
}

// What each repair order sets the damage control parties on. One order covers the
// impulse engines and both warp nacelles. The DOS build has no table either: menu ids
// 0x70 to 0x76 reach seven stubs at 11dc:2576 to 11dc:25c5, each pushing one of
// 0x7fff, 4, 2, 6, 1, 0, 7 in this order.
static const struct {
	int menu;
	int target;
} repairOrders[] = {
	{ kBridgeChekovRepairShields, kR3RepairShields },
	{ kBridgeChekovRepairPhasers, kR3SystemPortPhasers },
	{ kBridgeChekovRepairPhotonTorpedoes, kR3SystemPortTorpedoes },
	{ kBridgeChekovRepairSensors, kR3SystemSensors },
	{ kBridgeChekovRepairBridge, kR3SystemBridge },
	{ kBridgeChekovRepairHull, kR3SystemHull },
	{ kBridgeChekovRepairWarpDrives, kR3SystemImpulseEngines },
};

void StarTrekEngine::handleBridgeMenu(int menuEvent) {
	const char *raiseShieldsText = "#BRID\\B_340#Raising shields.";
	const char *lowerShieldsText = "#BRID\\B_337#Lowering shields, Captain.";
	const char *armWeaponsText = "#BRID\\B_351#Arming weapons.";
	const char *disarmWeaponsText = "#BRID\\B_354#Disarming weapons.";
	const char *emergencyPowerText = "#BRID\\BRID_S32#I don't know how long she can take it, Captain.";
	const char *noEmergencyPowerText = "#BRID\\BRID_S41#She can't take it, Captain.";
	const char *targetAnalysisOnText = "#BRID\\B_344#Target Analysis On.";
	const char *targetAnalysisOffText = "#BRID\\B_343#Target Analysis Off.";
	const char *ayeSirText = "#BRID\\BRID_S22#Aye Sir.";

	switch (menuEvent) {
	case kBridgeKirkCommand:
		showBridgeMenu("command", 60, 100);
		break;
	case kBridgeFirePhasers:
	case kBridgeFireTorpedoes:
		// Shooting at Taraz while his weapons are stowed is the other way to make
		// him fight: the chapter's handler hails with his text 12 and arms him
		// before passing the shot on (3f59:039c tests its flag, 3f59:03a6 that the
		// ship is under attack and 3f59:03b0 that our own weapons are armed).
		if (_missionToLoad == "FEATHER" && !_featherTarazHostile
		    && _enterpriseState.underAttack && _enterpriseR3.weaponsArmed != 0) {
			showBridgeScreenTalkerWithMessage(12, "Taraz", "klg1");
			provokeTaraz();
		}
		fireEnterpriseWeapons(menuEvent == kBridgeFireTorpedoes);
		break;
	case kBridgeStarfieldFullScreen:
		setBridgeFullScreen(!_bridgeFullScreen);
		break;
	case kBridgeKirkCaptainsLog: // Kirk, captain's log
		captainsLog();
		break;
	case kBridgeKirkTransporter: // Kirk, transporter
		bridgeCrewAction(kBridgeTalkerKirk);
		break;
	case kBridgeKirkOptions: // Kirk, options
		showOptionsMenu(65, 60);
		break;
	case kBridgeSpock: // Spock, consult
		bridgeCrewAction(kBridgeTalkerSpock);
		break;
	case kBridgeSpockComputer: // Spock, consult computer
		handleBridgeComputer();
		break;
	case kBridgeScottyDamageControl: // Scotty, damage control
		showBridgeMenu("repair", 30, 30);
		break;
	case kBridgeScottyEmergencyPower: // Scotty, emergency power
		// Which line he gives is the call's own answer (11dc:2365 gates the two
		// textboxes at 11dc:2372 and 11dc:238d).
		showTextboxBridge(kBridgeTalkerScotty,
		                  engageEmergencyPower() ? emergencyPowerText : noEmergencyPowerText);
		break;
	case kBridgeUhura: // Uhura, communications
		bridgeCrewAction(kBridgeTalkerUhura);
		break;
	case kBridgeSuluOrbit: // Sulu, orbit
		bridgeCrewAction(kBridgeTalkerSulu);
		break;
	case kBridgeSuluShields: // Sulu, shields
		_enterpriseR3.shieldsRequested = !_enterpriseR3.shieldsRequested;
		showTextboxBridge(kBridgeTalkerSulu, _enterpriseR3.shieldsRequested ? raiseShieldsText : lowerShieldsText);
		break;
	case kBridgeChekovNavigation: // Chekov, navigation
		bridgeCrewAction(kBridgeTalkerChekov);
		break;
	case kBridgeChekovWeapons: // Chekov, weapons
		_enterpriseR3.weaponsRequested = !_enterpriseR3.weaponsRequested;
		showTextboxBridge(kBridgeTalkerChekov, _enterpriseR3.weaponsRequested ? armWeaponsText : disarmWeaponsText);
		setBridgeMouseCursor();
		break;
	case kBridgeChekovRepairShields:
	case kBridgeChekovRepairPhasers:
	case kBridgeChekovRepairPhotonTorpedoes:
	case kBridgeChekovRepairSensors:
	case kBridgeChekovRepairBridge:
	case kBridgeChekovRepairHull:
	case kBridgeChekovRepairWarpDrives:
		for (int i = 0; i < ARRAYSIZE(repairOrders); i++)
			if (repairOrders[i].menu == menuEvent)
				_bridgeRepairTarget = repairOrders[i].target;
		showTextboxBridge(kBridgeTalkerScotty, ayeSirText);
		break;
	case kBridgeSuluTargetAnalysis: // Chekov, target analysis
		_enterpriseState.targetAnalysis = !_enterpriseState.targetAnalysis;
		showTextboxBridge(kBridgeTalkerSulu, _enterpriseState.targetAnalysis ? targetAnalysisOnText : targetAnalysisOffText);

		// Switching it on picks up whichever ship is present; a later hit moves
		// the subject to whatever was last struck.
		_r3LastTargetHit = nullptr;
		if (_enterpriseState.targetAnalysis) {
			for (int i = 0; i < _bridgeShipCount; i++) {
				if (_bridgeShipR3[i].objectType != kR3ObjectNone) {
					_r3LastTargetHit = &_bridgeShipR3[i];
					break;
				}
			}
		}
		break;
	default:
		break;
	}
}

// Where each dot sits on the star map. The DOS build keeps 45 of them at DS:0x1220
// as pairs of words and snaps the marker to the nearest (FUN_3383_04fb); only the
// first twenty are systems the Planet enum names, and the rest fall to the random
// encounter its dispatch uses for anything else (3383:0241).
static const Common::Point starMapPositions[] = {
	Common::Point( 14,  16),	//  0 Centurius
	Common::Point( 28,  59),	//  1 Cameron's Star
	Common::Point( 62,  32),	//  2 Ark 7
	Common::Point(102,  38),	//  3 Harlequin
	Common::Point(116,  33),	//  4 Harrapa
	Common::Point(167,  18),	//  5 Elasi Prime
	Common::Point(245,  27),	//  6 Digifal
	Common::Point(263,   8),	//  7 Strahkeer
	Common::Point(294,  37),	//  8 Hrakkour
	Common::Point(260,  63),	//  9 Tri-Rho Nautica
	Common::Point(253, 118),	// 10 Shiva Omicron
	Common::Point(230, 122),	// 11 Alpha Proxima
	Common::Point(237,  93),	// 12 Omega Maelstrom
	Common::Point(220,  77),	// 13 Argos IV
	Common::Point(177,  62),	// 14 Beta Myamid
	Common::Point(167, 111),	// 15 Sirius
	Common::Point(118,  79),	// 16 Sigma Zhukova
	Common::Point( 90, 102),	// 17 Castor
	Common::Point( 73, 111),	// 18 Pollux
	Common::Point(111, 124),	// 19 Christgen

	// Dots with no system of their own.
	Common::Point( 21,  95), Common::Point( 49,  28), Common::Point( 81, 153), Common::Point( 40, 133),
	Common::Point( 25, 121), Common::Point(112, 159), Common::Point(154, 169), Common::Point(160, 152),
	Common::Point(184, 135), Common::Point(213, 166), Common::Point(271, 165), Common::Point(269, 136),
	Common::Point(297, 145), Common::Point(303, 103), Common::Point(279, 111), Common::Point(280,  85),
	Common::Point(300,  14), Common::Point(217,  33), Common::Point(218,  55), Common::Point(166,  85),
	Common::Point( 50,  44), Common::Point(151,  44), Common::Point(156,  16), Common::Point( 83,  72),
	Common::Point(150, 102)
};


// Nearest system to a point on the map. The marker always snaps to a system.
static int nearestStarMapSystem(const Common::Point &at) {
	int best = 0;
	uint32 bestDistance = 0xffffffff;

	for (int i = 0; i < ARRAYSIZE(starMapPositions); i++) {
		uint32 distance = at.sqrDist(starMapPositions[i]);
		if (distance < bestDistance) {
			bestDistance = distance;
			best = i;
		}
	}
	return best;
}

// Turn the camera to look along the line from where it is watching to the ship.
// The orbit approach does it inline: 346c:056c takes the bearing from the camera
// to the ship and 346c:057c turns the camera onto it.
void StarTrekEngine::faceCameraAtEnterprise() {
	Point3 toShip = _enterpriseR3.pos - _starfieldPosition;
	_someMatrix = initSpeedMatrixForXZMovement(Angle(atan2((double)toShip.x, (double)toShip.z)), initMatrix());
}

// 64 frames: the drive sound at frame 44, the ship gone at 52, and warp00.bmp to
// warp15.bmp over the last 16. The DOS build builds those names from the "warp%02d"
// and "bmp" at DS:0x3d96 (346c:035a); the data indexes only warp00 and warp10, and
// Resource::loadSequentialFile walks back to whichever group holds the frame.
void StarTrekEngine::playWarpAnimation() {
	// The jump is played against the starfield, with the ship pulling away from
	// the camera before it goes.
	removeBridgeActors();

	_gfx->toggleMouse(false);
	// 346c:007c and 346c:0098 zero both screen-sized bitmaps before the
	// starfield goes up, so nothing shows around or through it.
	_gfx->clearScreenAndPriBuffer();
	initStarfieldPosition();
	initFullScreenStarfield();
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	_enterpriseR3.pos = Point3(0, 0, 0);
	// 346c:005d passes 0x100 to FUN_2407_09f4 (346c:0060), turning the ship so it
	// leaves across the camera axis rather than along it; the heading and speed are
	// set each frame below.
	_enterpriseR3.matrix = initSpeedMatrixForXZMovement(Angle(r3Radians(0x100)), initMatrix());
	_enterpriseR3.objectType = kR3ObjectShip;
	_enterpriseR3.bitmap = nullptr;
	addR3(&_enterpriseR3);
	bool shipShown = true;

	// The camera sits 2000 ahead and 500 to the side along the ship's axes.
	_starfieldPosition = _enterpriseR3.pos + matrixMult(Point3(500, 0, 2000), _enterpriseR3.matrix);

	// 346c:02ef copies the ship's position into the burst and 346c:02f5 makes it a
	// billboard; here it is a centered sprite.
	Sprite warp;
	_gfx->addSprite(&warp);
	warp.setBitmap(new StubBitmap(0, 0));
	warp.setXYAndPriority(_starfieldRect.left + _starfieldRect.width() / 2,
	                      _starfieldRect.top + _starfieldRect.height() / 2, 15);
	warp.drawMode = 2;

	for (int frame = 0; frame < 64; frame++) {
		if (_system->getEventManager()->shouldQuit())
			break;

		if (frame == 44)
			_sound->playSoundEffectIndex(kSfxWarp);

		if (frame == 52 && shipShown) {	// gone to warp
			delR3(&_enterpriseR3);
			shipShown = false;
		}

		if (frame >= 48) {
			Common::MemoryReadStreamEndian *stream =
			    _resource->loadFile(Common::String::format("warp%02d.bmp", frame - 48), 0, false);
			if (stream != nullptr)
				warp.setBitmap(stream);
		}

		// The ship turns back one unit a frame for 48 frames (FUN_2407_09f4 with -1).
		// The heading is set from the frame count rather than accumulated, as Angle
		// holds 1/256 of a radian.
		if (frame < 48) {
			_enterpriseR3.matrix = initSpeedMatrixForXZMovement(Angle(r3Radians(0x100 - frame - 1)), initMatrix());
			Point3 velocity = matrixMult(Point3(0, 0, 100), _enterpriseR3.matrix);
			_enterpriseR3.speed = Point3_Short(velocity.x, velocity.y, velocity.z);
		}

		faceCameraAtEnterprise();

		updateStarfieldAndShips(false);

		TrekEvent event;
		do {
			if (!popNextEvent(&event))
				break;
		} while (event.type != TREKEVENT_TICK);

		_gfx->drawAllSprites();
		_system->updateScreen();
	}

	if (shipShown)
		delR3(&_enterpriseR3);
	// The ship arrives at the origin, facing the system's planet (FUN_346c_0006).
	_enterpriseR3.pos = Point3(0, 0, 0);
	_enterpriseR3.matrix = initMatrix();
	_enterpriseR3.objectType = kR3ObjectShip;
	initStarfieldPosition();
	_gfx->delSprite(&warp);
	_gfx->toggleMouse(true);
}

// FUN_3383_027e. The marker follows the cursor between systems; click, Enter,
// space or F1/F2 commits to it.
int StarTrekEngine::chooseStarMapDestination() {
	removeBridgeActors();

	_gfx->fadeoutScreen();
	_gfx->setBackgroundImage("starmap");
	_gfx->copyBackgroundScreen();
	_system->updateScreen();
	_system->delayMillis(10);
	// The bridge priority plane is still loaded and the star map screen has none
	// of its own, so flatten it the way showRepublicMap() does for veng9.
	_gfx->setPri(15);

	Sprite marker;
	_gfx->addSprite(&marker);
	marker.setBitmap(_resource->loadBitmapFile("circle"));
	marker.drawMode = 2;

	int chosen = nearestStarMapSystem(_gfx->getMousePos());
	// The DOS build sets the marker to the system's own coordinates; the circle
	// bitmap carries the offsets that center it. Its draw priority is 14, one
	// below the cursor's (3383:02dc when the sprite is built, 3383:03e5 when it
	// moves).
	marker.setXYAndPriority(starMapPositions[chosen].x, starMapPositions[chosen].y, 14);

	_gfx->replaceMouseBitmap("cross");
	_gfx->drawAllSprites();
	_gfx->fadeinScreen();

	bool done = false;
	while (!done && !_system->getEventManager()->shouldQuit()) {
		TrekEvent event;
		if (!popNextEvent(&event))
			continue;

		switch (event.type) {
		case TREKEVENT_TICK:
			_gfx->drawAllSprites();
			_system->updateScreen();
			break;
		case TREKEVENT_MOUSEMOVE: {
			int nearest = nearestStarMapSystem(_gfx->getMousePos());
			if (nearest != chosen) {
				chosen = nearest;
				marker.setXYAndPriority(starMapPositions[chosen].x, starMapPositions[chosen].y, 14);
			}
			break;
		}
		case TREKEVENT_LBUTTONDOWN:
		case TREKEVENT_RBUTTONDOWN:
			done = true;
			break;
		case TREKEVENT_KEYDOWN:
			switch (event.kbd.keycode) {
			case Common::KEYCODE_RETURN:
			case Common::KEYCODE_KP_ENTER:
			case Common::KEYCODE_SPACE:
			case Common::KEYCODE_F1:
			case Common::KEYCODE_F2:
				done = true;
				break;
			default:
				break;
			}
			break;
		default:
			break;
		}
	}

	_gfx->fadeoutScreen();
	_gfx->delSprite(&marker);

	_gfx->clearScreenAndPriBuffer();
	_gfx->copyBackgroundScreen();
	_gfx->fadeinScreen();
	playWarpAnimation();
	_gfx->fadeoutScreen();

	restoreBridgeScreen();
	// The map hands the cursor to the helm (11dc:26c8 calls FUN_11dc_033a with 1).
	setBridgeControlMode(true);
	_gfx->drawAllSprites();
	_gfx->fadeinScreen();

	return chosen;
}

void StarTrekEngine::showStarMap() {
	int16 destination = (int16)chooseStarMapDestination();

	// Setting course anywhere but where the mission wants you brings trouble down
	// on the ship; the caller sees the mismatch and calls the encounter in
	// (FUN_11dc_330a spawns (rand & 3) + 1 ships).
	_currentPlanet = destination;
	chooseBridgePlanetSurface(destination);
	if (destination != _targetPlanet)
		return;

	switch (_targetPlanet) {
	case kPlanetPollux:
		_bridgeSequenceToLoad = kSeqArrivedAtPolluxV;
		break;
	case kPlanetBetaMyamid:
		_bridgeSequenceToLoad = kSeqStartElasiPirateBattle;
		break;
	case kPlanetArk7:
		_bridgeSequenceToLoad = kSeqStartRomulanBattle;
		break;
	case kPlanetHarlequin:
		_bridgeSequenceToLoad = kSeqFightElasiShipsAndContactMudd;
		break;
	case kPlanetDigifal:
		// Arriving does not start anything - the chapter opened when the one before
		// it ended - it sets Taraz on his way, and he is thirty ticks behind
		// (3f59:0417 tests the arrival, 3f59:0423 arms him).
		_featherTarazDue = true;
		_featherTarazDelay = FEATHER_TARAZ_DELAY;
		break;
	case kPlanetHrakkour:
		_bridgeSequenceToLoad = kSeqStartMissionTrial;
		break;
	case kPlanetAlphaProxima:
		// This shouldn't be called for Mission 6 (sins)
		break;
	}
}

void StarTrekEngine::showMissionStartEnterpriseFlyby(Common::String sequence, Common::String name) {
	// Ship and camera each run along a straight line, the ship the faster and
	// starting behind, from the two tables FUN_11dc_39a7 fills (11dc:39e8 through
	// 11dc:3a2a, 11dc:3a0c, 11dc:39ee).
	int32 shipStart[3] = { 0, 0, 0 };
	int32 shipStep[3] = { 125, 0, 0 };
	static const int32 cameraStart[3] = { 1974, 0, 720 };
	static const int32 cameraStep[3] = { 100, 0, 0 };
	const int frames = 150;			// 11dc:3c88
	// The bridge is back from here, the camera riding the ship for the rest.
	const int exteriorFrames = 105;		// 11dc:3c78
	const int titleShownFrame = 65;		// 11dc:3c38
	const int titleHiddenFrame = 96;	// 11dc:3c58

	// A fresh planet for the chapter (FUN_2d4b_0d14).
	chooseBridgePlanetSurface(kPlanetNone);
	_sound->playMidiMusicTracks(MIDITRACK_11);
	_sound->stopAllVocSounds();		// 11dc:39d3
	_sound->playVoc("bridloop");		// 11dc:39d8

	// Nothing here is the player's to point at, and the DOS build blanks the
	// pointer's bitmap for the same reason.
	_gfx->toggleMouse(false);

	removeBridgeActors();

	_gfx->clearScreenAndPriBuffer();
	initStarfieldPosition();
	initFullScreenStarfield();
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	_enterpriseR3.matrix = initSpeedMatrixForXZMovement(Angle(M_PI / 2), initMatrix());
	_enterpriseR3.objectType = kR3ObjectShip;
	_enterpriseR3.destroyed = false;
	_enterpriseR3.bitmap = nullptr;
	resetR3FlightControls(&_enterpriseR3);
	addR3(&_enterpriseR3);

	Sprite title;
	_gfx->addSprite(&title);
	title.setBitmap(new StubBitmap(0, 0));
	title.setXYAndPriority(160, 60, 14);	// 11dc:3aa1..11dc:3aad
	bool titleShown = false;

	for (int frame = 0; frame < frames; frame++) {
		if (_system->getEventManager()->shouldQuit())
			break;

		for (int i = 0; i < 3; i++)
			_enterpriseR3.pos[i] = shipStart[i] + shipStep[i] * frame;

		if (frame == exteriorFrames) {
			restoreBridgeScreen();
			// The ship carries on from where the shot leaves it, under way.
			shipStart[0] = _enterpriseR3.pos.x;
			shipStep[0] = setEnterpriseCruiseThrottle();
		}

		if (frame < exteriorFrames) {
			for (int i = 0; i < 3; i++)
				_starfieldPosition[i] = cameraStart[i] + cameraStep[i] * frame;

			faceCameraAtEnterprise();
		} else {
			_starfieldPosition = _enterpriseR3.pos;
			_someMatrix = _enterpriseR3.matrix;
		}

		if (frame == titleShownFrame && !titleShown) {
			// The card is read out as it comes up: 11dc:3b73 plays the flyby's own
			// speech file and only then is the title sprite registered (11dc:3b7f,
			// appended to the sprite list at 3227:00f4). The name is the one the
			// caller passed, DEM0\FLYBY and its siblings, which playSpeech() resolves
			// under voc/; only the CD release ships that tree.
			if ((getFeatures() & GF_CDROM) && !sequence.empty())
				_sound->playSpeech(sequence);

			Common::MemoryReadStreamEndian *stream = _resource->loadFile(name + ".bmp", 0, false);
			if (stream != nullptr) {
				Bitmap *bitmap = new Bitmap(stream);
				bitmap->xoffset = bitmap->width / 2;
				bitmap->yoffset = bitmap->height / 2;
				title.setBitmap(bitmap);
				titleShown = true;
			}
		} else if (frame == titleHiddenFrame && titleShown) {
			title.setBitmap(new StubBitmap(0, 0));
			titleShown = false;
		}

		if (frame >= exteriorFrames)
			updateActorAnimations();
		updateStarfieldAndShips(false);
		if (frame >= exteriorFrames)
			drawTacticalScope();

		TrekEvent event;
		do {
			if (!popNextEvent(&event))
				break;
		} while (event.type != TREKEVENT_TICK);

		_gfx->drawAllSprites();
		_system->updateScreen();

		// The shot is not necessarily faded in when it starts, so it fades in as it
		// runs (1da2:0e6c).
		if (frame > 2)
			_gfx->incPaletteFadeLevel();
	}

	_gfx->delSprite(&title);
	delR3(&_enterpriseR3);
	_enterpriseR3.objectType = kR3ObjectShip;

	// FUN_11dc_3b21 ends the shot at frame 150 with FUN_11dc_033a(1): the mission
	// starts with the cursor flying the ship.
	setBridgeControlMode(true);
	_gfx->toggleMouse(true);
}

void StarTrekEngine::startBattle(Common::String enemyShip) {
	if (_bridgeShipCount >= ARRAYSIZE(_bridgeShipR3))
		return;

	// It appears where the Enterprise is, up to 1024 off on each world axis at
	// random, facing along the world's z axis (FUN_2f0d_0e49).
	Point3 at = _enterpriseR3.pos;
	for (int i = 0; i < 3; i++)
		at[i] += (64 - (getRandomWord() & 0x7f)) * 16;
	R3 *ship = &_bridgeShipR3[_bridgeShipCount];
	addBridgeShip(ship, enemyShip, at);
	if (ship->objectType != kR3ObjectShip)	// the description file would not load
		return;

	ship->shieldsRequested = 1;
	ship->weaponsRequested = 1;
	ship->retreating = 0;
	ship->cloakPhase = 0;

	_bridgeShipCount++;

	setBridgeControlMode(true);

	_enterpriseState.underAttack = true;
	_battle.active = true;
}

// FUN_2f0d_03f3 then FUN_2f0d_3129, the one place the DOS build pairs them
// (3c13:0284, 3c13:0289); the recharge below is 11dc:2d1e. FUN_2f0d_3129 clears
// the emergency power flag first (2f0d:312f), so the reserve is there to be asked
// for again.
void StarTrekEngine::standDownEnterprise() {
	_emergencyPower.active = 0;
	removeR3Projectiles();
	_enterpriseR3.shieldsRequested = 0;
	_enterpriseR3.weaponsRequested = 0;
	setBridgeMouseCursor();
	_bridgeRepairTarget = kR3RepairNone;
	for (int i = 0; i < NUM_R3_SIDES; i++)
		_enterpriseR3.shields[i].charge = _enterpriseR3.shields[i].maxCharge;
	for (int i = 0; i < kR3NumSystems; i++)
		_enterpriseR3.systems[i].charge = _enterpriseR3.systems[i].maxCharge;
}

// Ships break off at half hull; that is the Elasi pirates surrendering (3cb2:0490).
// FUN_2f0d_043c leaves DS:0x5a set while any slot still holds a ship, and the
// chapters close a battle on that (3ddd:03c1).
bool StarTrekEngine::battleIsOver() {
	if (_bridgeShipCount == 0)
		return false;

	// The drill is decided on hull alone, and FUN_3c13_0181 tests its opponent
	// before its own ship, so a frame in which both cross half hull is a win. Both
	// tests are strict, against a halving that rounds down (3c13:0187, 3c13:01e6),
	// and read the one opponent out of the first ship slot (DS:0xb708).
	if (_battle.endsOnOwnDamage) {
		const R3System &enemyHull = _bridgeShipR3[0].systems[kR3SystemHull];
		if (enemyHull.charge < (enemyHull.maxCharge >> 1))
			return true;

		const R3System &ownHull = _enterpriseR3.systems[kR3SystemHull];
		if (ownHull.charge < (ownHull.maxCharge >> 1)) {
			_battle.lost = true;
			return true;
		}
		return false;
	}

	for (int i = 0; i < _bridgeShipCount; i++) {
		R3 *ship = &_bridgeShipR3[i];
		if (ship->systems[kR3SystemHull].charge * 2 <= ship->systems[kR3SystemHull].maxCharge)
			ship->retreating = 1;
		if (ship->objectType != kR3ObjectNone && ship->retreating == 0)
			return false;
	}
	return true;
}

void StarTrekEngine::wrongDestinationRandomEncounter() {
	_randomEncounterType = _randomSource.getRandomNumberRng(1, 3);

	switch (_randomEncounterType) {
	case kRandomEncounterKlingon:
		_resource->setTxtFileName("klingon");
		break;
	case kRandomEncounterRomulan:
		_resource->setTxtFileName("romulan");
		break;
	case kRandomEncounterElasi:
		_resource->setTxtFileName("elasi");
		break;
	default:
		break;
	}

	// One to four ships. The Romulan encounter is as likely to be a cloaked Klingon,
	// and the Elasi come in three variants.
	int count = _randomSource.getRandomNumberRng(1, 4);
	for (int i = 0; i < count; i++) {
		switch (_randomEncounterType) {
		case kRandomEncounterKlingon:
			startBattle("klingon");
			break;
		case kRandomEncounterRomulan:
			startBattle(_randomSource.getRandomBit() ? "romulan" : "ckling");
			break;
		case kRandomEncounterElasi: {
			// The Elasi send one of three ships, drawn at random.
			const char *const ships[] = { "orion", "pirate1", "mpirate" };
			startBattle(ships[_randomSource.getRandomNumber(ARRAYSIZE(ships) - 1)]);
			break;
		}
		default:
			break;
		}
	}

	_enterpriseState.underAttack = true;
	// Three or more attackers get the heavier bridge music. The choice is on the
	// number of ships drawn, not on who sent them: 11dc:3473 tests the count
	// stored at 11dc:3351, not the encounter type in DS:0x5c.
	_sound->loadMusicFile(count >= 3 ? "bridgeb" : "bridge");

	// The ships are up before anyone speaks. The DOS build seeds a counter with ten
	// (11dc:333d) and hands the bridge FUN_11dc_3499, which spends the frames
	// counting it down (11dc:34a9) and pumping the event queue (11dc:34ae), so the
	// crew notice the encounter ten frames after it appears.
	waitBridgeTicks(10);

	showTextboxBridge(kBridgeTalkerChekov, 0);
	showTextboxBridge(kBridgeTalkerSpock, 1);

	// Who reports the ships depends on who sent them, but the line always comes up
	// in Sulu's box: 11dc:3509 picks the name and 11dc:3535 pushes his position for
	// all three.
	const char *reporter = "Mr. Sulu";
	if (_randomEncounterType == kRandomEncounterKlingon)
		reporter = "Mr. Spock";
	else if (_randomEncounterType == kRandomEncounterElasi)
		reporter = "Captain Kirk";
	showTextbox(reporter, _resource->getLoadedText(2), 122, 116, 176, 0);

	showTextboxBridge(kBridgeTalkerScotty, 3);
	_sound->playSoundEffectIndex(kSfxHailing);
	showTextboxBridge(kBridgeTalkerUhura, 4);
	showTextboxBridge(kBridgeTalkerKirk, 5);

	// The one header for all three is "Captain" (11dc:35c2); only the portrait
	// changes with who hailed (11dc:35cd, 11dc:35d5, 11dc:35dd).
	const char *portrait = "romula";
	if (_randomEncounterType == kRandomEncounterKlingon)
		portrait = "klg1";
	else if (_randomEncounterType == kRandomEncounterElasi)
		portrait = "pira";
	showBridgeScreenTalkerWithMessage(6, "Captain", portrait);

	_sound->playMidiMusicTracks(MIDITRACK_2, kLoopTypeRepeat);
	_sound->playSoundEffectIndex(kSfxRedAlert);
}

// FUN_11dc_371c in the DOS build, whose argument is the shape to show rather than a
// sequence to run - chapter 2 asks for the Masada (3cb2:058f), chapter 3 for Ark 7
// (3ddd:062b), chapter 4 for the Harlequin derelict (3e8d:0769) and chapter 7 for
// the Republic (40e6:00d7).
void StarTrekEngine::orbitPlanetSequence(int shapeId) {
	// The ship counts as in orbit from the moment the shot starts (11dc:372d), and
	// nothing in flight survives into it.
	removeR3Projectiles();
	_enterpriseState.inOrbit = true;

	_gfx->fadeoutScreen();
	_gfx->toggleMouse(false);
	removeBridgeActors();
	_gfx->clearScreenAndPriBuffer();
	initFullScreenStarfield();
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	// The shape hangs off the system's planet and not off the camera: 11dc:3750
	// reads the planet's own position at DS:0xbf7e, which is the object FUN_2d4b_0c65
	// builds at startup (2d4b:0cbb).
	if (hasR3(&_bridgeBillboardR3))
		delR3(&_bridgeBillboardR3);
	_bridgeBillboardR3 = R3();
	_bridgeBillboardR3.pos = _bridgePlanetR3.pos + Point3(-1000, 1000, -5000);
	_bridgeBillboardR3.matrix = initMatrix();
	_bridgeBillboardR3.objectType = kR3ObjectBillboard;	// 11dc:3797
	_bridgeBillboardR3.shapeId = shapeId;			// 11dc:379d
	_bridgeBillboardR3.boundRadius = 250;			// 11dc:37a3
	_bridgeBillboardR3.scale = 2;				// 11dc:37a9
	addR3(&_bridgeBillboardR3);

	// Camera and ship both look down the world's z axis, and she starts the whole run
	// plus twice the camera distance behind the shape (11dc:37d2, 11dc:37dd,
	// 11dc:3809 through 11dc:382b).
	_someMatrix = initMatrix();
	_enterpriseR3.matrix = initMatrix();
	_enterpriseR3.pos = _bridgeBillboardR3.pos;
	_enterpriseR3.pos.z -= 2 * _starfieldCameraDistance + ORBIT_APPROACH_RUN;
	resetR3FlightControls(&_enterpriseR3);	// 11dc:3801

	int32 step = ORBIT_APPROACH_STEP;
	for (int frame = 0; frame < ORBIT_APPROACH_FRAMES; frame++) {
		if (_system->getEventManager()->shouldQuit())
			break;

		// The camera rides her (11dc:3845) and the shot fades in as it runs
		// (11dc:3860), the planet turning under it as it does on the bridge
		// (11dc:387f).
		_starfieldPosition = _enterpriseR3.pos;
		_gfx->incPaletteFadeLevel();
		updateStarfieldAndShips(false);
		_gfx->drawAllSprites();
		_system->updateScreen();
		spinBridgePlanet();

		TrekEvent event;
		do {
			if (!popNextEvent(&event))
				break;
		} while (event.type != TREKEVENT_TICK);

		_enterpriseR3.pos.z += step;
		step -= 2;
	}

	_gfx->fadeoutScreen();
	restoreBridgeScreen();

	// She settles twice the viewscreen's own camera distance short of the shape,
	// which is what frames it there (11dc:38e6 restores the viewscreen before
	// 11dc:38ee reads its distance).
	_enterpriseR3.pos = _bridgeBillboardR3.pos;
	_enterpriseR3.pos.z -= 2 * _starfieldCameraDistance;
	_starfieldPosition = _enterpriseR3.pos;

	// The shape stays in space - FUN_11dc_371c never removes it - so the viewscreen
	// still holds it when the bridge comes back.
	updateStarfieldAndShips(false);
	_gfx->drawAllSprites();
	_gfx->toggleMouse(true);
	_gfx->fadeinScreen();
}

// The ship does not fly into orbit. Each way is a shot on the full screen with the
// ship placed for it, FUN_346c_048f in and FUN_346c_06c6 out, after which the
// bridge comes back on a set view. FUN_11dc_2741 in the DOS build.
void StarTrekEngine::orbitPlanet(bool enter, bool announce) {
	const char *enteringOrbitText = "#BRID\\B_333#Entering standard orbit.";
	const char *leavingOrbitText = "#BRID\\B_335#Leaving orbit.";

	// The shot runs at the views' own magnifications and the player's setting
	// comes back with the bridge: 11dc:274d saves it and 11dc:27c1 puts it back.
	int16 savedMagnification = _starfieldMagnification;

	_gfx->fadeoutScreen();
	_gfx->toggleMouse(false);
	removeBridgeActors();
	_gfx->clearScreenAndPriBuffer();
	initFullScreenStarfield();
	initStarfieldSprite(&_starfieldSprite, new StubBitmap(0, 0), _starfieldRect);

	removeR3Projectiles();
	_enterpriseR3.speed = Point3_Short(0, 0, 0);
	_enterpriseR3.objectType = kR3ObjectShip;
	_enterpriseR3.bitmap = nullptr;
	addR3(&_enterpriseR3);

	if (enter)
		playOrbitApproach();
	else
		playOrbitDeparture();

	delR3(&_enterpriseR3);
	_enterpriseR3.objectType = kR3ObjectShip;
	_enterpriseState.inOrbit = enter;

	restoreBridgeScreen();
	_starfieldMagnification = savedMagnification;
	_starfieldPosition = _enterpriseR3.pos;
	_someMatrix = _enterpriseR3.matrix;
	updateStarfieldAndShips(false);
	_gfx->drawAllSprites();
	_gfx->toggleMouse(true);
	_gfx->fadeinScreen();
	// Sulu announces the change only when the second argument is set (11dc:2797).
	if (announce)
		showTextboxBridge(kBridgeTalkerSulu, enter ? enteringOrbitText : leavingOrbitText);
}

// The frame body both orbit shots inline: 346c:059e or 346c:05a6 for the fade,
// 346c:05ab to redraw, then a spin until the tick counter moves.
void StarTrekEngine::drawOrbitShotFrame(bool fadingIn) {
	if (fadingIn)
		_gfx->incPaletteFadeLevel();
	else
		_gfx->decPaletteFadeLevel();
	updateStarfieldAndShips(false);

	TrekEvent event;
	do {
		if (!popNextEvent(&event))
			break;
	} while (event.type != TREKEVENT_TICK);

	_gfx->drawAllSprites();
	_system->updateScreen();
}

// The ship comes in past the planet with the camera off to one side turning to
// follow it, slowing all the way: 37 frames, the last five fading out
// (346c:04aa, 346c:04b5, 346c:04dd, 346c:0604).
void StarTrekEngine::playOrbitApproach() {
	const Point3 &planet = _bridgePlanetR3.pos;
	_enterpriseR3.pos = planet + Point3(550, 0, -2050);
	_enterpriseR3.matrix = initMatrix();
	_starfieldPosition = planet + Point3(900, 0, 0);
	_someMatrix = initMatrix();

	int32 step = 100;
	for (int frame = 0; frame < 37; frame++) {
		if (_system->getEventManager()->shouldQuit())
			break;

		_enterpriseR3.pos.z += step;
		step -= 2;

		faceCameraAtEnterprise();

		drawOrbitShotFrame(frame < 32);
	}
	_gfx->fadeoutScreen();

	parkEnterpriseInOrbit();
}

// In orbit the ship sits on the near side of the planet, 250 (346c:0639) beyond the clearance
// radius its cull uses (boundRadius, eleven times its size), turned a sixteenth of a
// circle to one side and pitched a thirty-second, with the helm at rest. That
// puts the planet low and to the left in the viewscreen.
void StarTrekEngine::parkEnterpriseInOrbit() {
	_enterpriseR3.pos = _bridgePlanetR3.pos - Point3(0, 0, _bridgePlanetR3.boundRadius + 250);
	Matrix matrix = initSpeedMatrixForXZMovement(Angle(r3Radians(0x40)), initMatrix());
	_enterpriseR3.matrix = initPitchMatrix(Angle(r3Radians(-0x20)), matrix);
	resetR3FlightControls(&_enterpriseR3);
}

// The ship sets off from beside the planet, facing along it, with the camera
// behind: a quarter turn over the first half, gathering way throughout. 64 frames,
// the last four fading out (346c:06e1, 346c:06ec, 346c:072b, 346c:0858). It is
// left at the same 25 it set off with (346c:0904), the throttle cleared on the
// way out (346c:08dc).
void StarTrekEngine::playOrbitDeparture() {
	const Point3 &planet = _bridgePlanetR3.pos;
	_enterpriseR3.pos = planet + Point3(-300, 0, -550);
	_enterpriseR3.matrix = initSpeedMatrixForXZMovement(Angle(M_PI / 2), initMatrix());
	_starfieldPosition = _enterpriseR3.pos - Point3(0, 0, 510);
	_someMatrix = initMatrix();

	int32 speed = 25;
	for (int frame = 0; frame < 64; frame++) {
		if (_system->getEventManager()->shouldQuit())
			break;

		if (frame < 32)
			_enterpriseR3.matrix = initSpeedMatrixForXZMovement(Angle(r3Radians(8)),
			                                                    _enterpriseR3.matrix);
		for (int i = 0; i < 3; i++)
			_enterpriseR3.pos[i] += _enterpriseR3.matrix[2][i].multToInt(speed);

		faceCameraAtEnterprise();

		drawOrbitShotFrame(frame < 60);
		speed += 4;
	}
	_gfx->fadeoutScreen();

	resetR3FlightControls(&_enterpriseR3);
	setR3Velocity(&_enterpriseR3, 25 << 16);
}

void StarTrekEngine::captainsLog() {
	const char *missionNames[] = {
		"Demon World",
		"Hijacked",
		"Love's Labor Jeopardized",
		"Another Fine Mess",
		"Feathered Serpent",
		"That Old Devil Moon",
		"Vengeance"
	};

	int totalPoints = 0;
	for (int i = 0; i < 7; i++)
		totalPoints += _missionPoints[i];

	Common::String captainsLogMessage = "";

	if (_lastMissionId > -1) {
		captainsLogMessage = Common::String::format(
			"#BRID\\C_007#We have earned %d point",
			totalPoints
		);

		if (totalPoints > 1)
			captainsLogMessage += "s";

		captainsLogMessage += " for the following recently completed missions:\n";

		for (int i = 6; i >= 0; i--) {
			captainsLogMessage += missionNames[i] + Common::String::format(":   %d point", _missionPoints[i]);
			if (_missionPoints[i] > 1)
				captainsLogMessage += "s";
			captainsLogMessage += ".\n\n";
		}
	} else {
		captainsLogMessage = "#BRID\\C_007#No recent missions have been completed.";
	}

	showTextboxBridge(kBridgeTalkerCaptainsLog, captainsLogMessage);
}

void StarTrekEngine::loadBridgeComputerTopics() {
	Common::MemoryReadStreamEndian *indexFile = _resource->loadFile("db.key");
	Common::String line;
	while (!indexFile->eos() && !indexFile->err()) {
		line = indexFile->readLine();
		if (line == "$")
			break;
		ComputerTopic topic;
		topic.fileName = line.substr(0, 7);
		topic.topic = line.substr(8);
		_computerTopics.push_back(topic);
	}
	delete indexFile;
}

void StarTrekEngine::handleBridgeComputer() {
	Common::String line;
	Common::String input = showComputerInputBox();
	if (input.size() < 3)
		return;

	char topics[10][8];
	int topicIndex = 0;

	memset(topics, 0, ARRAYSIZE(topics) * 8);

	for (Common::List<ComputerTopic>::const_iterator i = _computerTopics.begin(), end = _computerTopics.end(); i != end; ++i) {
		if (i->topic.hasPrefixIgnoreCase(input)) {
			memcpy(topics[topicIndex++], i->fileName.c_str(), i->fileName.size());
			if (topicIndex >= ARRAYSIZE(topics))
				break;
		}
	}

	showText(&StarTrekEngine::readTextFromFoundComputerTopics, (uintptr)topics, 20, 20, TEXTCOLOR_YELLOW, true, false, true);
}

} // End of namespace StarTrek
