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

#ifndef STARTREK_H
#define STARTREK_H

#include "common/events.h"
#include "common/list.h"
#include "common/ptr.h"
#include "common/hashmap.h"
#include "common/random.h"
#include "common/rect.h"
#include "common/scummsys.h"
#include "common/serializer.h"
#include "common/str.h"
#include "common/stream.h"
#include "common/system.h"
#include "common/util.h"

#include "engines/engine.h"

#include "math/cosinetables.h"
#include "math/sinetables.h"

#include "startrek/action.h"
#include "startrek/awaymission.h"
#include "startrek/graphics.h"
#include "startrek/items.h"
#include "startrek/object.h"
#include "startrek/sound.h"
#include "startrek/space.h"
#include "startrek/detection.h"


using Common::SharedPtr;
using Common::String;

namespace Common {
class MacResManager;
}

namespace StarTrek {

class StarTrekEngine;
class Room;
class Console;
class Resource;

typedef String(StarTrekEngine::*TextGetterFunc)(int, uintptr, String *);

const int SAVEGAME_DESCRIPTION_LEN = 30;

struct SavegameMetadata {
	uint32 version;
	char description[SAVEGAME_DESCRIPTION_LEN + 1];

	uint32 saveDate;
	uint16 saveTime;
	byte saveTimeSecs;
	uint32 playTime;

	::Graphics::Surface *thumbnail;

	void setSaveTimeAndDate(TimeDate time) {
		saveDate = ((time.tm_mday & 0xFF) << 24) | (((time.tm_mon + 1) & 0xFF) << 16) | ((time.tm_year + 1900) & 0xFFFF);
		saveTime = ((time.tm_hour & 0xFF) << 8) | ((time.tm_min) & 0xFF);
		saveTimeSecs = time.tm_sec & 0xFF;
	}

	int getDay() {
		return (saveDate >> 24) & 0xFF;
	}
	int getMonth() {
		return (saveDate >> 16) & 0xFF;
	}
	int getYear() {
		return saveDate & 0xFFFF;
	}
	int getHour() {
		return (saveTime >> 8) & 0xFF;
	}
	int getMinute() {
		return saveTime & 0xFF;
	}
};


const int MAX_MENUBUTTONS = 32;
const int TEXTBOX_WIDTH = 26;
const int TEXT_CHARS_PER_LINE = TEXTBOX_WIDTH - 2;
const int MAX_TEXTBOX_LINES = 12;

const int TEXT_INPUT_BUFFER_SIZE = 134;
const int MAX_TEXT_INPUT_LEN = 20;

const int MAX_BUFFERED_WALK_ACTIONS = 32;

const int MAX_BAN_FILES = 16;




enum kDebugLevels {
	kDebugSound = 1,
	kDebugGraphics,
	kDebugSavegame,
	kDebugSpace,
	kDebugGeneral,
};

enum GameMode {
	GAMEMODE_START = 0,
	GAMEMODE_BRIDGE,
	GAMEMODE_AWAYMISSION,
	GAMEMODE_BEAMDOWN,
	GAMEMODE_BEAMUP
};

enum TextDisplayMode {
	TEXTDISPLAY_WAIT = 0,  // Wait for input before closing text
	TEXTDISPLAY_SUBTITLES, // Automatically continue when speech is done
	TEXTDISPLAY_NONE       // No text displayed
};

enum TextColor {
	TEXTCOLOR_GREY   = 0x88,
	TEXTCOLOR_RED    = 0xa1,
	TEXTCOLOR_YELLOW = 0xb0,
	TEXTCOLOR_BLUE   = 0xc0
};

// Keeps track of data for a list of buttons making up a menu
struct Menu {
	Sprite sprites[MAX_MENUBUTTONS];
	uint16 retvals[MAX_MENUBUTTONS];
	uint32 disabledButtons;
	uint16 numButtons;
	int16 selectedButton;
	Menu *nextMenu;
};

// Special events that can be returned by handleMenuEvents.
// (Normally it returns the "retval" of a pressed button, which is positive.)
enum MenuEvent {
	MENUEVENT_RCLICK_OFFBUTTON = -4,
	MENUEVENT_ENABLEINPUT,          // Makes buttons selectable (occurs after a delay)
	MENUEVENT_RCLICK_ONBUTTON,
	MENUEVENT_LCLICK_OFFBUTTON
};

// Buttons for standard text display
enum TextButtons {
	TEXTBUTTON_CONFIRM = 0,
	TEXTBUTTON_SCROLLUP,
	TEXTBUTTON_SCROLLDOWN,
	TEXTBUTTON_PREVCHOICE,
	TEXTBUTTON_NEXTCHOICE,
	TEXTBUTTON_SCROLLUP_ONELINE,
	TEXTBUTTON_SCROLLDOWN_ONELINE,
	TEXTBUTTON_GOTO_TOP,
	TEXTBUTTON_GOTO_BOTTOM,
	TEXTBUTTON_SPEECH_DONE // "Virtual" button?
};

// Buttons for option menu (corresponding to button indices, not button retvals, which are
// different for some reason)
enum OptionMenuButtons {
	OPTIONBUTTON_TEXT,
	OPTIONBUTTON_SAVE,
	OPTIONBUTTON_LOAD,
	OPTIONBUTTON_ENABLEMUSIC,
	OPTIONBUTTON_DISABLEMUSIC,
	OPTIONBUTTON_ENABLESFX,
	OPTIONBUTTON_DISABLESFX,
	OPTIONBUTTON_QUIT
};

enum TrekEventType {
	TREKEVENT_TICK = 0, // DOS clock changes
	TREKEVENT_LBUTTONDOWN = 1,
	TREKEVENT_MOUSEMOVE = 2,
	TREKEVENT_LBUTTONUP = 3,
	TREKEVENT_RBUTTONDOWN = 4,
	TREKEVENT_RBUTTONUP = 5,
	TREKEVENT_KEYDOWN = 6
};

struct TrekEvent {
	TrekEventType type;
	Common::KeyState kbd;
	Common::Point mouse;
	uint32 tick;
};

struct ComputerTopic {
	Common::String fileName;
	Common::String topic;
};

struct EnterpriseState {
	bool underAttack;
	bool inOrbit;
	bool targetAnalysis;

