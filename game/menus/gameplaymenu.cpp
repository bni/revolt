/*
 *  Revolt - a remaster of the classic Bullfrog game "Syndicate".
 *
 *   Copyright (C) 2005  Stuart Binge  <skbinge@gmail.com>
 *   Copyright (C) 2005  Joost Peters  <joostp@users.sourceforge.net>
 *   Copyright (C) 2006  Trent Waddington <qg@biodome.org>
 *   Copyright (C) 2006  Tarjei Knapstad <tarjei.knapstad@gmail.com>
 *   Copyright (C) 2007  Davor Ocelic <docelic@mail.inet.hr>
 *   Copyright (C) 2010, 2024-2025  Benoit Blancard <benblan@users.sourceforge.net>
 *   Copyright (C) 2010  Bohdan Stelmakh <chamel@users.sourceforge.net>
 *
 *   This program is free software: you can redistribute it and/or
 *  modify it under the terms of the GNU General Public License as 
 *  published by the Free Software Foundation, either version 3 of the
 *  License, or (at your option) any later version.
 *
 *   This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of 
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 *  See the GNU General Public License for more details.
 *
 *   You should have received a copy of the GNU General Public License
 *  along with this program. If not, see <https://www.gnu.org/licenses/>. 
 * 
 */

#include "gameplaymenu.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <sstream>

#include "fs-engine/appcontext.h"
#include "fs-engine/gfx/animationmanager.h"
#include "fs-engine/sound/musicmanager.h"
#include "fs-engine/sound/soundmanager.h"
#include "menus/gamemenuid.h"
#include "fs-engine/menus/fliplayer.h"
#include "fs-kernel/model/vehicle.h"
#include "fs-kernel/mgr/missionmanager.h"
#include "fs-kernel/model/shot.h"
#include "core/gamecontroller.h"
#include "core/gamesession.h"

#ifdef _WIN32
// windows.h defines min/max as macros, which would break std::min/std::max.
#define NOMINMAX
#include <windows.h>
#endif

const uint32_t GameplayMenu::kDoublePressMs = 400;
const uint32_t GameplayMenu::kMapClickDeferMs = 80;
const int GameplayMenu::kAgentNamePanelHeight = HudLayout::kStatusBarHeight;
const int GameplayMenu::kAgentNamePanelGap = 0;

//! Maximum number of fixed simulation steps processed in a single frame. Caps
//! catch-up after a stall so the simulation cannot spiral (a value of 5 allows
//! catching up 200 ms).
static constexpr uint32_t kMaxSimStepsPerFrame = 5;

//! Raw step applied to each IPA effect byte for one mouse wheel notch (~10%).
//! Working in raw units avoids the rounding drift a percentage round-trip has.
static constexpr int kIpaWheelStep = 26;

//! Horizontal padding (in pixels) between the clock/pause text and the bar
//! edges. The bars themselves sit flush against the top screen edge.
static constexpr int kClockPadding = 4;
//! Width of the tiling banner/dotted background sprite (1798).
static constexpr int kBannerSpriteWidth = 64;
//! When false, the squad leader's name no longer flashes yellow. The
//! alternating-font wiring is kept intact so flipping this re-enables it.
static constexpr bool kBlinkLeaderName = false;

GameplayMenu::GameplayMenu(fs_eng::MenuManager *m) :
Menu(m, fs_game_menus::kMenuIdGameplay, fs_game_menus::kMenuIdDebrief),
tick_count_(0), sim_elapsed_(0),
drawHintYellowRect_(false),
hintTimer_(1200, false), hintColorTimer_(200, false), hintSpaceTimer_(500, false),
mission_(nullptr), selection_(), target_(nullptr),
mm_renderer_(Point2D{0, 0}), warningTimer_(20000)
{
    cursorOnShow_ = kGameplayCursor;
    pan_accum_x_ = 0.0f;
    pan_accum_y_ = 0.0f;
    pan_vel_x_ = 0.0f;
    pan_vel_y_ = 0.0f;
    isPanning_ = false;
    tabHeld_ = false;
    isLeftButtonDown_ = false;
    isRightButtonDown_ = false;
    last_motion_x_ = 0;
    last_motion_y_ = 0;
    ipa_chng_.ipa_chng = -1;
    ipaWheelAccum_ = 0.0f;
    pendingMapClick_.active = false;
    canPlayPoliceWarnSound_ = true;
    lastSelectionTick_ = 0;
    resetPendingWeapons();
}

/*!
 * Initialize the screen position centered on the squad leader.
 */
void GameplayMenu::initRenderers() {
    // Init renderers
    map_renderer_.init(mission_, &selection_);
    mm_renderer_.init(mission_, mission_->getSquad()->hasScanner(), missionPalette_);
    centerMinimapOnLeader();
}

/*!
 * Declares the minimum game viewport and rebuilds the rectangle table for the
 * active layout.
 *
 * The classic layout defines the minimum game viewport and therefore the
 * maximum display scale. Declaring it unconditionally keeps the scale
 * independent of the active layout: cycling layouts, or hiding the HUD, never
 * rescales the game. The system then
 * recomputes the game size, and only afterwards are the components placed using
 * the final size (building the modern layout before the viewport is finalised
 * left it laid out for the wrong screen).
 */
void GameplayMenu::applyHudLayout() {
    HudLayout classic = HudLayout::makeClassic();
    int minWidth = 0, minHeight = 0;
    classic.requiredViewport(minWidth, minHeight);
    g_System.setMinGameViewport(minWidth, minHeight);
    g_System.setNativeAspectRatio(true);

    rebuildHudLayout();
}

/*!
 * Rebuilds the rectangle table for the active layout using the current game
 * size, without touching the viewport. Called when the game size changes
 * (e.g. Page Up/Down scale changes) so the HUD stays correctly placed.
 */
void GameplayMenu::rebuildHudLayout() {
    switch (hudLayoutMode_) {
        case HudLayoutMode::kModern:
            hud_layout_ = HudLayout::makeModern(g_System.getGameWidth(),
                                                g_System.getGameHeight());
            break;
        case HudLayoutMode::kClassic:
            hud_layout_ = HudLayout::makeClassic();
            break;
        case HudLayoutMode::kHidden:
            hud_layout_ = HudLayout::makeHidden();
            break;
        default:
            break;
    }

    mm_renderer_.setScreenPosition(hud_layout_.part(HudPart::Minimap).pos);
}

/*!
 * Advances to the next HUD layout (Backspace).
 */
void GameplayMenu::cycleHudLayout() {
    int next = (static_cast<int>(hudLayoutMode_) + 1) %
               static_cast<int>(HudLayoutMode::kCount);
    hudLayoutMode_ = static_cast<HudLayoutMode>(next);
    g_Ctx.setHudLayout(next);
    applyHudLayout();
}

/*!
 * Shows or hides the agent-name panels above the cards in the modern HUD.
 * The new value is persisted to user.conf.
 */
void GameplayMenu::toggleAgentNames() {
    showAgentNames_ = !showAgentNames_;
    g_Ctx.setHudNames(showAgentNames_);
}

/*!
 * Shows or hides the NC date/time clock in the top-right corner.
 * The new value is persisted to user.conf.
 */
void GameplayMenu::toggleGameTime() {
    showGameTime_ = !showGameTime_;
    g_Ctx.setHudTime(showGameTime_);
}

/*!
 * Called before the menu is first shown.
 * Place to do some initializing.
 */
bool GameplayMenu::handleBeforeShow() {
    // Build the HUD placement for the configured layout. applyHudLayout() also
    // declares the minimum viewport and recomputes the game size before placing
    // the components, so the layout matches the final screen.
    int mode = g_Ctx.getHudLayout();
    if (mode < 0 || mode >= static_cast<int>(HudLayoutMode::kCount)) {
        mode = 0;
    }
    hudLayoutMode_ = static_cast<HudLayoutMode>(mode);
    showAgentNames_ = g_Ctx.isHudNames();
    showGameTime_ = g_Ctx.isHudTime();
    applyHudLayout();

    mission_ = g_missionCtrl.mission();
    mission_->start(g_gameCtrl.weaponManager());
    // Initialise the selection with only the squad leader (setSquad selects the
    // first selectable agent); the player picks the rest.
    selection_.setSquad(mission_->getSquad());
    selection_.setMission(mission_);

    // init menu internal state
    isButtonSelectAllPressed_ = false;
    updateSelectAll();

    // set graphic palette
    missionPalette_ = mission_->map()->getTileManager()->getPalette();
    g_SpriteMgr.setPalette(missionPalette_);

    highlightLeaderMarker();
    updateMarkersPosition();

    initRenderers();

    isPlayerShooting_ = false;
    isPanning_ = false;
    tabHeld_ = false;
    isLeftButtonDown_ = false;
    isRightButtonDown_ = false;

    // Register event handlers
    handleAgentDied_ = EventManager::listen<fs_knl::AgentDiedEvent>(this, &GameplayMenu::onAgentDiedEvent);
    handleWeaponSelected_ = EventManager::listen<fs_knl::ShootingWeaponSelectedEvent>(this, &GameplayMenu::onShootingWeaponSelectedEvent);
    handleAgentWarned_ = EventManager::listen<fs_knl::PoliceWarningEmittedEvent>(this, &GameplayMenu::onPoliceWarningEmittedEvent);
    handleMissionEnded_ = EventManager::listen<fs_knl::MissionEndedEvent>(this, &GameplayMenu::onMissionEndedEvent);

    // play game track
    g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongAssassinate, true);
    
    menu_manager_->resetSinceMouseDown();

    return true;
}

int GameplayMenu::isMousePositionScrollonX(Point2D point) {
    if (point.x < 5) {
        return -1;
    } else if (point.x > g_System.getGameWidth() - 5) {
        return 1;
    }

    return 0;
}

int GameplayMenu::isMousePositionScrollonY(Point2D point) {
    if (point.y < 5) {
        return -1;
    } else if (point.y > g_System.getGameHeight() - 5) {
        return 1;
    }

    return 0;
}

