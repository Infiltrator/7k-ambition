/*
 * Seven Kingdoms: Ambition
 *
 * Copyright 2026 cashzero
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/**
 * @file
 *
 * Header file for Ambition::Loyalty.
 *
 * Explains where loyalty is heading and why, by repeating the 7kaa target
 * loyalty calculations one factor at a time.  These must be kept in step with:
 *
 * - Unit::update_loyalty() and Unit::commander_power() for Generals and
 *   Soldiers outside buildings,
 * - Worker::target_loyalty() for Soldiers in Forts,
 * - Town::update_target_loyalty() for Town residents, and
 * - Spy::update_loyalty() for Spies.
 *
 * Nothing here changes any game state, so it is safe to call from the
 * interface, including in multiplayer.
 */

#pragma once

#include <string>
#include <vector>

#include "Ambition_tooltip.hh"

class Firm;
class Spy;
class Town;
class Unit;
struct Worker;


namespace Ambition::Loyalty {

/** One thing that raises or lowers a target loyalty. */
struct Factor {
  std::string description;
  int amount;
  /** Whether this is the total being held within its limits. */
  bool limit = false;
};

/** What a loyalty is heading towards, and why. */
struct Breakdown {
  /** Adds up to the target, in the order the game applies them. */
  std::vector<Factor> factors;
  /** Factors that currently have no effect, and why. */
  std::vector<std::string> remarks;
  /** If set, the target does not come from factors, and this says why. */
  std::string fixedReason;
  int target = 0;
};


Breakdown ofCampWorker(
  Firm* _7kaaFirm,
  const Worker* _7kaaWorker
);

Breakdown ofSpy(
  const Spy* _7kaaSpy
);

Breakdown ofTownRace(
  Town* _7kaaTown,
  const int _7kaaRaceId
);

/**
 * The target loyalty of a General or Soldier in the 7kaa sense: one that is
 * not in a Fort as a soldier.  Generals overseeing a building are included.
 */
Breakdown ofUnit(
  ::Unit* _7kaaUnit
);


UserInterface::Tooltip::Content campWorkerTooltip(
  Firm* _7kaaFirm,
  const Worker* _7kaaWorker
);

UserInterface::Tooltip::Content spyTooltip(
  const Spy* _7kaaSpy
);

UserInterface::Tooltip::Content townRaceTooltip(
  Town* _7kaaTown,
  const int _7kaaRaceId
);

/**
 * For a worker who lives in a Town, whose loyalty is that of the Town's
 * residents of the same race.
 */
UserInterface::Tooltip::Content townWorkerTooltip(
  const Worker* _7kaaWorker
);

UserInterface::Tooltip::Content unitTooltip(
  ::Unit* _7kaaUnit
);

} // namespace Ambition::Loyalty