	EnterpriseState() {
		underAttack = false;
		inOrbit = false;
		targetAnalysis = false;
	}
};

class Graphics;
class IWFile;
class Sound;

class StarTrekEngine : public ::Engine {
protected:
	// startrek.cpp
public:
	StarTrekEngine(OSystem *syst, const StarTrekGameDescription *gamedesc);
	~StarTrekEngine() override;

	friend class Console;

	Common::Error run() override;
	Common::Error runGameMode(int mode, bool resume);
	int startNewGame();
	void resetBattle();
	void resetGameForRestart();

	// Transporter room
	void runTransportSequence(const Common::String &name);

	// Bridge
	void initBridge(bool b);
	void loadBridge();
	void loadBridgeActors();
	void removeBridgeActors();
	void restoreBridgeScreen();
	void initBridgeViewscreenStarfield();
	void initFullScreenViewStarfield();
	void setStarfieldMagnification(int step);
	void setBridgeFullScreen(bool fullScreen);
	void drawTargetAnalysis(R3 *ship);
	void drawAnalysisBitmap(const Common::String &filename, byte shade = 0);
	void captureAnalysisPanels();
	void restoreAnalysisPanels();
	void drawTacticalScope();
	void advanceBridgeScannerLight();
	void cleanupBridge();
	void runBridge();
	void setBridgeMouseCursor();
	void setBridgeControlMode(bool controllingShip);
	void confineBridgeCursor();
	void moveBridgeCursorToStation(int dx, int dy);
	bool handleBridgeCursorKey(Common::KeyCode key);
	void playBridgeSequence(int sequenceId);
	void handleBridgeEvents();
	void waitBridgeTicks(int ticks);
	void handleBridgeComputer();
	void showMissionPerformance(int score, int scoreMax, int missionScoreTextId, int missionId);

	int _bridgeSequenceToLoad;

private:
	Common::String getSpeechSampleForNumber(int number);
	void showTextboxBridge(int talker, int textId);
	void showTextboxBridge(int talker, Common::String text);
	void showBridgeScreenTalkerWithMessage(int textId, Common::String talkerHeader, Common::String talkerId, bool removeTalker = true);
	void showBridgeScreenTalkerWithMessages(Common::String texts[], Common::String talkerHeader, Common::String talkerId, bool removeTalker = true);
	void showMissionStartEnterpriseFlyby(Common::String sequence, Common::String name);
	void queueBridgeEvent(int event, int arg = 0);
	void speakBridgeEvent();
	void startBattle(Common::String enemyShip);
	void standDownEnterprise();
	bool engageEmergencyPower();
	int chooseStarMapDestination();
	void playWarpAnimation();
	bool battleIsOver();
	void wrongDestinationRandomEncounter();
	void bridgeCrewAction(int crewId);
	void finishTrialDebrief();
	void updateFeatherEncounter();
	void provokeTaraz();
	bool contactTargetAction();
	void orbitPlanetSequence(int shapeId);
	void negotiateWithElasiCereth();
	void hailTheMasada();