/*!
 * Returns true when the given game-coordinate point is over the in-game HUD.
 * @param point the mouse position in game coordinates
 */
bool GameplayMenu::isPointerOverHud(const Point2D &point) const {
    if (hud_layout_.contains(point)) {
        return true;
    }

    // The agent-name panels are extra HUD elements only present in the modern
    // layout; treat them as HUD so they don't trigger edge panning either.
    if (hudLayoutMode_ == HudLayoutMode::kModern && showAgentNames_) {
        for (size_t a = 0; a < fs_knl::Squad::kMaxSlot; ++a) {
            Point2D pos, size;
            agentNamePanelRect(a, pos, size);
            if (point.x >= pos.x && point.x < pos.x + size.x &&
                point.y >= pos.y && point.y < pos.y + size.y) {
                return true;
            }
        }
    }

    return false;
}

void GameplayMenu::agentNamePanelRect(size_t slot, Point2D &pos, Point2D &size) const {
    const HudPartRect &card = hud_layout_.agentSlot(slot);
    size = {card.size.x, kAgentNamePanelHeight};
    pos = {card.pos.x, card.pos.y - kAgentNamePanelHeight - kAgentNamePanelGap};
}

/*!
 * @brief 
 * @param point 
 */
void GameplayMenu::updateCursorFromTarget(const Point2D &point) {
    bool inrange = false;
    target_ = nullptr;

    const bool overHud = isPointerOverHud(point);

    if (!overHud) {
        for (size_t i = 0; mission_ && i < mission_->numPeds(); ++i) {
            fs_knl::PedInstance *p = mission_->ped(i);
            // The player's own agents are never click targets. A left click on
            // one of them is a group move: the selected agents disperse around
            // the clicked tile, it must not become a self-follow.
            if (p->isOurAgent()) {
                continue;
            }
            if (p->isAlive() && p->isDrawable()) {
                Point2D topLeftPt = { 10,
                    (1 + p->tileZ()) * fs_eng::Tile::kTileHeight/3 - 
                    p->offZ() * fs_eng::Tile::kTileHeight/3 / 128};

                if (map_renderer_.isMouseHovering(point, *p, topLeftPt, {21, 34})) {
                    // mouse pointer is on the object, so it's the new target
                    target_ = p;
                    inrange = selection_.isTargetInRange(mission_, target_);
                    break;
                }
            }
        }

        if (target_ == nullptr) {
            for (size_t i = 0; mission_ && i < mission_->numVehicles(); ++i) {
                fs_knl::Vehicle *v = mission_->vehicle(i);
                // TrainHead cannot be selected to prevent player from putting agents in it
                if (v->isAlive() && v->getType() != fs_knl::Vehicle::kVehicleTypeTrainHead) {
                    // The pick box is the vehicle's current sprite frame
                    // (per type and orientation, `Vehicle::refreshSize`),
                    // centred on the object anchor and shifted up by its z.
                    const int pickW = v->sizeX();
                    const int pickH = v->sizeY();
                    Point2D topLeftPt = { pickW / 2,
                        pickH / 2 - 6 + v->tileZ() * fs_eng::Tile::kTileHeight / 3 };

                    if (map_renderer_.isMouseHovering(point, *v, topLeftPt, {pickW, pickH})) {
                        target_ = v;
                        inrange = selection_.isTargetInRange(mission_, target_);
                        break;
                    }
                }
            }
        }

        if (target_ == nullptr) {
            for (size_t i = 0; mission_ && i < mission_->numWeaponsOnGround(); ++i) {
                fs_knl::WeaponInstance *w = mission_->weaponOnGround(i);

                if (w->isDrawable()) {
                    Point2D topLeftPt = { 10, -4 + w->tileZ() * fs_eng::Tile::kTileHeight/3
                            + w->offZ() * fs_eng::Tile::kTileHeight/3 / 128};
                
                    if (map_renderer_.isMouseHovering(point, *w, topLeftPt, {20, 15})) {
                        target_ = w;
                        break;
                    }
                }
            }
        }
    }

    if (target_) {
        if (target_->is(fs_knl::MapObject::kNaturePed) ||
            target_->is(fs_knl::MapObject::kNatureVehicle)) {
            if (inrange)
                g_System.useTargetRedCursor();
            else
                g_System.useTargetCursor();
        } else if (target_->is(fs_knl::MapObject::kNatureWeapon)) {
            g_System.usePickupCursor();
        }
    } else if (!overHud) {
            g_System.usePointerCursor();
    } else {
            g_System.usePointerYellowCursor();
    }
}

bool GameplayMenu::handleTick(uint32_t elapsed)
{
    tick_count_ += elapsed;

    if (!canPlayPoliceWarnSound_ && warningTimer_.update(elapsed)) {
        // wait an amount of time before allowing another warning
        canPlayPoliceWarnSound_ = true;
    }

    Point2D mousePos;
    g_System.getMousePos(mousePos);

    // Smooth panning from WASD/arrow keys and from the mouse touching a
    // screen edge. Velocity exponentially eases toward the target speed for
    // smooth acceleration and deceleration.
    static constexpr float kPanMaxSpeed = 1.0f;  // pixels per millisecond
    static constexpr float kPanSmooth   = 0.02f; // smoothing rate per ms (tau ~50ms)
    {
        float dx = 0.f, dy = 0.f;
        if (g_System.isKeyDown(fs_eng::kKeyCode_A) || g_System.isKeyDown(fs_eng::kKeyCode_Left))  dx -= 1.f;
        if (g_System.isKeyDown(fs_eng::kKeyCode_D) || g_System.isKeyDown(fs_eng::kKeyCode_Right)) dx += 1.f;
        if (g_System.isKeyDown(fs_eng::kKeyCode_W) || g_System.isKeyDown(fs_eng::kKeyCode_Up))    dy -= 1.f;
        if (g_System.isKeyDown(fs_eng::kKeyCode_S) || g_System.isKeyDown(fs_eng::kKeyCode_Down))  dy += 1.f;

        // Mouse touching a screen edge pans with the same speed and smoothing,
        // except while the pointer is over a HUD component: clicking a HUD
        // widget near the edge should not scroll the map. With the HUD hidden
        // there are no components, so edge panning always applies.
        if (!isPointerOverHud(mousePos)) {
            dx += static_cast<float>(isMousePositionScrollonX(mousePos));
            dy += static_cast<float>(isMousePositionScrollonY(mousePos));
        }

        // Keep the target speed unit-length even if a key and the edge agree.
        dx = std::clamp(dx, -1.f, 1.f);
        dy = std::clamp(dy, -1.f, 1.f);

        float targetVx = dx * kPanMaxSpeed;
        float targetVy = dy * kPanMaxSpeed;

        // Exponential lerp: vel approaches target smoothly regardless of frame rate
        float alpha = 1.f - std::exp(-kPanSmooth * elapsed);
        pan_vel_x_ += alpha * (targetVx - pan_vel_x_);
        pan_vel_y_ += alpha * (targetVy - pan_vel_y_);

        if (std::fabs(pan_vel_x_) > 0.001f || std::fabs(pan_vel_y_) > 0.001f) {
            pan_accum_x_ += pan_vel_x_ * elapsed;
            pan_accum_y_ += pan_vel_y_ * elapsed;
            int ipx = static_cast<int>(pan_accum_x_);
            int ipy = static_cast<int>(pan_accum_y_);
            if (ipx != 0) { pan_accum_x_ -= ipx; }
            if (ipy != 0) { pan_accum_y_ -= ipy; }
            if (ipx != 0 || ipy != 0) {
                if (!map_renderer_.panBy(ipx, ipy)) {
                    pan_vel_x_ = 0.f;
                    pan_vel_y_ = 0.f;
                }
            }
        }
    }

    // Active pause: the mission simulation is frozen (agents, bullets, cars
    // and effects stop), but the NC world clock keeps running on the
    // strategic-menu budget (0xfc0, 168 frames/hour) so research and the
    // economy advance while the player plans. Panning and the HUD stay live.
    if (activePause_) {
        if (mission_->isRunning()) {
            g_gameCtrl.updateTime(elapsed, true);
        }
        // Only the leader's marker keeps animating, so it still blinks.
        animateLeaderMarker(elapsed);
        // The minimap is not ticked: its radar sweep, blinking circles and
        // follow-scrolling stay frozen.
        updateCursorFromTarget(mousePos);
        updateMissionHint(elapsed);
        return true;
    }

    // Fixed-timestep simulation. The mission is advanced in constant
    // increments, independent of the render frame rate, so that behaviour is
    // reproducible. Real elapsed time is accumulated and consumed in whole
    // steps; any leftover is kept for the next frame.
    const uint32_t tickMs = fs_knl::Mission::kSimulationTickMs;
    sim_elapsed_ += elapsed;
    uint32_t simSteps = 0;
    while (sim_elapsed_ >= tickMs) {
        // Dual-button Panic Mode: the original 0x11 handler is re-entered every
        // frame both mouse buttons remain held, so keep the IPA effects pinned.
        if (isLeftButtonDown_ && isRightButtonDown_) {
            selection_.boostPanicIPA();
        }
        mission_->handleTick(tickMs, tickMs);
        if (mission_->isRunning()) {
            mission_->stats()->incrMissionDuration(tickMs);
            // Original `process_day` (0x18810) runs every main-loop frame,
            // including during a mission, so the strategic day clock advances
            // with the simulation instead of only at mission end. This is the
            // single place mission time is fed to the clock; the end-of-mission
            // handler must not advance it again. The mission loop passes the
            // 0x3f0 budget (42 frames/hour).
            g_gameCtrl.updateTime(tickMs, false);
        }
        sim_elapsed_ -= tickMs;
        if (++simSteps >= kMaxSimStepsPerFrame) {
            // Drop the backlog after a long stall so the simulation cannot spiral.
            sim_elapsed_ = 0;
            break;
        }
    }
    if (simSteps > 0) {
        mission_->checkObjectives();
        updateMarkersPosition();
    }



    if (pendingMapClick_.active) {
        pendingMapClick_.elapsed += elapsed;
        if (pendingMapClick_.elapsed >= kMapClickDeferMs) {
            flushPendingMapClick();
        }
    }

    mm_renderer_.handleTick(elapsed);

    // IPA is updated once per fixed simulation step (see above).

    // If scrolling has happen, then update cursor
    updateCursorFromTarget(mousePos);

    updateMissionHint(elapsed);

    return true;
}