	int16 _targetPlanet;
	int16 _currentPlanet;
	int _currentScreenTalker;
	bool _gameIsPaused;
	bool _hailedTarget;
	// Chapter 5A's one encounter, the three chapter words at DS:0xbf6c to DS:0xbf70:
	// whether Taraz is on his way, how long until he arrives, and whether he has
	// been given cause to fight.
	bool _featherTarazDue;
	int16 _featherTarazDelay;
	bool _featherTarazHostile;
	// Whether Spock has given chapter 6's briefing, the latch at DS:0xbf6c there.
	bool _sinsBriefingGiven;
	int _deadMasadaPrisoners;
	bool _beamDownAllowed;
	int _missionEndFlag;
	int16 _randomEncounterType;	// 1: Klingon, 2: Romulan, 3: Elasi
	int16 _lastMissionId;
	int16 _missionPoints[7];

public:
	void playMovie(Common::String filename);
	void playMovieMac(Common::String filename);

	uint16 getRandomWord();

	// awaymission.cpp
	void initAwayMission();
	void runAwayMission();
	void cleanupAwayMission();
	void loadRoom(const Common::String &missionName, int roomIndex);
	void initAwayCrewPositions(int warpEntryIndex);
	void handleAwayMissionEvents();
	void awayMissionLeftClick();
	/**
	 * Called on right-click (select action), or when certain actions are otherwise
	 * selected (checks whether to show inventory icon, etc)
	 */
	void awayMissionSelectAction(bool openActionMenu);
	void awayMissionUseObject(int16 clickedObject);
	void awayMissionGetLookOrTalk(int16 clickedObject);
	void unloadRoom();
	/**
	 * Similar to loadActorAnim, but scale is determined by the y-position in the room. The
	 * further up (away) the object is, the smaller it is.
	 */
	int loadActorAnimWithRoomScaling(int actorIndex, const Common::String &animName, int16 x, int16 y);
	Fixed8 getActorScaleAtPosition(int16 y);
	void addAction(const Action &action);
	void addAction(int8 type, byte b1, byte b2, byte b3);
	void handleAwayMissionAction();

	void checkTouchedLoadingZone(int16 x, int16 y);
	/**
	 * Updates any nonzero away mission timers, and invokes ACTION_TIMER_EXPIRED when any one
	 * reaches 0.
	 */
	void updateAwayMissionTimers();
	/**
	 * Returns true if the given position in the room is solid (not walkable).
	 * Reads from a ".map" file which has a bit for each position in the room, which is true
	 * when that position is solid.
	 */
	bool isPositionSolid(int16 x, int16 y);
	void loadRoomIndex(int roomIndex, int spawnIndex);

	Room *getRoom();

	// intro.cpp
private:
	void playIntro();
	void showCreditsScreen(R3 *creditsBuffer, int index, bool deletePrevious = true);
	/**
	 * Initializes an object to spawn at one position and move toward another position.
	 * @param ticks The number of ticks it should take for the object to reach the destination
	 */
	void initIntroR3ObjectToMove(R3 *r3, int16 srcAngle, int16 srcDepth, int16 destAngle, int16 destDepth, int16 ticks);
	void loadSubtitleSprite(int index, Sprite *sprite);

	// space.cpp (pseudo-3d)
	void initStarfieldPosition();
	void faceCameraAtEnterprise();
	void initStarfield(int16 x, int16 y, int16 width, int16 height, int16 viewHalfAngle);
	void addR3(R3 *r3);
	bool hasR3(R3 *r3);
	void delR3(R3 *r3);