void GameplayMenu::handleRender() {
    map_renderer_.render();

    if (hud_layout_.isVisible()) {
        // Each HUD component is drawn independently: fill its own rectangle
        // black first, so the map shows through the spaces between components.
        for (size_t i = 0; i < static_cast<size_t>(HudPart::Count); ++i) {
            const HudPartRect &r = hud_layout_.part(static_cast<HudPart>(i));
            g_System.drawFillRect(r.pos, r.size.x, r.size.y, menu_manager_->kMenuColorBlack);
        }
        agt_sel_renderer_.render(selection_, mission_->getSquad(), missionPalette_, hud_layout_);
        drawSelectAllButton();
        drawMissionHint();
        drawWeaponSelectors();
        mm_renderer_.render(missionPalette_);
        drawAgentNames();
    }

    // The NC clock is drawn on top of any layout (unless disabled with Home).
    drawGameClock();
}

/*!
 * Draws the current NC date and time in the top-right corner, in the same
 * font and colours as the intro subtitles (bright blue ink, darker blue
 * outline). Format: `DDD YYNC HH:MM` (e.g. `001 85NC 18:00`).
 *
 * The clock sits on the same black/grey dotted bar as the agent-name panels,
 * flush in the top-right corner of the screen. When the mission is
 * active-paused, the "ACTIVE PAUSE" label gets its own dotted bar, flush in
 * the top-left corner.
 *
 * Every field has a fixed width up to year 99: the hour and minute are always
 * two characters (MM is a fixed placeholder, the clock only counts hours) and
 * the day is zero-padded to three. The year is the only variable-width field,
 * so the string only grows once it reaches 100.
 */
void GameplayMenu::drawGameClock() {
    fs_eng::Font *clockFont = menu_manager_->fonts().clockFont();
    if (clockFont == nullptr) {
        return;
    }

    // Glyphs are vertically centred in the status-bar-height dotted bar, which
    // is flush against the top screen edge.
    const int textY = (HudLayout::kStatusBarHeight - clockFont->textHeight()) / 2;
    const int screenWidth = g_System.getGameWidth();

    if (showGameTime_) {
        fs_knl::GameTime time = g_Session.currentTime();
        std::string clockStr;
        time.getTimeAsStr(clockStr);

        int clockWidth = clockFont->drawnTextWidth(clockStr);
        int barLeft = screenWidth - 2 * kClockPadding - clockWidth;

        drawClockBar({barLeft, 0}, screenWidth - barLeft);
        clockFont->drawText(screenWidth - kClockPadding - clockWidth, textY, clockStr);
    }

    if (activePause_) {
        std::string pauseStr = getMessage("GAME_ACTIVE_PAUSED");
        int pauseWidth = clockFont->drawnTextWidth(pauseStr);
        int barWidth = pauseWidth + 2 * kClockPadding;

        // Flush in the top-left corner.
        drawClockBar({0, 0}, barWidth);
        clockFont->drawText(kClockPadding, textY, pauseStr);
    }
}

/*!
 * Draws a black bar with the same grey dotting as the agent-name panels (and
 * the mission status banner). The 64px banner sprite 1798 tiles horizontally,
 * and the last tile is clipped to the bar width so the bar never overhangs.
 */
void GameplayMenu::drawClockBar(const Point2D &pos, int width) {
    g_System.drawFillRect(pos, width, HudLayout::kStatusBarHeight,
            missionPalette_[fs_eng::kPaletteGameColorBlack]);
    for (int x = 0; x < width; x += kBannerSpriteWidth) {
        int tileWidth = std::min(kBannerSpriteWidth, width - x);
        g_SpriteMgr.drawSpriteSubRect(1798, 0, 0, tileWidth, HudLayout::kStatusBarHeight,
                {pos.x + x, pos.y}, tileWidth, HudLayout::kStatusBarHeight);
    }
}

void GameplayMenu::handleLeave()
{
    g_System.setNativeAspectRatio(false);
    if (isPanning_) {
        isPanning_ = false;
        g_System.setRelativeMouseMode(false);
        g_System.showCursor();
    }

    g_MusicMgr.stopCurrentSong();

    // Remove handlers to prevent events coming after the end of mission
    EventManager::remove_listener(handleAgentDied_);
    EventManager::remove_listener(handleWeaponSelected_);
    EventManager::remove_listener(handleAgentWarned_);
    EventManager::remove_listener(handleMissionEnded_);

    selection_.clear();

    tick_count_ = 0;
    sim_elapsed_ = 0;
    target_ = nullptr;
    mission_ = nullptr;
    pan_accum_x_ = 0.0f;
    pan_accum_y_ = 0.0f;
    pan_vel_x_ = 0.0f;
    pan_vel_y_ = 0.0f;
    isPanning_ = false;
    tabHeld_ = false;
    isLeftButtonDown_ = false;
    isRightButtonDown_ = false;
    activePause_ = false;
    clearPendingOrders();
    resetPendingWeapons();
    ipa_chng_.ipa_chng = -1;
    pendingMapClick_.active = false;
}

void GameplayMenu::handleMouseMotion(Point2D point, [[maybe_unused]] uint32_t state) {
    // Panning with Tab + mouse or middle-mouse drag
    bool middleHeld = (state & kMouseMiddleButtonMask) != 0;
    bool shouldPan = tabHeld_ || middleHeld;

    if (shouldPan && !isPanning_) {
        panStartPos_ = {last_motion_x_, last_motion_y_};
        isPanning_ = true;
        pan_accum_x_ = 0.0f;
        pan_accum_y_ = 0.0f;
        g_System.hideCursor();
        // Relative mouse mode locks the OS cursor in place and delivers raw
        // deltas, bypassing screen-edge clamping and macOS Dock friction that
        // made downward panning feel sluggish.
        g_System.setRelativeMouseMode(true);
        last_motion_x_ = g_System.getGameWidth() / 2;
        last_motion_y_ = g_System.getGameHeight() / 2;
        // Skip this event: point is still an absolute position while
        // last_motion was just set to centre, so the delta would be garbage.
        return;
    } else if (!shouldPan && isPanning_) {
        stopPanning();
    }

    if (isPanning_) {
        // Use the untruncated float delta from the system and accumulate
        // sub-pixel remainders — same technique as WASD panning — to avoid
        // the jitter caused by truncating fractional game-pixel deltas at
        // higher display scales (e.g. 2× window → scale 0.5 → every other
        // raw mouse pixel was silently dropped).
        constexpr float kMousePanSpeed = 3.0f;
        float rawX, rawY;
        g_System.getLastMouseRelDelta(rawX, rawY);
        pan_accum_x_ += rawX * kMousePanSpeed;
        pan_accum_y_ += rawY * kMousePanSpeed;

        int ipx = static_cast<int>(pan_accum_x_);
        int ipy = static_cast<int>(pan_accum_y_);
        pan_accum_x_ -= ipx;
        pan_accum_y_ -= ipy;

        if (ipx != 0 || ipy != 0) {
            map_renderer_.panBy(ipx, ipy);
        }

        // Reset to centre so the next event's delta is computed correctly
        // (the system reports position as centre + raw delta in relative mode).
        last_motion_x_ = g_System.getGameWidth() / 2;
        last_motion_y_ = g_System.getGameHeight() / 2;
        return;
    }

    last_motion_x_ = point.x;
    last_motion_y_ = point.y;

    // locking mouse motion on ipa change until mouseup is recieved
    if (ipa_chng_.ipa_chng != -1 && menu_manager_->isMouseDragged()) {
        fs_knl::PedInstance *p = mission_->ped(ipa_chng_.agent_used);
        if (p->isAlive()) {
            uint8_t rawLevel = agt_sel_renderer_.getRawLevelAnyX(
                ipa_chng_.agent_used, point.x, hud_layout_);

            applyIPAFromBar(ipa_chng_.agent_used,
                static_cast<IPAStim::IPAType>(ipa_chng_.ipa_chng), rawLevel);
            return;
        } else
            ipa_chng_.ipa_chng = -1;
    }

    updateCursorFromTarget(point);

    if (isPointerOverHud(point) && isPlayerShooting_) {
        stopShootingEvent();
    }

    if (isPlayerShooting_) {
        // update direction for each shooting player
        fs_knl::TilePoint mapPt = map_renderer_.getTilePointFromMouse(point);
        if (getAimedAt(mapPt, target_)) {
            fs_knl::WorldPoint aimedAtLocW(mapPt);
            for (SquadSelection::Iterator it = selection_.begin(); it != selection_.end(); ++it) {
                fs_knl::PedInstance *pAgent = *it;
                if (pAgent->isUsingWeapon()) {
                    // If ped is currently shooting
                    // then update the action with new shooting target
                    pAgent->updateShootingTarget(aimedAtLocW);
                }
            }
        }
    }
}