	// Space combat
	bool loadR3ShipData(R3 *r3, const Common::String &shapeName);
	void updateEnterprise();
	void squareUpR3Matrices();
	void updateR3ShipCombat(R3 *ship);
	void steerR3Ship(R3 *ship);
	void runR3Maneuver(R3 *ship);
	void fireR3AtTarget(R3 *ship, const Point3 &toTarget, const Point3 &delta);
	void steerEnterpriseToCursor(int16 mouseX, int16 mouseY);
	void setEnterpriseThrottle(int ninths);
	int32 setEnterpriseCruiseThrottle();
	void resetR3FlightControls(R3 *ship);
	void rollEnterprise(int direction);
	void fireEnterpriseWeapons(bool torpedoes);
	void updateR3Power(R3 *ship);
	int findR3HitSide(const Point3 &local);
	bool damageR3SystemsFromSide(R3 *ship, int side, int16 damage);
	void damageR3Ship(R3 *ship, R3 *shot);
	bool fireR3Weapon(R3 *shooter, R3Weapon *weapon, R3System *bank, const Point3 *aim);
	bool fireR3Weapons(R3 *shooter, const Point3 &toTarget, const Point3 *aim);
	bool r3ProjectileHits(R3 *shot, R3 *ship);
	void turnR3ProjectileIntoHit(R3 *shot, R3 *ship);
	void updateR3Projectile(R3 *shot);
	void updateR3Ships();
	void updateR3Repairs(R3 *ship);
	void setR3Velocity(R3 *r3, int32 speed);
	void removeR3Projectiles();
	void initFullScreenStarfield();
	Bitmap *cachedR3Bitmap(const Common::String &name);
	void freeR3Caches();
	void loadStarBitmaps();
	void clearStarfieldPixels();
	void drawStarfield();
	void updateStarfieldAndShips(bool drawStatic);
	bool rollViewscreenStatic();
	void drawViewscreenStatic();
	R3 *placeR3InView(R3 *r3);
	void drawR3Shape(R3 *r3);
	void drawR3PhaserBeam(R3 *shot);
	void initR3AngleTables();
	int32 r3Atan2(int32 x, int32 z);
	int32 r3Acos(int32 ratio);
	void loadR3ShapeView(R3 *r3);
	void loadR3BillboardShape(R3 *r3);
	void loadR3Explosion(R3 *r3);
	void updateR3Cloak(R3 *r3);
	void applyR3Cloak(R3 *r3);
	const byte *getR3CloakMap(int index);
	void addBridgePlanet();
	void setBridgePlanetSurface(int16 seed, int16 planetClass);
	void chooseBridgePlanetSurface(int planet);
	void spinBridgePlanet();
	void addBridgeShip(R3 *r3, const Common::String &shapeName, const Point3 &pos);
	void removeBridgeShips();
	void freeR3ShapeView(R3 *r3);
	void renderR3Planet(R3 *r3);
	bool isR3InView(R3 *r3);

	Point3 constructPoint3ForStarfield(int16 x, int16 y, int16 z);
	Point3 matrixMult(const Matrix &weight, const Point3 &point);
	Point3 matrixMult(const Point3 &point, const Matrix &weight);
	int32 scaleSpacePosition(int32 x, int32 z);

	/**
	 * Creates an identity matrix
	 */
	Matrix initMatrix();
	Matrix initSpeedMatrixForXZMovement(Angle angle, const Matrix &matrix);
	Matrix initPitchMatrix(Angle angle, const Matrix &matrix);


	// actors.cpp (handles actors and animations)
public:
	void initActors();
	/**
	 * Set an actor's animation, position, and scale.
	 */
	int loadActorAnim(int actorIndex, const Common::String &animName, int16 x, int16 y, Fixed8 scale);
	void loadBanFile(const Common::String &name);
	/**
	 * Tries to make an actor walk to a position.
	 * Returns true if successful in initiating the walk.
	 */
	bool actorWalkToPosition(int actorIndex, const Common::String &animFile, int16 srcX, int16 srcY, int16 destX, int16 destY);
	void updateActorAnimations();

	/**
	 * ".BAN" files relate to drawing background animations, ie. flashing computer lights.
	 * "renderBanBelowSprites()" does the work of drawing it, while
	 * "renderBanAboveSprites()" redraws sprites above them if necessary.
	 */
	void renderBanBelowSprites();
	void renderBan(byte *screenPixels, byte *bgPixels, int banFileIndex);
	void renderBanAboveSprites();
	void removeActorFromScreen(int actorIndex);
	void removeDrawnActorsFromScreen();
	void drawActorToScreen(Actor *actor, const Common::String &animName, int16 x, int16 y, Fixed8 scale, bool addSprite);
	void releaseAnim(Actor *actor);
	void initStandAnim(int actorIndex);
	void updateActorPositionWhileWalking(Actor *actor, int16 x, int16 y);
	/**
	 * Chooses a value for the actor's speed and direction, based on a source position and
	 * a destination position it's walking to.
	 */
	void chooseActorDirectionForWalking(Actor *actor, int16 srcX, int16 srcY, int16 destX, int16 destY);
	/**
	 * Returns true if an actor can walk directly from a source position to a destination
	 * position without running into unwalkable terrain.
	 */
	bool directPathExists(int16 srcX, int16 srcY, int16 destX, int16 destY);

	int findObjectAt(int x, int y);
	int findObjectAt(Common::Point p) {
		return findObjectAt(p.x, p.y);
	}
	/**
	 * Loads a bitmap for the animation frame with the given scale.
	 */
	Bitmap *loadAnimationFrame(const Common::String &filename, Fixed8 scale);