bool GameplayMenu::handleMouseDown(Point2D point, int button)
{
    // Original func_2dd04 (make_packet): the physical mouse-button states
    // (`lbDisplay.MLeftButton` / `MRightButton`) are tracked every frame. When
    // both are held at once, the dual-button Panic Mode branch runs before any
    // other order: it cancels the pending click, stops shooting, and emits the
    // original process_action type 0x11 (`choose_best_weapon` plus the three
    // IPA effect bytes pushed to 0xFF).
    if (button == kMouseLeftButton) {
        isLeftButtonDown_ = true;
    } else if (button == kMouseRightButton) {
        isRightButtonDown_ = true;
    }

    if (isLeftButtonDown_ && isRightButtonDown_) {
        pendingMapClick_.active = false;
        if (isPlayerShooting_) {
            stopShootingEvent();
        }
        selection_.triggerPanicMode();
        return true;
    }

    if (isPointerOverHud(point)) {
        // Is control button pressed
        bool ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);

        // First check if player has clicked on agent selectors
        SelectorEvent selEvt;
        if (agt_sel_renderer_.hasClickedOnAgentSelector(point.x, point.y, hud_layout_, selEvt)) {
            switch (selEvt.eventType) {
            case SelectorEvent::kSelectAgent:
                // Handle agent selection. Click on an agent changes selection
                // to it. If control key is pressed, add or removes agent from
                // current selection.
                selectAgent(selEvt.agentSlot, ctrl);
                break;
            case SelectorEvent::kSelectIpa:
                ipa_chng_.ipa_chng = selEvt.IpaType;
                ipa_chng_.agent_used = selEvt.agentSlot;
                applyIPAFromBar(selEvt.agentSlot, selEvt.IpaType, selEvt.rawLevel);
                break;
            case SelectorEvent::kNone:
                break;
            }
        } else if (hud_layout_.part(HudPart::SelectAll).contains(point)) {
            // User clicked on the select all button
            selectAllAgents();
        } else if (hud_layout_.part(HudPart::Inventory).contains(point)) {
            // user clicked on the weapon selector
            handleClickOnWeaponSelector(point, button);
        } else if (hud_layout_.part(HudPart::Minimap).contains(point) && button == kMouseLeftButton) {
            handleClickOnMinimap(point);
        }
    } else {
        // User clicked on the map
        handleMouseDownOnMap(point, button);
    }

    return true;
}

/*!
 * The user has clicked on the weapon selector.
 * \param point Mouse coord
 * \param button Mouse button that was clicked
 */
void GameplayMenu::handleClickOnWeaponSelector(Point2D point, int button) {
    const HudPartRect &r = hud_layout_.part(HudPart::Inventory);
    uint8_t w_num = static_cast<uint8_t>((point.y - (r.pos.y + HudLayout::kInventoryHeaderHeight)) / 32 * 4
            + (point.x - r.pos.x) / 32);
    fs_knl::PedInstance *pLeader = selection_.leader();
    if (pLeader->isAlive()) {
        if (w_num < pLeader->numWeapons()) {
            if (button == kMouseLeftButton) {
                // Button 1 : selection/deselection of weapon for all selection
                handleWeaponSelection(w_num);
            } else {
                // Button 3 : drop weapon from selected agent inventory
                pLeader->addActionPutdown(w_num, false);
            }
        }
    }
}

void GameplayMenu::setIPAForAgent(size_t slot, IPAStim::IPAType ipa_type, uint8_t rawLevel) {
    fs_knl::PedInstance *ped = mission_->ped(slot);
    if (ped->isDead())
        return;

    ped->setIPAEffectRaw(ipa_type, rawLevel);
}

/*!
 * @brief Applies the amount chosen on an agent's IPA bar. If the agent is
 * selected, every selected agent gets the amount, otherwise only that agent.
 * Dead agents are ignored.
 * @param slot The slot of the agent whose bar was used
 * @param ipa_type The IPA level to change
 * @param rawLevel The new raw effect byte (0..255)
 */
void GameplayMenu::applyIPAFromBar(size_t slot, IPAStim::IPAType ipa_type, uint8_t rawLevel) {
    if (selection_.isAgentSelected(slot)) {
        for (size_t i = 0; i < fs_knl::Squad::kMaxSlot; ++i) {
            if (selection_.isAgentSelected(i)) {
                setIPAForAgent(i, ipa_type, rawLevel);
            }
        }
    } else {
        setIPAForAgent(slot, ipa_type, rawLevel);
    }
}

/*!
 * @brief Adjusts all three IPA levels of every selected agent up or down.
 *
 * Each bar is moved from its own current player-set level (effect) so the
 * wheel acts as a relative nudge, clamped to the raw 0..255 range.
 * Non-selected agents and dead agents are left untouched.
 * @param delta Raw amount added to each IPA effect (may be negative)
 */
void GameplayMenu::adjustSelectionIPA(int delta) {
    if (delta == 0) {
        return;
    }

    static const IPAStim::IPAType kTypes[] = {
        IPAStim::Adrenaline, IPAStim::Perception, IPAStim::Intelligence };

    for (SquadSelection::Iterator it = selection_.begin(); it != selection_.end(); ++it) {
        fs_knl::PedInstance *pAgent = *it;
        if (pAgent == nullptr || !pAgent->isAlive()) {
            continue;
        }

        for (IPAStim::IPAType type : kTypes) {
            IPAStim *pStim = nullptr;
            switch (type) {
                case IPAStim::Adrenaline:   pStim = &pAgent->adrenaline();   break;
                case IPAStim::Perception:   pStim = &pAgent->perception();   break;
                case IPAStim::Intelligence: pStim = &pAgent->intelligence(); break;
            }
            int next = std::clamp(static_cast<int>(pStim->effect256()) + delta, 0, 255);
            pStim->setEffect256(static_cast<uint8_t>(next));
        }
    }
}

/*!
 * @brief Handles a mouse wheel event by adjusting the IPA levels of the
 * selected agents. One wheel notch moves all three levels by kIpaWheelStep.
 * @param point Ignored (the wheel acts on the selection, not on the cursor)
 * @param scrollY Vertical scroll amount, positive when scrolling up/away
 * @return True if the event was consumed
 */
bool GameplayMenu::handleMouseWheel([[maybe_unused]] Point2D point, float scrollY) {
    if (isPanning_ || scrollY == 0.0f) {
        return false;
    }

    // High-resolution wheels report fractional deltas: accumulate them so one
    // physical notch is exactly one step.
    ipaWheelAccum_ += scrollY;
    int steps = 0;
    while (ipaWheelAccum_ >= 1.0f) {
        ipaWheelAccum_ -= 1.0f;
        ++steps;
    }
    while (ipaWheelAccum_ <= -1.0f) {
        ipaWheelAccum_ += 1.0f;
        --steps;
    }

    if (steps != 0) {
        adjustSelectionIPA(steps * kIpaWheelStep);
    }

    return true;
}

/*!
 * @brief Changes the gameplay display scale by delta, clamped to 1x-5x and so
 * that the HUD stays visible. The new value is persisted to user.conf.
 */
void GameplayMenu::adjustScale(int delta) {
    int current = g_System.getGameScale();
    int next = std::clamp(current + delta, 1, g_System.getMaxGameScale());
    if (next == current) {
        return;
    }
    g_Ctx.setScaleFactor(next);
    // Recompute the viewport and resize the offscreen game texture, then place
    // the HUD again for the new game size.
    g_System.setNativeAspectRatio(true);
    rebuildHudLayout();
}

/*!
 * React to a click on the map
 * @param mapPt Where the player clicked on the map
 * @param pTarget The object under the cursor when he clicked (may be null)
 * @param button The mouse button he clicked
 */
void GameplayMenu::handleClickOnMap(fs_knl::TilePoint mapPt, fs_knl::ShootableMapObject *pTarget,
        int button) {

#ifdef _DEBUG
    if (g_System.isKeyModStatePressed(fs_eng::KMD_ALT)) {
        printf("Tile x:%d, y:%d, z:%d, ox:%d, oy:%d\n",
            mapPt.tx, mapPt.ty, mapPt.tz, mapPt.ox, mapPt.oy);

        if (pTarget) {
            printf("   > target(%i) : %s\n",
                pTarget->id(), pTarget->natureName());
            printf("   >   Tile : %d, %d, %d\n", pTarget->tileX(), pTarget->tileY(), pTarget->tileZ());
        }

        int tileid = mission_->map()->getTileIdAt(mapPt.tx, mapPt.ty, mapPt.tz);
        printf("Tile id %d\n", tileid);
        return;
    }
#endif //_DEBUG

    //! Resolves the clicked ground tile and issues the (possibly group) move
    //! order. Falls back to the nearest walkable level under the leader when
    //! the solid-surface ray-cast finds nothing, as the minimap click does.
    auto issueGroundMove = [this](fs_knl::TilePoint pt) {
        if (!mission_->clickTileFromBase(pt)) {
            fs_knl::PedInstance *pLeader = selection_.leader();
            pt.tz = (pLeader != nullptr) ? pLeader->tileZ() : pt.tz;
            if (!mission_->getWalkableClosestByZ(pt)) {
                return;
            }
        }
        selection_.moveTo(pt);
    };

    if (button == kMouseLeftButton) {
        // A left click on one of your own agents is not a follow order: the
        // selected agents take up the formation positions around that agent,
        // i.e. they disperse. `target_` normally filters own agents out, so
        // this guard mainly covers the "click in the middle of the group" case
        // where the hit test still returned a team member.
        if (pTarget != nullptr && pTarget->is(fs_knl::MapObject::kNaturePed) &&
                dynamic_cast<fs_knl::PedInstance *>(pTarget)->isOurAgent()) {
            issueGroundMove(mapPt);
            return;
        }

        if (pTarget) {
            switch (pTarget->nature()) {
            case fs_knl::MapObject::kNatureWeapon:
                selection_.pickupWeapon(dynamic_cast<fs_knl::WeaponInstance *>(pTarget));
                break;
            case fs_knl::MapObject::kNaturePed: {
                auto *pPed = dynamic_cast<fs_knl::PedInstance *>(pTarget);
                fs_knl::Vehicle *pVehicle = pPed->inVehicle();
                if (pVehicle != nullptr) {
                    // Original click order: a person in a car gets the
                    // leave-vehicle command (process_action 0x19 -> state 7
                    // MOVE_OUT_OF_VEHICLE), not a follow order. Queue it as a
                    // player packet like the other map orders.
                    fs_knl::PlayerCommand cmd;
                    cmd.type = fs_knl::kCPActLeaveVehicle;
                    mission_->queuePlayerCommand(cmd, std::vector<fs_knl::PedInstance *>{ pPed });
                } else {
                    selection_.followPed(pPed);
                }
                break;
            }
            case fs_knl::MapObject::kNatureVehicle:
                selection_.enterOrLeaveVehicle(dynamic_cast<fs_knl::Vehicle *>(pTarget));
                break;
            default:
                break;
            }
        } else {
            issueGroundMove(mapPt);
        }
    } else if (button == kMouseRightButton) {
        if (getAimedAt(mapPt, pTarget)) {
            isPlayerShooting_ = true;
            fs_knl::WorldPoint aimedAtLocW(mapPt);
            selection_.shootAt(aimedAtLocW);
        }
    }
}