	/**
	 * Called when the "get" action is first selected. Returns a selected object.
	 * This behaves like other menus in that it holds game execution, but no actual menu pops
	 * up; it just waits for the player to select something on the screen.
	 */
	int selectObjectForUseAction();
	Common::String getCrewmanAnimFilename(int actorIndex, const Common::String &basename);
	/**
	 * Checks whether to change the mouse bitmap to have the red outline.
	 */
	void updateMouseBitmap();
	/**
	 * Checks whether to walk a crewman to a hotspot (the last one obtained from
	 * a "findObjectAt" call).
	 */
	bool walkActiveObjectToHotspot();
	/**
	 * Return true if an object is unselectable with the given action?
	 */
	bool isObjectUnusable(int objectIndex, int action);
	/**
	 * When a crewman is collapsed, they get once a timer reaches 0.
	 */
	void updateCrewmanGetupTimers();
	void showInventoryIcons(bool showItem);
	void hideInventoryIcons();
	int showInventoryMenu(int x, int y, bool restoreMouse);
	void initStarfieldSprite(Sprite *sprite, Bitmap *bitmap, const Common::Rect &rect);
	Bitmap *scaleBitmap(Bitmap *bitmap, Fixed8 scale);
	/**
	 * This takes a row of an unscaled bitmap, and copies it to a row of a scaled bitmap.
	 * This was heavily optimized in the original game (manually constructed an unrolled
	 * loop).
	 */
	void scaleBitmapRow(byte *src, byte *dest, uint16 origWidth, uint16 scaledWidth);

	// events.cpp
public:
	/**
	 * Checks for all events, and updates Star Trek's event queue if queueEvents is set.
	 * This does not account for "tick" events (getNextEvent/popNextEvent handle that).
	 */
	void pollEvents(bool queueEvents = true);
	void waitForNextTick(bool queueEvents = true);
	void initializeEventsAndMouse();
	/**
	 * Returns false if there is no event waiting. If "poll" is true, this always returns
	 * something (waits until an event occurs if necessary).
	 */
	bool getNextEvent(TrekEvent *e, bool poll = true);
	void removeNextEvent();
	bool popNextEvent(TrekEvent *e, bool poll = true);
	void trackCursorKey(const Common::Event &event);
	void trackRollKey(const Common::Event &event);
	void moveMouseFromKeyboard();
	void addEventToQueue(const TrekEvent &e);

	Common::EventManager *getEventMan() {
		return _eventMan;
	}

private:
	Common::List<TrekEvent> _eventQueue;
	bool _mouseMoveEventInQueue;
	bool _tickEventInQueue;
	uint32 _frameStartMillis;


	// textbox.cpp
public:
	/**
	 * Gets one line of text (does not include words that won't fit).
	 * Returns position of text to continue from, or nullptr if done.
	 */
	const char *getNextTextLine(const char *text, char *line, int lineWidth);
	/**
	 * Draw a line of text to a standard bitmap (NOT a "TextBitmap", whose pixel array is
	 * an array of characters, but an actual standard bitmap).
	 */
	void drawTextLineToBitmap(const char *text, int textLen, int x, int y, Bitmap *bitmap);

	Common::String centerTextboxHeader(Common::String headerText);
	void getTextboxHeader(Common::String *headerTextOutput, Common::String speakerText, int choiceIndex);
	/**
	 * Text getter for showText which reads from an rdf file.
	 * Not really used, since it would require hardcoding text locations in RDF files.
	 * "readTextFromArrayWithChoices" replaces this.
	 */
	Common::String readTextFromRdf(int choiceIndex, uintptr data, Common::String *headerTextOutput);

	/**
	 * Shows text with the given header and main text. A positive maxTextLines also
	 * queues an ACTION_TALK carrying that count.
	 */
	void showTextbox(Common::String headerText, const Common::String &mainText, int xoffset, int yoffset, byte textColor, int maxTextLines);

	Common::String skipTextAudioPrompt(const Common::String &str);
	/**
	 * Plays an audio prompt, if it exists, and returns the string starting at the end of the
	 * prompt.
	 */
	Common::String playTextAudio(const Common::String &str);

	/**
	 * @param rclickCancelsChoice   If true, right-clicks return "-1" as choice instead of
	 *                              whatever was selected.
	 */
	int showText(TextGetterFunc textGetter, uintptr var, int xoffset, int yoffset, int textColor, bool loopChoices, int maxTextLines, bool rclickCancelsChoice);

	/**
	 * Returns the number of lines this string will take up in a textbox.
	 */
	int getNumTextboxLines(const Common::String &str);
	Common::String putTextIntoLines(const Common::String &text);

	/**
	 * Creates a blank textbox in a TextBitmap, and initializes a sprite to use it.
	 */
	TextBitmap *initTextSprite(int *xoffsetPtr, int *yoffsetPtr, byte textColor, int numTextLines, bool withHeader, Sprite *sprite);
	/**
	 * Draws the "main" text (everything but the header at the top) to a TextBitmap.
	 */
	void drawMainText(TextBitmap *bitmap, int numTextLines, int numTextboxLines, const Common::String &text, bool withHeader);

	Common::String readLineFormattedText(TextGetterFunc textGetter, uintptr var, int choiceIndex, TextBitmap *textBitmap, int numTextboxLines, int *numLines);

	/**
	 * Text getter for showText which reads choices from an array of pointers.
	 * Last element in the array must be an empty string.
	 */
	Common::String readTextFromArray(int choiceIndex, uintptr data, Common::String *headerTextOutput);
	/**
	 * Similar to above, but shows the choice index when multiple choices are present.
	 * Effectively replaces the "readTextFromRdf" function.
	 */
	String readTextFromArrayWithChoices(int choiceIndex, uintptr data, Common::String *headerTextOutput);
	String readTextFromIdArrayWithChoices(int choiceIndex, uintptr data, Common::String *headerTextOutput);
	Common::String readTextFromFoundComputerTopics(int choiceIndex, uintptr data, Common::String *headerTextOutput);

	Common::String showCodeInputBox();
	Common::String showComputerInputBox();
	void redrawTextInput();
	void addCharToTextInputBuffer(char c);
	/**
	 * Shows a textbox that the player can type a string into.
	 */
	Common::String showTextInputBox(int16 arg0, int16 arg2, const Common::String &headerText);
	void initTextInputSprite(int16 arg0, int16 arg2, const Common::String &headerText);
	void cleanupTextInputSprite();

private:
	char _textInputBuffer[TEXT_INPUT_BUFFER_SIZE];
	int16 _textInputCursorPos;
	char _textInputCursorChar;
	Sprite _textInputSprite;

	// menu.cpp
public:
	/**
	 * Returns the index of the button at the given position, or -1 if none.
	 */
	int getMenuButtonAt(Sprite *sprites, int numSprites, int x, int y);
	/**
	 * This chooses a sprite from the list to place the mouse cursor at. The sprite it chooses
	 * may be, for example, the top-leftmost one in the list. Exact behaviour is determined by
	 * the "mode" parameter.
	 *
	 * If "containMouseSprite" is a valid index, it's ensured that the mouse is contained
	 * within it. "mode" should be -1 in this case.
	 */
	void chooseMousePositionFromSprites(Sprite *sprites, int numSprites, int spriteIndex, int mode);
	/**
	 * Draws or removes the outline on menu buttons when the cursor hovers on them, or leaves
	 * them.
	 */
	void drawMenuButtonOutline(Bitmap *bitmap, byte color);
	void showOptionsMenu(int x, int y);
	void showBridgeMenu(Common::String menu, int x, int y);
	void handleBridgeMenu(int menuEvent);
	void showStarMap();
	void orbitPlanet(bool enter, bool announce);
	void drawOrbitShotFrame(bool fadingIn);
	void playOrbitApproach();
	void playOrbitDeparture();
	void parkEnterpriseInOrbit();
	void captainsLog();

	/**
	 * Show the "action selection" menu, ie. look, talk, etc.
	 */
	int showActionMenu();
	/**
	 * Loads a .MNU file, which is a list of buttons to display.
	 */
	void loadMenuButtons(String mnuFilename, int xpos, int ypos);
	/**
	 * Sets which buttons are visible based on the given bitmask.
	 */
	void setVisibleMenuButtons(uint32 bits);
	/**
	 * Disables the given bitmask of buttons.
	 */
	void disableMenuButtons(uint32 bits);
	void enableMenuButtons(uint32 bits);
	/**
	 * This returns either a special menu event (negative number) or the retval of the button
	 * clicked (usually an index, always positive).
	 */
	int handleMenuEvents(uint32 ticksUntilClickingEnabled, bool inTextbox);
	/**
	 * Variant of handleMenuEvents used while a line of speech plays with no textbox on
	 * screen, so with no menu buttons to highlight or to click.
	 */
	int handleSpeechOnlyEvents(uint32 ticksUntilClickingEnabled);
	void unloadMenuButtons();

	/**
	 * Sets the mouse bitmap based on which action is selected.
	 */
	void chooseMouseBitmapForAction(int action, bool withRedOutline);
	void showQuitGamePrompt(int x, int y);
	void showGameOverMenu();
	/**
	 * This can be called from startup or from the options menu.
	 * On startup, this tries to load the setting without user input.
	 */
	void showTextConfigurationMenu(bool fromOptionMenu);

	int loadTextDisplayMode();
	void saveTextDisplayMode(int value);