/*!
 * A mouse button was pressed on the map. The click is not executed at once: it
 * is held back briefly so a second press that completes a dual-button Panic
 * Mode (handled in handleMouseDown) can cancel it instead.
 * @param point Where the player clicked in screen coordinates
 * @param button The mouse button he pressed
 */
void GameplayMenu::handleMouseDownOnMap(Point2D point, int button) {
    if (button != kMouseLeftButton && button != kMouseRightButton) {
        return;
    }

    // While active-paused a map click plans an order instead of issuing it.
    if (activePause_) {
        queuePendingOrder(point, button);
        return;
    }

    // The dual-button case was already handled in handleMouseDown. A second
    // press of the same button flushes the earlier click before replacing it.
    if (pendingMapClick_.active) {
        flushPendingMapClick();
    }

    // Keep what the player clicked on, as the map may scroll and
    // the cursor move before the click is executed
    pendingMapClick_.active = true;
    pendingMapClick_.mapPt = map_renderer_.getTilePointFromMouse(point);
    pendingMapClick_.pTarget = target_;
    pendingMapClick_.button = button;
    pendingMapClick_.elapsed = 0;
}

/*!
 * Executes the map click that was held back waiting for a possible Panic Mode.
 */
void GameplayMenu::flushPendingMapClick() {
    if (pendingMapClick_.active) {
        pendingMapClick_.active = false;
        handleClickOnMap(pendingMapClick_.mapPt, pendingMapClick_.pTarget,
            pendingMapClick_.button);
    }
}

/*!
 * User has clicked on the minimap. All selected agent go to destination.
 * Clicking on the minimap does not allow to shoot or to use objects.
 * \param point minimap coordinate
 */
void GameplayMenu::handleClickOnMinimap(Point2D point) {
    // convert minimap coordinate in map coordinate
    const Point2D &mmPos = hud_layout_.part(HudPart::Minimap).pos;
    fs_knl::TilePoint pt = mm_renderer_.minimapToMapPoint(point.add(-mmPos.x, -mmPos.y));
    // As minimap is flat, we can't see the height. So take the Z coordinate
    // of the leader as a reference
    pt.tz = selection_.leader()->tileZ();
    if (mission_->getWalkableClosestByZ(pt))
    {
        // Destination is walkable so go (or plan the order while paused)
        if (activePause_) {
            queueMoveOrder(pt);
        } else {
            selection_.moveTo(pt);
        }
     }
}

/*!
 * Set the point on the map the player is aiming at.
 * It depends on whether the player has clicked on a shootable target
 * or a point on the ground.
 * @param basePt base tilepoint corresponding to the click on the map.
 *  basePt will be updated with the final position.
 * @param pTarget The object the player is aiming at (may be null)
 * @return True if location has been set.
 */
bool GameplayMenu::getAimedAt(fs_knl::TilePoint &basePt, fs_knl::ShootableMapObject *pTarget) {
    bool locationSet = false;

    if (pTarget) {
        //  Player has aimed an object
        basePt = pTarget->position();
        // z is set to half the size of the object
        // TODO : check that the line below is correct as size may not be expressed as Tilepoint coords
        basePt.oz += pTarget->sizeZ() >> 1;
        locationSet = true;
    } else {
        // Player is shooting on the ground
        if (mission_->clickTileFromBase(basePt)) {
            locationSet = true;
        }
    }

    return locationSet;
}

/*!
 *
 */
void GameplayMenu::stopShootingEvent()
{
    isPlayerShooting_ = false;
    // Original mouse release turns into the 0x0B clear-target packet, executed
    // on the next simulation tick.
    selection_.stopShooting();
}


void GameplayMenu::handleMouseUp([[maybe_unused]] Point2D point, int button)
{
    ipa_chng_.ipa_chng = -1;

    // Release the tracked physical button state (original MLeftButton /
    // MRightButton). The dual-button Panic Mode can only fire again after a
    // button is released and pressed once more.
    if (button == kMouseLeftButton) {
        isLeftButtonDown_ = false;
    } else if (button == kMouseRightButton) {
        isRightButtonDown_ = false;
    }

    if (button == kMouseMiddleButton) {
        if (isPanning_ && !tabHeld_) {
            stopPanning();
        }
        return;
    }

    // A short click is released before the Panic Mode window ends
    if (pendingMapClick_.active && pendingMapClick_.button == button) {
        flushPendingMapClick();
    }

    if (button == kMouseRightButton && isPlayerShooting_) {
        stopShootingEvent();
    }

}

/*!
 * Stops the panning in progress: leaves relative mouse mode, shows the cursor
 * again and puts it back where the panning started.
 */
void GameplayMenu::stopPanning() {
    isPanning_ = false;
    pan_accum_x_ = 0.0f;
    pan_accum_y_ = 0.0f;
    pan_vel_x_ = 0.0f;
    pan_vel_y_ = 0.0f;
    g_System.setRelativeMouseMode(false);
    g_System.showCursor();
    g_System.warpMouseTo(panStartPos_.x, panStartPos_.y);
}

void GameplayMenu::handleKeyUp(const fs_eng::FS_Key key) {
    if (key.keyCode == fs_eng::kKeyCode_Tab) {
        tabHeld_ = false;
        if (isPanning_) {
            stopPanning();
        }
    }
}

bool GameplayMenu::handleUnMappedKey(const fs_eng::FS_Key key) {
    bool consumed = true;

    // Active pause (P): freezes the mission simulation while the NC world
    // clock and the strategic subsystems keep running. Selections and planned
    // walk/shoot/pickup orders stay available. Once the objective is reached
    // SPACE ends the mission instead, so P is the only key that can pause then.
    if (key.keyCode == fs_eng::kKeyCode_P) {
        toggleActivePause();
        return true;
    }

    // Tab is held down to pan the map with the mouse
    if (key.keyCode == fs_eng::kKeyCode_Tab) {
        tabHeld_ = true;
        return true;
    }

    // Page Up/Down change the gameplay display scale (1x-5x), capped so the HUD
    // stays fully visible. The new value is persisted to user.conf.
    if (key.keyCode == fs_eng::kKeyCode_PageUp) {
        adjustScale(1);
        return true;
    }
    if (key.keyCode == fs_eng::kKeyCode_PageDown) {
        adjustScale(-1);
        return true;
    }

    // Backspace cycles through the available HUD layouts.
    if (key.keyCode == fs_eng::kKeyCode_Backspace) {
        cycleHudLayout();
        return true;
    }

    // End toggles the agent names above the cards (modern layout only).
    if (key.keyCode == fs_eng::kKeyCode_End) {
        toggleAgentNames();
        return true;
    }

    // Home toggles the NC date/time clock in the top-right corner.
    if (key.keyCode == fs_eng::kKeyCode_Home) {
        toggleGameTime();
        return true;
    }

    bool ctrl = g_System.isKeyModStatePressed(fs_eng::KMD_CTRL);

    // SPACE ends the mission once it succeeded or failed; otherwise it toggles
    // active pause. Ending the mission always takes priority, so to pause after
    // the objective is reached the player must use P.
    if (key.keyCode == fs_eng::kKeyCode_Space) {
        if (mission_->completed() || mission_->failed()) {
            if (mission_->completed()) {
                // Display success animation
                menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliSuccess);
            }
            else if (mission_->failed()) {
                menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliFailedMission);
            }
        } else {
            toggleActivePause();
        }
        return true;
    } else if (key.keyCode == fs_eng::kKeyCode_Escape) {
        if (mission_->isRunning()) {
            // Abort mission
            mission_->endWithStatus(fs_knl::Mission::kMissionStatusAborted);
        }
        // Display only the menu up animation
        menu_manager_->gotoMenu(fs_game_menus::kMenuIdFliMissionAborted);
        return true;
    }

    // Handle agent selection by numeric keys. Key 0 (and the physical
    // top-left key, whatever it prints on the layout) cycles between one agent
    // selection and all 4 agents.
    if (key.keyCode == fs_eng::kKeyCode_0 || key.keyCode == fs_eng::kKeyCode_Grave) {
        // This code is exactly the same as for clicking on "group-button"
        // as you can see above.
        selectAllAgents();
    }
    // Individual keys select the specified agent unless ctrl is pressed -
    // then they add/remove agent from current selection.
    else if (key.keyCode >= fs_eng::kKeyCode_1 && key.keyCode <= fs_eng::kKeyCode_4) {
        size_t agentIdx = static_cast<size_t>(key.keyCode - fs_eng::kKeyCode_1);
        // Double press on the same key make the screen centers on the selection
        if (tick_count_ - lastSelectionTick_ < kDoublePressMs) {
            if (selection_.getLeaderSlot() == agentIdx) {
                map_renderer_.centerMapOnPed(selection_.leader());
            }
        } else {
            lastSelectionTick_ = tick_count_;
        }
        
        if (selection_.getLeaderSlot() != agentIdx) {
            selectAgent(agentIdx, ctrl);
        }
        
    }

    else if (key.keyCode >= fs_eng::kKeyCode_F1 && key.keyCode <= fs_eng::kKeyCode_F8) {
        // Those keys are direct access to inventory
        uint8_t weapon_idx = (uint8_t) key.keyCode - (uint8_t) fs_eng::kKeyCode_F1;
        handleWeaponSelection(weapon_idx);
        return true;
    } else if (key.keyCode == fs_eng::kKeyCode_D && ctrl && mission_->isRunning()) { // selected agents are killed with 'd'
        // save current selection as it will be modified when agents die
        std::vector<fs_knl::PedInstance *> agents_suicide;
        for (SquadSelection::Iterator it = selection_.begin();
                        it != selection_.end(); ++it) {
                agents_suicide.push_back(*it);
        }

        for (size_t i=0; i < agents_suicide.size(); i++) {
            agents_suicide[i]->commitSuicide();
        }
    } else {
        consumed = false;
    }

    return consumed;
}