	/**
	 * Show the republic map, only used in mission 7.
	 */
	void showRepublicMap(int16 arg0, int16 turbolift);
	/**
	 * Checks the mouse position to return and index for the area selected.
	 */
	int getRepublicMapAreaAtMouse();
	/**
	 * Same as above, but returns 6 or 7 as error conditions (can't reach due to radiation
	 * or wrong turbolift).
	 */
	int getRepublicMapAreaOrFailure(int16 turbolift);


private:
	int16 _textDisplayMode;
	uint32 _textboxVar2;
	uint16 _textboxVar6;
	bool _textboxHasMultipleChoices;
	Menu *_activeMenu;
	// Saved value of StarTrekEngine::_keyboardControlsMouse when menus are up
	bool _keyboardControlsMouseOutsideMenu;

	// saveload.cpp
public:
	bool showSaveMenu();
	bool showLoadMenu();

	bool saveGame(int slot, Common::String desc);
	bool loadGame(int slot);

	/**
	 * Call this after loading "saveOrLoadMetadata" to load all the data pertaining to game
	 * execution.
	 */
	bool saveOrLoadGameData(Common::SeekableReadStream *in, Common::WriteStream *out, SavegameMetadata *meta);
	void saveLoadR3(Common::Serializer &ser, R3 *r3);

	Common::String getSavegameFilename(int slotId) const;

	// detection.cpp
public:
	const StarTrekGameDescription *_gameDescription;
	uint32 getFeatures() const;
	Common::Platform getPlatform() const;
	uint8 getGameType() const;
	Common::Language getLanguage() const;

	// _screenName = _missionName + _roomIndex
	Common::String getScreenName() const {
		return _missionName + (char)(_roomIndex + '0');
	}

	// Variables
public:
	int _gameMode;
	int _lastGameMode;
	bool _resetGameMode;
	bool _restartGame;

	// NOTE: this has a different meaning than the original game. When non-empty, a new
	// room load is triggered, as opposed to original behaviour where this was only read
	// when "loadRoom" was called.
	Common::String _missionToLoad;
	int _roomIndexToLoad;
	int _spawnIndexToLoad;

	Common::String _missionName;
	int _roomIndex;
	Common::MemoryReadStreamEndian *_mapFile;
	Fixed16 _playerActorScale;

	// Queue of "actions" (ie. next frame, clicked on object) for away mission or bridge
	Common::Queue<Action> _actionQueue;

	AwayMission _awayMission;
	bool _warpHotspotsActive;
	int16 _activeWarpHotspot;
	int16 _activeDoorWarpHotspot;
	int16 _lookActionBitmapIndex;

	Item _itemList[NUM_OBJECTS];

	Actor _actorList[NUM_ACTORS];
	Actor *const _kirkActor;
	Actor *const _spockActor;
	Actor *const _mccoyActor;
	Actor *const _redshirtActor;

	// ".BAN" files provide extra miscellaneous animations in the room, ie. flashing
	// pixels on computer consoles, or fireflies in front of the screen.
	Common::MemoryReadStreamEndian *_banFiles[MAX_BAN_FILES];
	uint16 _banFileOffsets[MAX_BAN_FILES];

	Sprite _inventoryIconSprite;
	Sprite _itemIconSprite;

	// Certain hotspots store a position value where objects must walk to before
	// interacting with them. After calling "findObjectAt", these values are updated.
	bool _objectHasWalkPosition;
	Common::Point _objectWalkPosition;

	// Actions to perform after a crewman finishes walking to a position.
	// Room-specific code can specify that a specific action of type
	// "ACTION_FINISHED_WALKING" occurs after moving a crewman somewhere.
	Action _actionOnWalkCompletion[MAX_BUFFERED_WALK_ACTIONS];
	bool _actionOnWalkCompletionInUse[MAX_BUFFERED_WALK_ACTIONS];

	// _clockTicks is based on DOS interrupt 1A, AH=0; read system clock counter.
	// Updates 18.206 times every second.
	uint32 _clockTicks;
	uint32 _frameIndex;
	uint32 _roomFrameCounter; // Resets to 0 on loading a room

	bool _musicEnabled;
	bool _sfxEnabled;
	uint16 _word_467a6;
	uint16 _musicWorking;
	bool _sfxWorking;
	bool _finishedPlayingSpeech;

	bool _mouseControllingShip;

	// True only while the main bridge view drains its events, so pollEvents
	// clamps the cursor out of the viewscreen there but leaves the star map,
	// the computer and the menus, which run their own loops, the full screen.
	bool _confineBridgeCursor;

	// While this is clear, the cursor keys do not move the pointer, and the module
	// that cleared it consumes them itself (DS:0x2e0, tested at 18a9:074a).
	bool _keyboardControlsMouse;