void GameplayMenu::drawSelectAllButton() {
    // The two 64x10 sprites form one native 128px bar with a single centred
    // marking. The modern layout widens the component to span the whole agent
    // row: keep the native bar centred (so the marking keeps its proportions)
    // and extend the dithered background on both sides by tiling a marking-free
    // column slice of the sprites.
    const HudPartRect &r = hud_layout_.part(HudPart::SelectAll);
    const int leftSprite = isButtonSelectAllPressed_ ? 1792 : 1796;
    const int rightSprite = isButtonSelectAllPressed_ ? 1793 : 1797;

    constexpr int kPatternWidth = 128; // native width of the two sprites
    if (r.size.x <= kPatternWidth) {
        const int halfWidth = r.size.x / 2;
        g_SpriteMgr.drawSpriteScaled(leftSprite, halfWidth, r.size.y, r.pos);
        g_SpriteMgr.drawSpriteScaled(rightSprite, halfWidth, r.size.y,
                {r.pos.x + halfWidth, r.pos.y});
        return;
    }

    const int centerX = r.pos.x + (r.size.x - kPatternWidth) / 2;
    // The bar background is a diagonal dither with a period of 5px. Tile a full
    // period (starting past the sprite's end-border columns) so the pattern
    // continues seamlessly.
    constexpr int kPeriod = 5;
    // Width of the native bar's decorative end borders. They belong at the ends
    // of the wide bar, not in its middle, so the inner region is drawn without
    // them and the dithered extensions tile over where they would have been.
    constexpr int kBorder = 4;

    auto tileBackground = [&](int sprite, int srcStart, int startX, int endX) {
        for (int x = startX; x < endX; ) {
            const int w = std::min(kPeriod, endX - x);
            g_SpriteMgr.drawSpriteSubRect(sprite, srcStart, 0, w, r.size.y,
                    {x, r.pos.y}, w, r.size.y);
            x += w;
        }
    };

    // Extend the dithered background over the whole bar first.
    tileBackground(leftSprite, 6, r.pos.x, centerX + kBorder);
    tileBackground(rightSprite, 20, centerX + kPatternWidth - kBorder, r.pos.x + r.size.x);

    // Then draw the native bar's inner region (its two 64px halves minus the
    // end borders), so the single marking stays centred with native proportions.
    g_SpriteMgr.drawSpriteSubRect(leftSprite, kBorder, 0, 64 - kBorder, r.size.y,
            {centerX + kBorder, r.pos.y}, 64 - kBorder, r.size.y);
    g_SpriteMgr.drawSpriteSubRect(rightSprite, 0, 0, 64 - kBorder, r.size.y,
            {centerX + 64, r.pos.y}, 64 - kBorder, r.size.y);
}

/*!
 * Manage the animation of the hint display.
 * We either display the current action of the squad leader or
 * the mission's objective if mission is ongoing or a status
 * if mission has failed.
 * For objective/status, the font is blinking and there is 
 * a yellow box to accentuate the display
 * @param elapsed 
 */
void GameplayMenu::updateMissionHint(uint32_t elapsed) {
    drawHintYellowRect_ = false;
    hintTimer_.update(elapsed);

    if (hintTimer_.state()) {
        fs_knl::PedInstance *pLeader = selection_.leader();
        if (pLeader->hasDestination()) {
            hint_ = getMessage("HINT_GOING");
        } else {
            hint_ = getMessage("HINT_OBSERVING");
        }
        if (pLeader->isState(fs_knl::kPedActionStatePickUp)) {
            hint_ = getMessage("HINT_PICKUP_WEAPON");
        }
        if (pLeader->isHitByBullet()) {
            hint_ = getMessage("HINT_HIT_BY_BULLET");
        }
        hintColor_ = 14;
    } else {
        hintColorTimer_.update(elapsed);
        hintColor_ = hintColorTimer_.state() ? 0 : 11;

        if (mission_->isRunning()) {
            if (target_ && 
                    target_->nature() == fs_knl::MapObject::kNatureWeapon && 
                    target_->isDrawable()) {
                // The player is pointing to a weapon on ground -> display the name of weapon
                hint_ = static_cast<fs_knl::WeaponInstance *>(target_)->name();
                hintColor_ = hintColorTimer_.state() ? 14 : 11;
            } else {
                mission_->objectiveMsg(hint_);
                drawHintYellowRect_ = hintColorTimer_.state();
            }
        } else {
            hintSpaceTimer_.update(elapsed);
            if (hintSpaceTimer_.state()) { // When true, we display the press space message
                hint_ = getMessage("HINT_PRESS_SPACE");
            } else {
                if (mission_->failed()) {
                    hint_ = getMessage("HINT_MISSION_FAILED");
                } else {
                    hint_ = getMessage("HINT_MISSION_COMPLETE");
                }
            }
        }
    }
}

/*!
 * @brief 
 */
void GameplayMenu::drawMissionHint() {
    // Only the text part of the banner sprite belongs to the status component;
    // its lower border (the grey bar) is drawn by the inventory instead.
    const HudPartRect &r = hud_layout_.part(HudPart::StatusBar);
    const int bannerLeft = r.pos.x;
    const int bannerTop = r.pos.y;
    g_SpriteMgr.drawSpritePart(1798, 0, HudLayout::kStatusBarHeight, {bannerLeft, bannerTop});
    g_SpriteMgr.drawSpritePart(1799, 0, HudLayout::kStatusBarHeight, {bannerLeft + 64, bannerTop});
    // The banner background and text use the mission palette (the whole screen
    // does), not the fixed menu palette: e.g. index 11 is (255,203,48) in
    // hpal02 but (227,219,40) in the menu palette, which gave the text/box the
    // wrong orange hue.
    g_System.drawFillRect({bannerLeft, bannerTop}, 128, 1, missionPalette_[fs_eng::kPaletteGameColorBlack]);

    if (drawHintYellowRect_) {
        g_System.drawFillRect({bannerLeft, bannerTop + 1}, 128, 11, missionPalette_[fs_eng::kPaletteGameColorYellow]);
    }

    // The original draws this string with rprint (0x4f69b) using the thin
    // 8x10 hreq.dat font, not the bold mspr size-3 GameFont sprites. Drawing
    // it at bannerTop places the ink on rows 3..9 like the original (the glyph
    // has three blank rows at the top).
    fs_eng::PanelFont *panelFont = menu_manager_->fonts().panelFont();
    // The original centres the text inside a 16-character buffer
    // (data_60554.., .fill 0x10) and blits that buffer from x=0, so the ink
    // starts at ((16 - len) / 2) * 8 (e.g. x=16 for the 11-char ASSASSINATE).
    int len = static_cast<int>(hint_.size());
    int x = bannerLeft + ((16 - len) / 2) * 8;
    fs_eng::FSColor aColor = missionPalette_[hintColor_];
    panelFont->drawText(x, bannerTop, hint_, aColor);
}

/*!
 * Toggles active pause. On resume the orders planned while paused are replayed
 * into the mission command queue, then cleared.
 */
void GameplayMenu::toggleActivePause() {
    activePause_ = !activePause_;
    // Never carry time spent paused into the fixed simulation accumulator.
    sim_elapsed_ = 0;
    resetPendingWeapons();

    if (activePause_) {
        // A click held for Panic Mode and an in-progress shot belong to the
        // running simulation; cancel both when freezing.
        pendingMapClick_.active = false;
        stopShootingEvent();
    } else {
        executePendingOrders();
    }
}

/*!
 * Advances only the leader's blinking marker. Every other animation (peds,
 * effects, vehicles) stays frozen with the simulation.
 */
void GameplayMenu::animateLeaderMarker(uint32_t elapsed) {
    const size_t markerIndex = 4 + selection_.getLeaderSlot();
    if (markerIndex >= mission_->numSfxObjects()) {
        return;
    }
    fs_knl::SFXObject *pMarker = mission_->sfxObjects(markerIndex);
    if (pMarker != nullptr) {
        pMarker->animate(elapsed);
    }
}

/*!
 * Assigns a move order to every selected agent.
 */
void GameplayMenu::queueMoveOrder(const fs_knl::TilePoint &dest) {
    for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
        if (!selection_.isAgentSelected(slot)) {
            continue;
        }
        PendingOrder &order = pendingOrders_[slot];
        order.type = PendingOrderType::kMove;
        order.tile = dest;
        order.pTarget = nullptr;
    }
}

/*!
 * Plans an order from a map click while active paused. The order replaces any
 * previously planned one for the targeted agents (one order per agent).
 */
void GameplayMenu::queuePendingOrder(Point2D point, int button) {
    fs_knl::TilePoint mapPt = map_renderer_.getTilePointFromMouse(point);

    if (button == kMouseRightButton) {
        // Shoot order: aim at the object under the cursor or at the ground.
        if (!getAimedAt(mapPt, target_)) {
            return;
        }
        fs_knl::WorldPoint aimed(mapPt);
        for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
            if (!selection_.isAgentSelected(slot)) {
                continue;
            }
            PendingOrder &order = pendingOrders_[slot];
            order.type = PendingOrderType::kShoot;
            order.tile = mapPt;
            order.point = aimed;
            order.pTarget = nullptr;
        }
        return;
    }

    // Left click on a weapon: the earliest selected agent with room picks it up
    // (matches SquadSelection::pickupWeapon).
    if (target_ != nullptr && target_->nature() == fs_knl::MapObject::kNatureWeapon) {
        for (size_t slot = 0; slot < fs_knl::Squad::kMaxSlot; ++slot) {
            if (!selection_.isAgentSelected(slot)) {
                continue;
            }
            fs_knl::PedInstance *pAgent = mission_->getSquad()->member(slot);
            if (pAgent != nullptr && pAgent->isAlive() &&
                pAgent->numWeapons() < fs_knl::WeaponHolder::kMaxHoldedWeapons) {
                PendingOrder &order = pendingOrders_[slot];
                order.type = PendingOrderType::kPickup;
                order.tile = target_->position();
                order.pTarget = target_;
                break;
            }
        }
        return;
    }

    // Left click elsewhere: walk to the clicked object or to the ground point.
    fs_knl::TilePoint dest = target_ != nullptr ? target_->position() : mapPt;
    if (target_ == nullptr && !mission_->clickTileFromBase(dest)) {
        return;
    }
    queueMoveOrder(dest);
}

/*!
 * Replays the orders planned during active pause into the mission command
 * queue. Agents sharing the exact same order are grouped so a multi-agent move
 * keeps the original formation behaviour.
 */
void GameplayMenu::executePendingOrders() {
    auto sameOrderTarget = [](const PendingOrder &a, const PendingOrder &b) {
        switch (a.type) {
            case PendingOrderType::kMove:
                return a.tile.tx == b.tile.tx && a.tile.ty == b.tile.ty &&
                       a.tile.tz == b.tile.tz && a.tile.ox == b.tile.ox &&
                       a.tile.oy == b.tile.oy;
            case PendingOrderType::kShoot:
                return a.point.x == b.point.x && a.point.y == b.point.y &&
                       a.point.z == b.point.z;
            case PendingOrderType::kPickup:
                return a.pTarget == b.pTarget;
            default:
                return false;
        }
    };

    bool used[fs_knl::Squad::kMaxSlot] = {false};

    for (size_t i = 0; i < fs_knl::Squad::kMaxSlot; ++i) {
        PendingOrder &order = pendingOrders_[i];
        if (used[i] || order.type == PendingOrderType::kNone) {
            continue;
        }
        fs_knl::PedInstance *pAgent = mission_->getSquad()->member(i);
        if (pAgent == nullptr || !pAgent->isAlive()) {
            order.type = PendingOrderType::kNone;
            continue;
        }

        std::vector<fs_knl::PedInstance *> agents = { pAgent };
        for (size_t j = i + 1; j < fs_knl::Squad::kMaxSlot; ++j) {
            if (used[j] || pendingOrders_[j].type != order.type ||
                !sameOrderTarget(order, pendingOrders_[j])) {
                continue;
            }
            fs_knl::PedInstance *pOther = mission_->getSquad()->member(j);
            if (pOther != nullptr && pOther->isAlive()) {
                agents.push_back(pOther);
                used[j] = true;
            }
        }
        used[i] = true;

        fs_knl::PlayerCommand cmd;
        switch (order.type) {
            case PendingOrderType::kMove:
                cmd.type = agents.size() > 1 ? fs_knl::kCPActGroupGotoPoint
                                             : fs_knl::kCPActGotoPoint;
                cmd.tile = order.tile;
                break;
            case PendingOrderType::kShoot:
                cmd.type = agents.size() > 1 ? fs_knl::kCPActGroupUseWeapon
                                             : fs_knl::kCPActUseWeapon;
                cmd.point = order.point;
                break;
            case PendingOrderType::kPickup:
                cmd.type = fs_knl::kCPActUseThing;
                cmd.pTarget = order.pTarget;
                break;
            default:
                break;
        }
        mission_->queuePlayerCommand(cmd, agents);
        order.type = PendingOrderType::kNone;
    }
    clearPendingOrders();
}

/*!
 * Clears every planned order.
 */
void GameplayMenu::clearPendingOrders() {
    for (PendingOrder &order : pendingOrders_) {
        order.type = PendingOrderType::kNone;
        order.pTarget = nullptr;
    }
}

/*!
 * Resets every slot's pending inventory highlight to "use the leader's real
 * selected weapon". Called when active pause starts, ends, or the menu closes.
 */
void GameplayMenu::resetPendingWeapons() {
    for (int8_t &value : pendingWeapon_) {
        value = -2;
    }
}

void GameplayMenu::drawWeaponSelectors() {
    fs_knl::PedInstance *p = nullptr;

    p = selection_.leader();

    // The top of the inventory is the banner's lower border (grey bar); the
    // weapon grid starts below it.
    const HudPartRect &r = hud_layout_.part(HudPart::Inventory);
    const int inventoryLeft = r.pos.x;
    const int inventoryTop = r.pos.y;
    g_SpriteMgr.drawSpritePart(1798, HudLayout::kStatusBarHeight,
            HudLayout::kInventoryHeaderHeight, {inventoryLeft, inventoryTop});
    g_SpriteMgr.drawSpritePart(1799, HudLayout::kStatusBarHeight,
            HudLayout::kInventoryHeaderHeight, {inventoryLeft + 64, inventoryTop});
    const int weaponTop = inventoryTop + HudLayout::kInventoryHeaderHeight;
    const int weaponLeft = inventoryLeft;

    if (p) {
        bool draw_pw = true;
        const size_t leaderSlot = selection_.getLeaderSlot();
        for (uint8_t j = 0; j < 2; j++) {
            for (uint8_t i = 0; i < 4; i++) {
                fs_knl::WeaponInstance *wi = nullptr;
                int s = 1601;
                // NOTE: weapon selectors can be drawn by drawFrame instead
                // of using current draw(), animations are folowing:
                // 285,286 empty selector :: 287 persuadatron 289
                // 291 pistol 293 :: 295 gauss gun 297 :: 299 shotgun 301
                // 303 uzi 305 :: 307 minigun 309 :: 311 laser gun 313
                // 315 flamer 317 :: 319 long range 321 :: 323 scanner 325
                // 327 medikit 329 :: 331 time bomb 333 :: 343 access card 345
                // 351 energy shield 353

                if (i + j * 4u < p->numWeapons()) {
                    wi = p->weapon(i + j * 4u);
                    s = wi->getClass()->selector();
                    // While active-paused the inventory highlight comes from the
                    // planned weapon selection, so the click is marked at once
                    // even though the order only runs when the pause ends.
                    bool wiSelected;
                    if (activePause_ && pendingWeapon_[leaderSlot] != -2) {
                        wiSelected = (pendingWeapon_[leaderSlot] == static_cast<int8_t>(i + j * 4u));
                    } else {
                        wiSelected = (p->selectedWeapon() && p->selectedWeapon() == wi);
                    }
                    if (wiSelected)
                        s += 40;
                } else if (draw_pw) {
                    if (target_ && target_->nature() == fs_knl::MapObject::kNatureWeapon
                        && target_->isDrawable())
                    {
                        // player is pointing a weapon on the ground and there's space
                        // in the inventory to display its icon
                        wi = (fs_knl::WeaponInstance *)target_;
                        draw_pw = false;
                        s = wi->getClass()->selector() + 40;
                    }
                }

                g_SpriteMgr.drawSprite(s, {weaponLeft + 32 * i, weaponTop + j * 32});

                // draw ammo bars
                if (wi) {
                    int n;

                    if (!wi->usesAmmo())
                        continue;
                    if (wi->ammoCapacity() == 0)
                        n = 23;
                    else
                        n = 23 * wi->ammoRemaining() / wi->ammoCapacity();

                    // The original fills the 23x4 slot carved into the weapon
                    // selector sprite with the mission palette's light red (see
                    // original_hud.png); the sprite supplies the black / grey
                    // border around it.
                    g_System.drawFillRect({weaponLeft + 32 * i + 4, weaponTop + j * 32 + 24},
                        n, 4, missionPalette_[fs_eng::kPaletteGameColorLightRed]);
                }
            }
        }
    } else {
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 4; i++) {
                int s = 1601;

                g_SpriteMgr.drawSprite(s, {weaponLeft + 32 * i, weaponTop + j * 32});
            }

    }
}

/*!
 * Draws a small name panel above each agent card. Only shown in the modern
 * layout when the user enabled them (End / hud_names), where the four cards
 * sit in a row with free space above them.
 */
void GameplayMenu::drawAgentNames() {
    if (hudLayoutMode_ != HudLayoutMode::kModern || !showAgentNames_) {
        return;
    }

    // The smaller intro font is used instead of the thin 8px panel font, so
    // even long names fit without shortening. Two palettes are pre-baked: the
    // regular orange and the flashing leader's yellow.
    fs_eng::Font *nameFont = menu_manager_->fonts().nameFont();
    fs_eng::Font *leaderNameFont = menu_manager_->fonts().nameLeaderFont();
    if (nameFont == nullptr || leaderNameFont == nullptr) {
        return;
    }

    for (size_t a = 0; a < fs_knl::Squad::kMaxSlot; ++a) {
        Point2D panelPos, panelSize;
        agentNamePanelRect(a, panelPos, panelSize);

        // Fill the panel first: the banner sprite's text window is transparent,
        // so without this the map shows through the bottom of the panel. The
        // background is drawn for every slot, including the empty ones.
        g_System.drawFillRect(panelPos, panelSize.x, panelSize.y,
                missionPalette_[fs_eng::kPaletteGameColorBlack]);
        // Same graphic as the status panel: grey dotting and bottom lines.
        g_SpriteMgr.drawSpritePart(1798, 0, panelSize.y, panelPos);

        // Only agents actually deployed in this mission get a name; an empty
        // slot keeps its panel but shows nothing.
        fs_knl::Agent *pAgent = g_agentMgr.squadMember(a);
        if (mission_->getSquad()->member(a) == nullptr || pAgent == nullptr) {
            continue;
        }

        // The leader's name flashes yellow, in sync with the blinking leader
        // marker on the map (same animation frame / phase). Currently disabled
        // via kBlinkLeaderName; the wiring is kept for later re-enabling.
        bool yellow = false;
        if (kBlinkLeaderName && selection_.getLeaderSlot() == a) {
            fs_knl::SFXObject *pMarker = mission_->sfxObjects(4 + a);
            if (pMarker != nullptr) {
                const uint8_t last = g_SpriteMgr.lastFrame(pMarker->currentAnimationBase());
                yellow = pMarker->currentAnimationFrame() > last / 2;
            }
        }

        // Orange name, centred and vertically centred in the panel. The
        // leader's name uses the yellow variant while it flashes.
        fs_eng::Font *agentFont = yellow ? leaderNameFont : nameFont;
        std::string name = pAgent->getName();
        int textWidth = agentFont->drawnTextWidth(name);
        int textX = panelPos.x + (panelSize.x - textWidth) / 2;
        int textY = panelPos.y + (panelSize.y - agentFont->textHeight()) / 2;
        agentFont->drawText(textX, textY, name);
    }
}