	// The cursor key being held, its press tick and whether it changed since the
	// mouse was last moved from it.
	Common::KeyCode _heldCursorKey;
	bool _heldCursorKeyChanged;
	uint32 _heldCursorKeyTick;

	bool _inQuitGameMenu;
	bool _showSubtitles;

	byte _byte_45b3c;

	// Pseudo-3D / starfield stuff
	Sprite _starfieldSprite;
	Sprite _tacticalScopeSprite;
	Sprite _bridgeScannerSprite;
	int16 _bridgeScannerStep;	// how far along the console the running light is
	Star _starList[NUM_STARS];
	Bitmap *_starBitmaps[NUM_STARS];
	Bitmap *_r3ScratchBitmap;
	Common::HashMap<Common::String, R3ShapeView> _r3ViewCache;
	Common::HashMap<Common::String, Bitmap *> _r3BitmapCache;
	Bitmap *_planetBitmaps[PLANET_LODS];
	Point3 _starfieldPosition;
	int16 _r3TanTable[EIGHTH_TURN + 1];		// Fixed14 tangent, zero to an eighth turn
	int16 _r3CosTable[QUARTER_TURN + 1];		// Fixed14 cosine, zero to a quarter turn
	byte *_planetTexture;
	byte *_planetData;
	int32 _planetTextureKey;
	int32 _starfieldCameraDistance;	// how far the camera sits from the viewport
	int16 _starfieldCenterX, _starfieldCenterY;
	int16 _starfieldHalfWidth, _starfieldHalfHeight;
	Common::Rect _starfieldRect;
	// How much the starfield in use magnifies, as DS:0x66 holds it.
	int16 _starfieldMagnification;
	R3 _enterpriseR3;
	R3 _r3Projectiles[32]; // every shot in flight, from either side
	R3 *_r3LastTargetHit;
	byte *_r3CloakMaps[9];
	int _bridgeRepairTarget;
	// The battle in progress on the bridge. reset() clears everything but lost,
	// which the end sequence reads once the battle is torn down.
	struct BridgeBattle {
		bool active;
		int endSequence;
		bool endsOnOwnDamage;
		bool lost;
		void reset();
	} _battle;
	// Scott's reserve: while it is running it adds perFrame to the Enterprise's
	// power every frame (2f0d:10e3) until framesLeft is spent (2f0d:10e7). The
	// reload pair is what the next engagement gets, and grows with the campaign;
	// FUN_2f0d_30d9 seeds it from main at startup (2f0d:30df, 252f:0128).
	struct EmergencyPower {
		int16 active;
		int32 framesLeft;
		int16 perFrame;
		int16 reloadPerFrame;
		int16 reloadFrames;
		void reset();
	} _emergencyPower;
	int _enterpriseRollKey;
	bool _bridgeFullScreen;
	byte *_analysisPanelBackup;
	// Raised by the combat model during the redraw and spoken once it is done.
	struct {
		int event;
		int arg;
	} _bridgeEvents[4];
	int _bridgeEventCount;
	bool _enterpriseStatsLoaded;
	R3 _bridgePlanetR3;
	// The named shape an approach shot shows. It is not taken off afterwards, so the
	// viewscreen keeps showing it once the bridge is back.
	R3 _bridgeBillboardR3;
	R3 _bridgeShipR3[4];	// a random encounter brings up to four
	int _bridgeShipCount;
	int16 _bridgePlanetSpin;
	R3 *_r3List[NUM_SPACE_OBJECTS];
	R3 *_orderedR3List[NUM_SPACE_OBJECTS];
	Matrix _starPositionMatrix;
	Matrix _someMatrix;
	float _flt_50898;

	Graphics *_gfx;
	Sound *_sound;
	IWFile *_iwFile;
	Resource *_resource;

	EnterpriseState _enterpriseState;

private:
	int leftClickEvent();
	int rightClickEvent();
	int mouseMoveEvent();
	int lookupNextAction(const int *lookupArray, int action);
	void loadBridgeComputerTopics();
	void bridgeLeftClick();

	Common::RandomSource _randomSource;
	// Kept apart from _randomSource: generating one surface draws thousands of
	// numbers, which would swamp the sequence the rest of the game uses.
	Common::RandomSource _planetRandom;
	Math::SineTable _sineTable;
	Math::CosineTable _cosineTable;
	Room *_room;
	Common::List<ComputerTopic> _computerTopics;
};

// Static function
bool saveOrLoadMetadata(Common::SeekableReadStream *in, Common::WriteStream *out, SavegameMetadata *meta);

} // End of namespace StarTrek

#endif