/*!
 * Select the given agent.
 * \param agentNo Agent id
 * \param addToGroup If true, agent is added to the current selection.
 * If not, the selection is emptied and filled with the new agent.
 */
void GameplayMenu::selectAgent(size_t agentNo, bool addToGroup) {
    // TODO: when agent deselected and he was shooting, he should stop
    if (selection_.selectAgent(agentNo, addToGroup)) {
        updateSelectAll();
        centerMinimapOnLeader();
        highlightLeaderMarker();
        g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
    }
}

/*!
 * Selects all agents.
 * \param invert If true, selects only the agents that were not already
 * selected.
 */
void GameplayMenu::selectAllAgents() {
    bool prv_state = isButtonSelectAllPressed_;
    isButtonSelectAllPressed_ = !isButtonSelectAllPressed_;
    selection_.selectAllAgents(isButtonSelectAllPressed_);
    updateSelectAll();
    if (isButtonSelectAllPressed_ != prv_state) {
        g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
    }
}

/*!
 * Make the current leader marker blinks.
 * All other agents not.
 */
void GameplayMenu::highlightLeaderMarker()
{
    for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
        // draw animation only for leader
        //mission_->sfxObjects(4 + i)->setDrawAllFrames(selection_.getLeaderSlot() == i);
        //mission_->sfxObjects(4 + i)->playMainAnimation();
        if (selection_.getLeaderSlot() == i) {
            mission_->sfxObjects(4 + i)->playMainAnimation();
        } else {
            mission_->sfxObjects(4 + i)->resetAnimation();
        }
    }
}

/**
 * Updating position for visual markers for all agents.
 * \return void
 *
 */
void GameplayMenu::updateMarkersPosition() {
    for (size_t i = 0; i < fs_knl::Squad::kMaxSlot; i++) {
        if (mission_->sfxObjects(i + 4)->isDrawable()) {
            fs_knl::PedInstance *pAgent = mission_->getSquad()->member(i);
            if (pAgent != nullptr && pAgent->isAlive()) {
                fs_knl::TilePoint agentPos = pAgent->position();
                agentPos.ox -= 16;
                agentPos.oz += 256;

                mission_->sfxObjects(i + 4)->setPosition(agentPos);
            }
        }
    }
}

/*!
 * This method checks among the squad to see if an agent died and deselects him.
 */
void GameplayMenu::updateSelectionForDeadAgent(fs_knl::PedInstance *pPed) {
    // Deselects dead agent
    selection_.deselectAgent(pPed);
    // hide dead agent's marker
    mission_->sfxObjects(pPed->id() + 4)->setDrawable(false);

    // if selection is empty after agent's death
    // selects the first selectable agent
    if (selection_.size() == 0) {
        for (size_t i = fs_knl::Squad::kSlot1; i < fs_knl::Squad::kMaxSlot; i++) {
            if (selection_.selectAgent(i, false)) {
                // Agent has been selected -> quit
                break;
            }
        }
    }

    // anyway updates markers
    highlightLeaderMarker();
    updateSelectAll();
}

/*!
 * Updates the minimap.
 */
void GameplayMenu::centerMinimapOnLeader() {
    // Centers the minimap on the selection leader
    if (selection_.size() > 0) {
        fs_knl::PedInstance *pAgent = mission_->ped(selection_.getLeaderSlot());
        mm_renderer_.centerOn(pAgent);
    }
}

/*!
 * Update the select all button's state
 */
void GameplayMenu::updateSelectAll() {
    uint8_t nbAgentAlive = 0;
    // count the number of remaining agents
    for (size_t indx = 0; indx < fs_knl::Squad::kMaxSlot; indx++) {
        fs_knl::PedInstance *pAgent = mission_->getSquad()->member(indx);
        if (pAgent && pAgent->isAlive()) {
            nbAgentAlive++;
        }
    }

    // if number of agents alive is the same as number of selected agents
    // then button is pressed.
    isButtonSelectAllPressed_ = (nbAgentAlive == selection_.size()
        && nbAgentAlive != 0) || nbAgentAlive == 1;
}

/*!
 *
 */
void GameplayMenu::handleWeaponSelection(uint8_t selectorIndex) {
    fs_knl::PedInstance *pLeader = selection_.leader();
    const size_t leaderSlot = selection_.getLeaderSlot();

    if (selectorIndex < pLeader->numWeapons()) {
        fs_knl::WeaponInstance *wi = pLeader->weapon(selectorIndex);
        // While active-paused the simulation is frozen, so the leader's real
        // selected weapon cannot change yet: toggle against the pending
        // highlight we show in the inventory instead.
        bool currentlySelected;
        if (activePause_ && pendingWeapon_[leaderSlot] != -2) {
            currentlySelected = (pendingWeapon_[leaderSlot] == static_cast<int8_t>(selectorIndex));
        } else {
            currentlySelected = (pLeader->selectedWeapon() == wi);
        }

        if (currentlySelected) {
            // Player clicked on an already selected weapon -> put it away for
            // the whole selection (original 0x0B/0x2B, func_262e0/func_26315).
            selection_.deselectWeapon();
            if (activePause_) {
                pendingWeapon_[leaderSlot] = -1;
            }
        } else {
            selection_.selectWeaponFromLeader(selectorIndex);
            if (activePause_) {
                pendingWeapon_[leaderSlot] = static_cast<int8_t>(selectorIndex);
            }
        }
    }
    g_SoundMgr.play(fs_eng::SPEECH_SELECTED);
}

/**
 * Method to intercept game events.
 */
void GameplayMenu::onPoliceWarningEmittedEvent([[maybe_unused]] fs_knl::PoliceWarningEmittedEvent *pEvt) {
    if (canPlayPoliceWarnSound_ && pEvt->pPed != nullptr) {
        // Original `person_intel` (0x31830): the alarm sample 0x1c, gated by
        // the `data_55302` cooldown on Mission. `play_distance_sample` (0x10360)
        // silences a police officer outside the view volume.
        pEvt->pPed->playDistanceSample(fs_eng::POLICE_ALARM);
        canPlayPoliceWarnSound_ = false;
    }
}

void GameplayMenu::onAgentDiedEvent(fs_knl::AgentDiedEvent *pEvt) {
    LOG(Log::k_FLG_GAME, "GameplayMenu", "onAgentDiedEvent", ("AgentDiedEvent received"))
    // checking agents, if all are dead -> mission failed
    if (mission_->getSquad()->isAllDead()) {
        mission_->endWithStatus(fs_knl::Mission::kMissionStatusFailed);
    }

    // Anyway update selection
    updateSelectionForDeadAgent(pEvt->pPed);
}

void GameplayMenu::onShootingWeaponSelectedEvent(fs_knl::ShootingWeaponSelectedEvent *pEvt) {
    if (pEvt->isSelected) {
        LOG(Log::k_FLG_GAME, "GameplayMenu", "onShootingWeaponSelectedEvent", ("shooting weapon was selected"))
        fs_knl::PedInstance *pPedSource = pEvt->pPed;
        mission_->addArmedPed(pPedSource);
        for (size_t i = 0; i < mission_->numPeds(); i++) {
            fs_knl::PedInstance *pPed = mission_->ped(i);
            if (pPed != pPedSource) {
                pPed->behaviour().handleBehaviourEvent(fs_knl::Behaviour::kBehvEvtWeaponOut, pPedSource);
            }
        }
    } else {
        LOG(Log::k_FLG_GAME, "GameplayMenu", "onShootingWeaponSelectedEvent", ("shooting weapon was deselected"))
        fs_knl::PedInstance *pPedSource = pEvt->pPed;
        mission_->removeArmedPed(pPedSource);
        for (size_t i = 0; i < mission_->numPeds(); i++) {
            fs_knl::PedInstance *pPed = mission_->ped(i);
            if (pPed != pPedSource) {
                pPed->behaviour().handleBehaviourEvent(fs_knl::Behaviour::kBehvEvtWeaponCleared, pPedSource);
            }
        }
    }
}

/*!
 * Call when receiving the event that tells the mission has ended.
 * @param pEvt MissionEndedEvent
 */
void GameplayMenu::onMissionEndedEvent(fs_knl::MissionEndedEvent *pEvt) {
    if (pEvt->status == fs_knl::Mission::kMissionStatusCompleted) {
        LOG(Log::k_FLG_GAME, "Mission", "endWithStatus()", ("Mission succeeded"));
        g_SoundMgr.play(fs_eng::SPEECH_MISSION_COMPLETED);
        g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongMissionCompleted);
    } else if (pEvt->status == fs_knl::Mission::kMissionStatusFailed) {
        LOG(Log::k_FLG_GAME, "Mission", "endWithStatus()", ("Mission failed"));
        g_SoundMgr.play(fs_eng::SPEECH_MISSION_FAILED);
        g_MusicMgr.playSong(fs_eng::MusicManager::kMusicSongMissionFailed);
    }
}
